// Reconnaissance des jeux (B8, généralisée en C3) :
//  1. empreinte CRC32 du jeu (dans le .zip ou le fichier), avec corrections : en-tête NES de 16 octets, en-tête de copieur
//     de 512 octets, format Mega Drive « .smd » entrelacé ;
//  2. sinon « 2e chance par le nom » : nom de fichier simplifié comparé aux noms officiels (No-Intro) ;
//  3. jaquette téléchargée une seule fois (libretro-thumbnails, HTTPS), gardée dans <dossier de données>/covers/<console>/.
// Base : /app0/db/<console>.txt (libretro-database, CC-BY-SA). Jaquette absente chez libretro : marque « .absente ».
// Tout se fait dans un fil en arrière-plan : l'interface reste fluide.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <pthread.h>
#include <sys/stat.h>
#include "miniz.h"
#include "netlog.h"
#include "http.h"

// Dossier de l'appli -> nom du dépôt libretro-thumbnails
static const char *depotJaquettes(const char *c)
{
    static const char *t[][2] = {
        { "nes", "Nintendo_-_Nintendo_Entertainment_System" }, { "snes", "Nintendo_-_Super_Nintendo_Entertainment_System" },
        { "gb", "Nintendo_-_Game_Boy" }, { "gbc", "Nintendo_-_Game_Boy_Color" }, { "gba", "Nintendo_-_Game_Boy_Advance" },
        { "megadrive", "Sega_-_Mega_Drive_-_Genesis" }, { "sms", "Sega_-_Master_System_-_Mark_III" },
        { "gamegear", "Sega_-_Game_Gear" }, { "pcengine", "NEC_-_PC_Engine_-_TurboGrafx_16" }, { "n64", "Nintendo_-_Nintendo_64" } };
    for (auto &e : t) if (strcmp(e[0], c) == 0) return e[1];
    return NULL;
}

// ---------- Nom simplifié (2e chance) : minuscules, sans (…) ni […], sans « the », lettres et chiffres seulement ----------
static void cleNom(const char *s, char *out, size_t n)
{
    char tmp[200]; snprintf(tmp, sizeof tmp, "%s", s);
    char *pt = strrchr(tmp, '.'); if (pt && strlen(pt) <= 5) *pt = 0;        // extension
    size_t j = 0; int prof = 0;
    for (const char *p = tmp; *p && j + 1 < n; p++) {
        if (*p == '(' || *p == '[') { prof++; continue; }
        if (*p == ')' || *p == ']') { if (prof) prof--; continue; }
        if (prof) continue;
        if (isalnum((unsigned char)*p)) out[j++] = tolower((unsigned char)*p);
    }
    out[j] = 0;
    if (strncmp(out, "the", 3) == 0 && strlen(out) > 6) memmove(out, out + 3, strlen(out + 3) + 1);   // « The Legend… »
    size_t l = strlen(out);
    if (l > 6 && strcmp(out + l - 3, "the") == 0) out[l - 3] = 0;                                 // « Legend of Zelda, The »
}

// ---------- La base d'une console : EMPREINTE -> nom, et nom simplifié -> nom ----------
struct EntreeBase { uint32_t crc; const char *nom; };
struct EntreeNom { char cle[96]; const char *nom; };
static EntreeBase *g_base = NULL;  static int g_baseN = 0;
static EntreeNom *g_noms = NULL;   static int g_nomsN = 0;

static int compCrc(const void *a, const void *b)
{ uint32_t x = ((const EntreeBase *)a)->crc, y = ((const EntreeBase *)b)->crc; return x < y ? -1 : x > y; }
static int compCle(const void *a, const void *b) { return strcmp(((const EntreeNom *)a)->cle, ((const EntreeNom *)b)->cle); }

