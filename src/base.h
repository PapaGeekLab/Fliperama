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
static char *g_baseTexte = NULL;   // le texte du fichier : les noms pointent dedans
static uint32_t g_baseSignature = 0; // empreinte du fichier de base : si elle change (mise à jour), on refait tout

static int compCrc(const void *a, const void *b)
{ uint32_t x = ((const EntreeBase *)a)->crc, y = ((const EntreeBase *)b)->crc; return x < y ? -1 : x > y; }
static int compCle(const void *a, const void *b) { return strcmp(((const EntreeNom *)a)->cle, ((const EntreeNom *)b)->cle); }

static bool chargerBase(const char *console)
{
    char fichier[96]; snprintf(fichier, sizeof fichier, "/app0/db/%s.txt", console);
    free(g_base); free(g_noms); free(g_baseTexte);          // base de la console précédente
    g_base = NULL; g_noms = NULL; g_baseTexte = NULL; g_baseN = g_nomsN = 0;
    FILE *f = fopen(fichier, "rb");
    if (!f) { LOG("BASE introuvable : %s", fichier); return false; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *texte = (char *)malloc(n + 1); g_baseTexte = texte;
    fread(texte, 1, n, f); texte[n] = 0; fclose(f);
    g_baseSignature = (uint32_t)mz_crc32(MZ_CRC32_INIT, (const uint8_t *)texte, n);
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
        data = (uint8_t *)malloc(*n);
        if (!data) { fclose(f); LOG("C3 memoire insuffisante pour %s (%u octets)", chemin, (unsigned)*n); *n = 0; return NULL; }
        if (fread(data, 1, *n, f) != *n) { free(data); data = NULL; *n = 0; }
        fclose(f);
    }
    return data;
}