static bool chargerBase(const char *console)
{
    char fichier[96]; snprintf(fichier, sizeof fichier, "/app0/db/%s.txt", console);
    FILE *f = fopen(fichier, "rb");
    if (!f) { LOG("BASE introuvable : %s", fichier); return false; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *texte = (char *)malloc(n + 1);
    fread(texte, 1, n, f); texte[n] = 0; fclose(f);
    int lignes = 0; for (long i = 0; i < n; i++) if (texte[i] == '\n') lignes++;
    g_base = (EntreeBase *)malloc(sizeof(EntreeBase) * (lignes + 1));
    g_noms = (EntreeNom *)malloc(sizeof(EntreeNom) * (lignes + 1));
    for (char *p = texte; *p;) {
        char *fin = strchr(p, '\n'); if (fin) *fin = 0;
        char *tab = strchr(p, '\t');
        if (tab) {
            *tab = 0;
            g_base[g_baseN].crc = (uint32_t)strtoul(p, NULL, 16); g_base[g_baseN].nom = tab + 1; g_baseN++;
            cleNom(tab + 1, g_noms[g_nomsN].cle, sizeof g_noms[0].cle); g_noms[g_nomsN].nom = tab + 1; g_nomsN++;
        }
        if (!fin) break; p = fin + 1;
    }
    qsort(g_base, g_baseN, sizeof(EntreeBase), compCrc);
    qsort(g_noms, g_nomsN, sizeof(EntreeNom), compCle);
    LOG("BASE %s : %d empreintes", fichier, g_baseN);
    return true;
}

static const char *chercherCrc(uint32_t crc)
{
    EntreeBase cle = { crc, NULL };
    EntreeBase *e = (EntreeBase *)bsearch(&cle, g_base, g_baseN, sizeof(EntreeBase), compCrc);
    return e ? e->nom : NULL;
}
static const char *chercherParNom(const char *fichier)
{
    EntreeNom cle; cleNom(fichier, cle.cle, sizeof cle.cle);
    if (!cle.cle[0]) return NULL;
    EntreeNom *e = (EntreeNom *)bsearch(&cle, g_noms, g_nomsN, sizeof(EntreeNom), compCle);
    return e ? e->nom : NULL;
}

// ---------- Lire le jeu (premier fichier du .zip, ou le fichier lui-même) ----------
static uint8_t *lireJeu(const char *chemin, size_t *n)
{
    uint8_t *data = NULL; *n = 0;
    size_t l = strlen(chemin);
    if (l > 4 && strcasecmp(chemin + l - 4, ".zip") == 0) {
        mz_zip_archive zip; memset(&zip, 0, sizeof zip);
        if (!mz_zip_reader_init_file(&zip, chemin, 0)) return NULL;
        for (int i = 0; i < (int)mz_zip_reader_get_num_files(&zip) && !data; i++)
            if (!mz_zip_reader_is_file_a_directory(&zip, i)) data = (uint8_t *)mz_zip_reader_extract_to_heap(&zip, i, n, 0);
        mz_zip_reader_end(&zip);
    } else {
        FILE *f = fopen(chemin, "rb"); if (!f) return NULL;
        fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
        if (*n > 128u * 1024 * 1024) { fclose(f); return NULL; }        // trop gros pour une cartouche
        data = (uint8_t *)malloc(*n); fread(data, 1, *n, f); fclose(f);
    }
    return data;
}

static uint32_t crc(const uint8_t *d, size_t n) { return (uint32_t)mz_crc32(MZ_CRC32_INIT, d, n); }

// Essaie les variantes connues ; renvoie le nom officiel trouvé (ou NULL) et l'empreinte « brute ».
static const char *reconnaitre(const char *console, uint8_t *d, size_t n, uint32_t *brut)
{
    const char *nom;
    if (strcmp(console, "nes") == 0 && n > 16 && memcmp(d, "NES\x1a", 4) == 0) { d += 16; n -= 16; }
    *brut = crc(d, n);
    if ((nom = chercherCrc(*brut))) return nom;
    if (n % 1024 == 512 && (nom = chercherCrc(crc(d + 512, n - 512)))) return nom;        // en-tête de copieur
    if (strcmp(console, "megadrive") == 0 && n % 16384 == 512 && n > 512 && d[8] == 0xAA && d[9] == 0xBB) {
        size_t m = n - 512;                                                                  // .smd entrelacé
        uint8_t *out = (uint8_t *)malloc(m);
        for (size_t b = 0; b < m; b += 16384)
            for (size_t i = 0; i < 8192; i++) { out[b + 2 * i + 1] = d[512 + b + i]; out[b + 2 * i] = d[512 + b + 8192 + i]; }
        nom = chercherCrc(crc(out, m));
        free(out);
        if (nom) return nom;
    }
    return NULL;
}

// ---------- Nom de fichier et adresse de la jaquette (règles libretro-thumbnails) ----------
static void nomFichierJaquette(const char *nom, char *out, size_t n)
{
    size_t j = 0;
    for (const char *p = nom; *p && j + 1 < n; p++) out[j++] = strchr("&*/:`<>?\\|\"", *p) ? '_' : *p;
    out[j] = 0;
}
static void encoderUrl(const char *s, char *out, size_t n)
{
    static const char *hex = "0123456789ABCDEF";
    size_t j = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p && j + 4 < n; p++) {
        if (isalnum(*p) || strchr("-_.~()!,'", *p)) out[j++] = *p;
        else { out[j++] = '%'; out[j++] = hex[*p >> 4]; out[j++] = hex[*p & 15]; }
    }
    out[j] = 0;
}

// ---------- Résultats par jeu (remplis par le fil de fond) ----------
struct InfoJeu { volatile int etat; char nom[160]; char jaquette[320]; bool parNom; };   // etat : 0 à faire, 1 reconnu, 2 inconnu
static InfoJeu g_info[2048];
static volatile int g_infoFaits = 0, g_parNom = 0;
static volatile int g_jaqTelechargees = 0, g_jaqErreurs = 0, g_dernierCodeHttp = 0;

struct Travail { int nb; char console[16]; char dossier[128]; char noms[2048][160]; };   // copie : la liste peut changer
static Travail g_travail;

static void *filReconnaissance(void *)
{
    const char *c = g_travail.console;
    char dossierJaq[160], marque[400];
    mkdir(DOSSIER_DATA "/covers", 0777);
    snprintf(dossierJaq, sizeof dossierJaq, DOSSIER_DATA "/covers/%s", c);
    mkdir(dossierJaq, 0777);
    for (int i = 0; i < g_travail.nb; i++) {
        InfoJeu &inf = g_info[i];
        const char *fichierJeu = g_travail.noms[i];
        char chemin[400]; snprintf(chemin, sizeof chemin, "%s/%s", g_travail.dossier, fichierJeu);
        size_t n = 0; uint32_t brut = 0;
        uint8_t *d = lireJeu(chemin, &n);
        const char *nom = d ? reconnaitre(c, d, n, &brut) : NULL;
        free(d);
        if (!nom && (nom = chercherParNom(fichierJeu))) { inf.parNom = true; g_parNom++; }
        if (!nom) { inf.etat = 2; LOG("C3 %s : %08X inconnu", fichierJeu, brut); g_infoFaits++; continue; }
        snprintf(inf.nom, sizeof inf.nom, "%s", nom);
        char fichier[200]; nomFichierJaquette(nom, fichier, sizeof fichier);
        snprintf(inf.jaquette, sizeof inf.jaquette, "%s/%s.png", dossierJaq, fichier);
        inf.etat = 1;
        snprintf(marque, sizeof marque, "%s/%s.absente", dossierJaq, fichier);    // 404 déjà vu : on ne redemande pas
        struct stat st;
        if (stat(inf.jaquette, &st) != 0 && stat(marque, &st) != 0 && depotJaquettes(c)) {
            char enc[400], url[700];
            encoderUrl(fichier, enc, sizeof enc);
            snprintf(url, sizeof url, "https://raw.githubusercontent.com/libretro-thumbnails/%s/master/Named_Boxarts/%s.png",
                     depotJaquettes(c), enc);
            int code = httpTelecharger(url, inf.jaquette);
            g_dernierCodeHttp = code;
            if (code == 200) g_jaqTelechargees++;
            else { g_jaqErreurs++; if (code == 404) { FILE *m = fopen(marque, "w"); if (m) fclose(m); } }
        }
        g_infoFaits++;
    }
    LOG("C3 %s termine : %d jeux, %d par le nom, %d jaquettes telechargees, %d erreurs", c, g_travail.nb, g_parNom,
        g_jaqTelechargees, g_jaqErreurs);
    return NULL;
}

static void lancerReconnaissance(const char *console, int nb, const char *dossier)
{
    static bool lance = false;
    if (lance || nb <= 0) return;
    if (!chargerBase(console)) return;
    lance = true;
    g_travail.nb = nb;
    snprintf(g_travail.console, sizeof g_travail.console, "%s", console);
    snprintf(g_travail.dossier, sizeof g_travail.dossier, "%s", dossier);
    for (int i = 0; i < nb; i++) memcpy(g_travail.noms[i], g_jeux[i], sizeof g_travail.noms[i]);
    pthread_t t; pthread_create(&t, NULL, filReconnaissance, NULL);
}