// ---------- Gros jeux (GBA…) : empreinte calculée par morceaux, sans charger tout le jeu en mémoire ----------
// Renvoie false si le jeu est petit : on le lit alors en entier (lireJeu), ce qui permet les variantes d'en-tête.
// Pour un .zip, l'empreinte (CRC32) est déjà écrite dans l'archive : rien à décompresser.
static const size_t SEUIL_GROS_JEU = 1024 * 1024;
static bool empreinteParMorceaux(const char *chemin, uint32_t *brut, uint32_t *sans512, bool *a512)
{
    *a512 = false;
    size_t l = strlen(chemin);
    if (l > 4 && strcasecmp(chemin + l - 4, ".zip") == 0) {
        mz_zip_archive zip; memset(&zip, 0, sizeof zip);
        if (!mz_zip_reader_init_file(&zip, chemin, 0)) return false;
        bool gros = false;
        for (int i = 0; i < (int)mz_zip_reader_get_num_files(&zip); i++) {
            if (mz_zip_reader_is_file_a_directory(&zip, i)) continue;
            mz_zip_archive_file_stat st;
            if (mz_zip_reader_file_stat(&zip, i, &st) && st.m_uncomp_size > SEUIL_GROS_JEU) { *brut = st.m_crc32; gros = true; }
            break;                                                      // premier fichier seulement, comme lireJeu
        }
        mz_zip_reader_end(&zip);
        return gros;
    }
    FILE *f = fopen(chemin, "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); size_t n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= SEUIL_GROS_JEU) { fclose(f); return false; }
    static uint8_t buf[64 * 1024];                                      // un seul fil de reconnaissance à la fois
    uint32_t c = MZ_CRC32_INIT, c512 = MZ_CRC32_INIT;
    size_t lu = 0, k;
    while ((k = fread(buf, 1, sizeof buf, f)) > 0) {
        c = (uint32_t)mz_crc32(c, buf, k);
        if (lu + k > 512) { size_t debut = lu < 512 ? 512 - lu : 0; c512 = (uint32_t)mz_crc32(c512, buf + debut, k - debut); }
        lu += k;
    }
    fclose(f);
    if (lu != n) return false;
    *brut = c; *sans512 = c512; *a512 = n % 1024 == 512;
    return true;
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
static int g_recoConsole = -1;            // console dont g_info contient les résultats
static volatile int g_recoStop = 0;       // demande au fil de s'arrêter (changement de console)
static bool infoReconnue(int i) { return g_recoConsole == g_console && estLibretro(g_console) && g_info[i].etat == 1; }

struct Travail { int nb; char console[16]; char dossier[128]; char noms[2048][160]; };   // copie : la liste peut changer
static Travail g_travail;

// ---------- Mémoire de la reconnaissance : un fichier par console (covers/<console>/reconnus.txt) ----------
// Une ligne par jeu : fichier, taille, date, état, par le nom, nom officiel. Un jeu dont la taille et la date
// n'ont pas changé n'est pas relu. Tout est refait si la base de noms change (mise à jour) ou si FORMAT_MEMOIRE change.
static const int FORMAT_MEMOIRE = 1;
struct Souvenir { char fichier[160]; long long taille, date; int etat; int parNom; char nom[160]; };
static Souvenir g_souv[2048]; static int g_souvN = 0;
static int compSouvenir(const void *a, const void *b) { return strcmp(((const Souvenir *)a)->fichier, ((const Souvenir *)b)->fichier); }

static void cheminMemoire(const char *console, char *out, size_t n) { snprintf(out, n, DOSSIER_DATA "/covers/%s/reconnus.txt", console); }

static void chargerMemoire(const char *console)
{
    g_souvN = 0;
    char chemin[200]; cheminMemoire(console, chemin, sizeof chemin);
    FILE *f = fopen(chemin, "rb"); if (!f) { LOG("C3 %s : pas encore de memoire de reconnaissance", console); return; }
    static char ligne[512];
    unsigned format = 0, sig = 0;
    if (!fgets(ligne, sizeof ligne, f) || sscanf(ligne, "MEMOIRE %u %x", &format, &sig) != 2
        || (int)format != FORMAT_MEMOIRE || sig != g_baseSignature) {
        fclose(f); LOG("C3 %s : memoire perimee (base mise a jour), tout est refait", console); return;
    }
    while (g_souvN < 2048 && fgets(ligne, sizeof ligne, f)) {
        char *champ[6]; int k = 0; char *p = ligne;
        size_t l = strlen(p); while (l && (p[l - 1] == '\n' || p[l - 1] == '\r')) p[--l] = 0;
        while (k < 6) { champ[k++] = p; if (k == 6) break; p = strchr(p, '\t'); if (!p) break; *p++ = 0; }
        if (k < 6) continue;
        Souvenir &s = g_souv[g_souvN];
        snprintf(s.fichier, sizeof s.fichier, "%s", champ[0]);
        s.taille = strtoll(champ[1], NULL, 10); s.date = strtoll(champ[2], NULL, 10);
        s.etat = atoi(champ[3]); s.parNom = atoi(champ[4]);
        snprintf(s.nom, sizeof s.nom, "%s", champ[5]);
        if (s.etat == 1 || s.etat == 2) g_souvN++;
    }
    fclose(f);
    qsort(g_souv, g_souvN, sizeof(Souvenir), compSouvenir);
    LOG("C3 %s : %d jeux deja reconnus en memoire", console, g_souvN);
}

static const Souvenir *chercherSouvenir(const char *fichier, long long taille, long long date)
{
    Souvenir cle; snprintf(cle.fichier, sizeof cle.fichier, "%s", fichier);
    const Souvenir *s = (const Souvenir *)bsearch(&cle, g_souv, g_souvN, sizeof(Souvenir), compSouvenir);
    return s && s->taille == taille && s->date == date ? s : NULL;
}

// Écrit d'abord dans un fichier temporaire, puis le renomme : un arrêt brutal ne laisse jamais un fichier à moitié écrit.
static void ecrireMemoire(const char *console, const long long *taille, const long long *date)
{
    char chemin[200], tmp[210]; cheminMemoire(console, chemin, sizeof chemin);
    snprintf(tmp, sizeof tmp, "%s.tmp", chemin);
    FILE *f = fopen(tmp, "wb"); if (!f) { LOG("C3 %s : impossible d'ecrire la memoire", console); return; }
    fprintf(f, "MEMOIRE %d %08X\n", FORMAT_MEMOIRE, g_baseSignature);
    int n = 0;
    for (int i = 0; i < g_travail.nb; i++) {
        const InfoJeu &inf = g_info[i];
        if (strchr(g_travail.noms[i], '\t') || strchr(g_travail.noms[i], '\n')) continue;
        if (inf.etat != 1 && inf.etat != 2) {                       // pas encore vu (arrêt en route) : on garde l'ancien souvenir
            Souvenir cle; snprintf(cle.fichier, sizeof cle.fichier, "%s", g_travail.noms[i]);
            const Souvenir *s = (const Souvenir *)bsearch(&cle, g_souv, g_souvN, sizeof(Souvenir), compSouvenir);
            if (s) { fprintf(f, "%s\t%lld\t%lld\t%d\t%d\t%s\n", s->fichier, s->taille, s->date, s->etat, s->parNom, s->nom); n++; }
            continue;
        }
        fprintf(f, "%s\t%lld\t%lld\t%d\t%d\t%s\n", g_travail.noms[i], taille[i], date[i], inf.etat, inf.parNom ? 1 : 0,
                inf.etat == 1 ? inf.nom : "-");
        n++;
    }
    bool ok = fclose(f) == 0;
    if (ok) { remove(chemin); ok = rename(tmp, chemin) == 0; }
    LOG("C3 %s : memoire ecrite (%d jeux)%s", console, n, ok ? "" : " ECHEC");
}

static void *filReconnaissance(void *)
{
    const char *c = g_travail.console;
    char dossierJaq[160], marque[400];
    mkdir(DOSSIER_DATA "/covers", 0777);
    snprintf(dossierJaq, sizeof dossierJaq, DOSSIER_DATA "/covers/%s", c);
    mkdir(dossierJaq, 0777);
    static long long s_taille[2048], s_date[2048];
    int dejaConnus = 0;
    for (int i = 0; i < g_travail.nb && !g_recoStop; i++) {
        InfoJeu &inf = g_info[i];
        const char *fichierJeu = g_travail.noms[i];
        char chemin[400]; snprintf(chemin, sizeof chemin, "%s/%s", g_travail.dossier, fichierJeu);
        uint32_t brut = 0, sans512 = 0; bool a512 = false;
        const char *nom = NULL;
        struct stat stJeu;
        if (stat(chemin, &stJeu) == 0) { s_taille[i] = (long long)stJeu.st_size; s_date[i] = (long long)stJeu.st_mtime; }
        else { s_taille[i] = -1; s_date[i] = -1; }
        const Souvenir *sv = s_taille[i] >= 0 ? chercherSouvenir(fichierJeu, s_taille[i], s_date[i]) : NULL;
        if (sv) {
            dejaConnus++;
            inf.parNom = sv->parNom != 0; if (inf.parNom) g_parNom++;
            if (sv->etat == 2) { inf.etat = 2; g_infoFaits++; continue; }
            nom = sv->nom;
        } else
        // gros jeu : par morceaux (sauf Mega Drive, dont le format .smd entrelacé doit être lu en entier)
        if (strcmp(c, "megadrive") != 0 && empreinteParMorceaux(chemin, &brut, &sans512, &a512)) {
            nom = chercherCrc(brut);
            if (!nom && a512) nom = chercherCrc(sans512);                 // en-tête de copieur
        } else {
            size_t n = 0;
            uint8_t *d = lireJeu(chemin, &n);
            nom = d ? reconnaitre(c, d, n, &brut) : NULL;
            free(d);
        }
        if (!sv && !nom && (nom = chercherParNom(fichierJeu))) { inf.parNom = true; g_parNom++; }
        if (!sv && i < 40) LOG("C3 jeu %d : %s -> %s", i + 1, fichierJeu, nom ? nom : "(inconnu)");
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
            LOG("C3 jaquette %d/%d : %s", i + 1, g_travail.nb, fichier);
            int code = httpTelecharger(url, inf.jaquette);
            g_dernierCodeHttp = code;
            LOG("C3 jaquette %d : code %d", i + 1, code);
            if (code == 200) g_jaqTelechargees++;
            else { g_jaqErreurs++; if (code == 404) { FILE *m = fopen(marque, "w"); if (m) fclose(m); } }
        }
        g_infoFaits++;
    }
    LOG("C3 %s termine : %d jeux (%d deja en memoire), %d par le nom, %d jaquettes telechargees, %d erreurs", c, g_travail.nb,
        dejaConnus, g_parNom, g_jaqTelechargees, g_jaqErreurs);
    if (dejaConnus < g_infoFaits) ecrireMemoire(c, s_taille, s_date);   // quelque chose de nouveau à retenir
    return NULL;
}

// Une fois par console : au changement de console, le fil précédent est arrêté (après le jeu en cours) puis relancé.
static pthread_t g_recoFil; static bool g_recoActif = false;
static void lancerReconnaissance(int idConsole, int nb)
{
    if (idConsole == g_recoConsole || nb <= 0 || !estLibretro(idConsole)) return;
    if (g_recoActif) { g_recoStop = 1; pthread_join(g_recoFil, NULL); g_recoActif = false; }
    g_recoStop = 0;
    g_recoConsole = idConsole;
    for (int i = 0; i < 2048; i++) { g_info[i].etat = 0; g_info[i].parNom = false; }
    g_infoFaits = g_parNom = g_jaqTelechargees = g_jaqErreurs = 0;
    const char *console = CONSOLES[idConsole].id;
    if (!chargerBase(console)) { for (int i = 0; i < nb; i++) g_info[i].etat = 2; g_infoFaits = nb; return; }
    chargerMemoire(console);
    g_travail.nb = nb;
    snprintf(g_travail.console, sizeof g_travail.console, "%s", console);
    snprintf(g_travail.dossier, sizeof g_travail.dossier, "%s", CONSOLES[idConsole].dossier);
    for (int i = 0; i < nb; i++) memcpy(g_travail.noms[i], g_jeux[i], sizeof g_travail.noms[i]);
    // pile large : le réseau sécurisé (HTTPS) utilise beaucoup la pile du fil qui télécharge
    pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 1024 * 1024);
    g_recoActif = pthread_create(&g_recoFil, &at, filReconnaissance, NULL) == 0;
    pthread_attr_destroy(&at);
    LOG("C3 %s : reconnaissance de %d jeux lancee", console, nb);
}
