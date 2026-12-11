// D2 — Animation de démarrage (titre en lettres pixel) + écran « Qui joue ? » (profils).
// Profils : DOSSIER_DATA/profils.txt (une ligne par personne : nom|couleur|enfant), créé la 1re fois avec
// PROFILS_DEFAUT (config.h). Le profil choisi est gardé dans profil-actuel.txt.
#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include "moteur.h"
#include "son.h"
#include "ambiance_d7.h"
#include "titre_pixel.h"
#include "fond_fliperama.h"

struct Profil { char nom[48]; uint32_t couleur; bool enfant; };
static Profil g_profils[8];
static int g_nbProfils = 0, g_profil = 0;
static const char *FICHIER_PROFILS = DOSSIER_DATA "/profils.txt";

static void chargerProfils()
{
    FILE *f = fopen(FICHIER_PROFILS, "r");
    if (!f) {
        f = fopen(FICHIER_PROFILS, "w");
        if (f) { fputs(PROFILS_DEFAUT, f); fclose(f); }
        f = fopen(FICHIER_PROFILS, "r");
        LOG("PROFILS fichier cree avec les profils par defaut");
    }
    char l[128];
    while (f && fgets(l, sizeof l, f) && g_nbProfils < 8) {
        char *a = strchr(l, '|'); if (!a) continue; *a++ = 0;
        char *b = strchr(a, '|');
        Profil &p = g_profils[g_nbProfils++];
        snprintf(p.nom, sizeof p.nom, "%s", l);
        p.couleur = (uint32_t)strtoul(a, NULL, 16);
        p.enfant = b && atoi(b + 1) == 1;
    }
    if (f) fclose(f);
    if (FILE *c = fopen(DOSSIER_DATA "/profil-actuel.txt", "r")) {
        int i = 0; if (fscanf(c, "%d", &i) == 1 && i >= 0 && i < g_nbProfils) g_profil = i; fclose(c);
    }
    LOG("PROFILS %d profil(s), actuel : %s", g_nbProfils, g_nbProfils ? g_profils[g_profil].nom : "?");
}

static void choisirProfil(int i)
{
    g_profil = i;
    if (FILE *c = fopen(DOSSIER_DATA "/profil-actuel.txt", "w")) { fprintf(c, "%d\n", i); fclose(c); }
    LOG("PROFILS joueur : %s", g_profils[i].nom);
    appliquerAmbiance(i);           // D7 : musique, sons et thème de ce profil
}

// Petit air de démarrage : arpège montant (do, mi, sol, do aigu)
static Son g_sonIntro;
static void fabriquerIntro()
{
    const float notes[] = { 523.25f, 659.25f, 783.99f, 1046.5f };
    const int dureeNote = 48 * 140, fin = 48 * 600;
    g_sonIntro.frames = dureeNote * 3 + fin;
    g_sonIntro.data = (int16_t *)calloc(g_sonIntro.frames * 2, sizeof(int16_t));
    for (int n = 0; n < 4; n++) {
        int debut = n * dureeNote, longueur = n == 3 ? fin : dureeNote * 2;
        float ph = 0;
        for (int i = 0; i < longueur && debut + i < g_sonIntro.frames; i++) {
            float t = (float)i / longueur;
            ph += 2 * 3.14159265f * notes[n] / 48000;
            float env = (t < 0.02f ? t / 0.02f : 1.0f) * expf(-4.0f * t);
            float v = (sinf(ph) + 0.3f * sinf(2 * ph) + 0.1f * sinf(3 * ph)) * env * 0.22f;
            int k = (debut + i) * 2;
            int x = g_sonIntro.data[k] + (int)(v * 32767);
            g_sonIntro.data[k] = g_sonIntro.data[k + 1] = x > 32767 ? 32767 : x < -32768 ? -32768 : x;
        }
    }
}

static Police g_pGrand, g_pTitre, g_pMoyen, g_pPetit;
static void policesInterface()
{
    static bool fait = false; if (fait) return; fait = true;
    const char *f = "/app0/assets/fonts/Gontserrat-Regular.ttf";
    chargerPolice(g_pGrand, f, 150); chargerPolice(g_pTitre, f, 84);
    chargerPolice(g_pMoyen, f, 48); chargerPolice(g_pPetit, f, 32);
}

static float lisse(float t) { if (t < 0) t = 0; if (t > 1) t = 1; return t * t * (3 - 2 * t); }

// Image de fond 1920 × 1080 : une image du paquet (AVEC_CHATEAU) ou le fond pixel-art fabriqué par le programme.
static Image g_chateau;
static void chargerChateau()
{
    static bool fait = false; if (fait) return; fait = true;
#if AVEC_CHATEAU
    if (!chargerImage(g_chateau, "/app0/assets/images/chateau.jpg")) LOG("CHATEAU image introuvable");
#else
    fabriquerFondFliperama(g_chateau);
#endif
}
static void fondChateau(int assombrir)
{
    if (g_chateau.px) { image(g_chateau, 0, 0, W, H); if (assombrir) rect(0, 0, W, H, 0x05060F, assombrir); }
    else degrade(0x0A0C22, 0x1E0F44);
    if (THEMES[g_theme].force) rect(0, 0, W, H, THEMES[g_theme].teinte, THEMES[g_theme].force);   // D7 : thème de couleurs
}

// Texte avec ombre (lisible sur l'image)
static void texteOmbre(Police &p, const char *s, int y, uint32_t c, int op, int dec = 5)
{
    int x = (W - largeurTexte(p, s)) / 2;
    texte(p, s, x + dec, y + dec, 0x000000, op * 3 / 4);
    texte(p, s, x, y, c, op);
}

// Titres en lettres pixel-art (titre_pixel.h), fabriqués une fois
static TitrePixel g_tHaut, g_tRetro, g_tAppuie, g_tQui;
static void titresPixel()
{
    static bool fait = false; if (fait) return; fait = true;
    fabriquerTitrePixel(g_tHaut, TITRE_HAUT, PAL_OR);
    fabriquerTitrePixel(g_tRetro, TITRE_BAS, PAL_CYAN);
    fabriquerTitrePixel(g_tAppuie, "APPUIE SUR X", PAL_BLANC);
    fabriquerTitrePixel(g_tQui, "QUI JOUE ?", PAL_OR);
}
// Dessine un titre centré, échelle e ; chaque lettre peut tomber du ciel (debut = image où tombe la 1re lettre, -1 = déjà posé)
static void titre(const TitrePixel &t, int y, int e, int f = 1000, int debut = -1, int op = 256)
{
    int x0 = (W - t.largeur * e) / 2;
    for (int i = 0; i < t.n; i++) {
        float u = debut < 0 ? 1.0f : (f - debut - i * 5) / 16.0f;
        if (u <= 0) continue;
        if (u > 1) u = 1;
        float v = 1 - u, chute = v * v * 260 - sinf(u * 3.14159f) * 18;   // chute + petit rebond
        int o = (int)(op * fminf(1.0f, u * 2.5f));
        const Image &im = t.lettres[i];
        image(im, x0 + t.x[i] * e, y - (int)chute, im.w * e, im.h * e, o);
    }
}

// Écran-titre façon jeu 16 bits : l'image de fond sort de la nuit, le titre (TITRE_HAUT) tombe lettre par lettre,
// « RETRO GAMING » s'allume comme un néon, puis « APPUIE SUR X » clignote. X (ou OPTIONS) : la 1re fois
// termine l'animation, la 2e entre dans l'appli.
static void animationDemarrage(int &frame)
{
    policesInterface();
    chargerChateau();
    titresPixel();
    fabriquerIntro();
    jouer(g_sonIntro);
    const int POSE = 150;                 // tout est en place à cette image
    uint32_t prev = 0xFFFFFFFF;
    int sortie = -1;
    for (int f = 0;; f++) {
        OrbisPadData pd; scePadReadState(g_pad, &pd);
        uint32_t appui = pd.buttons & ~prev; prev = pd.buttons;
        if (sortie < 0 && (appui & (ORBIS_PAD_BUTTON_CROSS | ORBIS_PAD_BUTTON_OPTIONS))) {
            if (f < POSE) f = POSE;
            else { jouer(g_sonValider); sortie = f; }
        }
        // le château sort de la nuit avec un léger recul de caméra
        float z = 1.10f - 0.10f * lisse(f / 150.0f);
        int iw = (int)(W * z), ih = (int)(H * z);
        if (g_chateau.px) image(g_chateau, (W - iw) / 2, (H - ih) / 2 - (int)(300 * (z - 1)), iw, ih);
        else degrade(0x05060F, 0x140A2E);
        // assombrit le bas pour que le titre ressorte
        float a0 = lisse((f - 20) / 30.0f);
        for (int k = 0; k < 12; k++) rect(0, 600 + k * 20, W, 20, 0x05060F, (int)(11 * k * a0));
        rect(0, 840, W, H - 840, 0x05060F, (int)(130 * a0));
        titre(g_tHaut, 650, 9, f, 40);
        // néon : s'allume à l'image 115 avec deux petits ratés
        if (f >= 115) {
            int neon = (int)(256 * lisse((f - 115) / 10.0f));
            if ((f >= 121 && f < 125) || (f >= 131 && f < 134)) neon /= 4;
            titre(g_tRetro, 850, 6, f, -1, neon);
        }
        if (f >= POSE && ((f - POSE) % 60) < 40) titre(g_tAppuie, 1005, 3);
        float noir = 1 - lisse(f / 40.0f);
        if (sortie >= 0) noir = lisse((f - sortie) / 20.0f);
        if (noir > 0) rect(0, 0, W, H, 0x000000, (int)(256 * noir));
        presenter(++frame);
        if (sortie >= 0 && f - sortie >= 20) return;
    }
}

// ---------- D8 : code parental (4 boutons de la manette, <dossier de données>/parental.txt) ----------
// Demandé pour passer d'un profil enfant à un profil adulte. Sans code défini : pas de verrou.
// Code oublié : supprimer <dossier de données>/parental.txt par FTP.
static uint32_t g_code[4];
static int g_codeEtat = -1;                 // -1 pas lu, 0 aucun code, 1 code défini
static const uint32_t BOUTONS_CODE = ORBIS_PAD_BUTTON_CROSS | ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_SQUARE | ORBIS_PAD_BUTTON_TRIANGLE |
    ORBIS_PAD_BUTTON_L1 | ORBIS_PAD_BUTTON_R1 | ORBIS_PAD_BUTTON_L2 | ORBIS_PAD_BUTTON_R2 |
    ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT;

static bool codeDefini()
{
    if (g_codeEtat < 0) {
        g_codeEtat = 0;
        if (FILE *f = fopen(DOSSIER_DATA "/parental.txt", "r")) {
            unsigned a, b, c, d;
            if (fscanf(f, "%x %x %x %x", &a, &b, &c, &d) == 4 && a && b && c && d) { g_code[0] = a; g_code[1] = b; g_code[2] = c; g_code[3] = d; g_codeEtat = 1; }
            fclose(f);
        }
    }
    return g_codeEtat == 1;
}
static void enregistrerCode(const uint32_t *c)   // NULL : supprimer le code
{
    if (c) {
        if (FILE *f = fopen(DOSSIER_DATA "/parental.txt", "w")) { fprintf(f, "%x %x %x %x\n", c[0], c[1], c[2], c[3]); fclose(f); }
        memcpy(g_code, c, sizeof g_code); g_codeEtat = 1;
    } else { unlink(DOSSIER_DATA "/parental.txt"); g_codeEtat = 0; }
    LOG("D8 code parental %s", c ? "enregistre" : "supprime");
}

// Saisie de 4 boutons ; renvoie false si OPTIONS (annuler).
static bool saisirCode(int &frame, const char *titreEcran, const char *consigne, const char *erreur, uint32_t out[4])
{
    policesInterface(); chargerChateau();
    uint32_t prev = 0xFFFFFFFF;
    int n = 0, fini = -1;
    for (int f = 0;; f++) {
        OrbisPadData pd; scePadReadState(g_pad, &pd);
        uint32_t appui = pd.buttons & ~prev; prev = pd.buttons;
        if (fini < 0) {
            if (appui & ORBIS_PAD_BUTTON_OPTIONS) { jouer(g_sonRetour); return false; }
            uint32_t b = appui & BOUTONS_CODE;
            if (b) { b &= ~b + 1; out[n++] = b; jouer(g_sonDeplacer); if (n == 4) fini = f; }
        } else if (f - fini > 12) return true;
        fondChateau(210);
        texteCentre(g_pTitre, titreEcran, 360, 0xFFFFFF);
        texteCentre(g_pMoyen, consigne, 450, 0xC8CCE0);
        for (int k = 0; k < 4; k++) {
            int cx = W / 2 - 240 + k * 160;
            cercle(cx, 600, 46, 0xFFFFFF, 90);
            cercle(cx, 600, 38, k < n ? 0xFFFFFF : 0x101428, k < n ? 256 : 220);
        }
        if (erreur && erreur[0] && n == 0) texteCentre(g_pMoyen, erreur, 760, 0xFF9080);
        texteCentre(g_pPetit, "Appuie sur 4 boutons (X, Rond, Carré, Triangle, L1, R1, L2, R2 ou les flèches)   —   OPTIONS : annuler", H - 45, 0xB8C0E0);
        presenter(++frame);
    }
}
static bool demanderCode(int &frame)
{
    const char *erreur = "";
    for (;;) {
        uint32_t c[4];
        if (!saisirCode(frame, "Code parental", "Pour quitter le mode enfant", erreur, c)) return false;
        if (!memcmp(c, g_code, sizeof c)) { jouer(g_sonValider); LOG("D8 code parental bon"); return true; }
        jouer(g_sonRetour); erreur = "Mauvais code, essaie encore"; LOG("D8 mauvais code parental");
    }
}

// Écran « Qui joue ? » : Gauche / Droite pour choisir, X pour valider. Renvoie l'indice du profil.
static int ecranProfils(int &frame)
{
    policesInterface();
    chargerChateau();
    appliquerAmbiance(g_profil);    // D7 : la musique commence dès « Qui joue ? »
    int sel = g_profil;
    float pos = sel;
    uint32_t prev = 0xFFFFFFFF;
    for (int i = 0;; i++) {
        OrbisPadData pd; scePadReadState(g_pad, &pd);
        uint32_t appui = pd.buttons & ~prev; prev = pd.buttons;
        if ((appui & ORBIS_PAD_BUTTON_RIGHT) && sel < g_nbProfils - 1) { sel++; jouer(g_sonDeplacer); }
        if ((appui & ORBIS_PAD_BUTTON_LEFT) && sel > 0) { sel--; jouer(g_sonDeplacer); }
        if (appui & ORBIS_PAD_BUTTON_CROSS) {
            // D8 : un enfant ne passe pas sur un profil adulte sans le code parental
            if (g_profils[g_profil].enfant && !g_profils[sel].enfant && codeDefini() && !demanderCode(frame)) { prev = 0xFFFFFFFF; continue; }
            jouer(g_sonValider); choisirProfil(sel); return sel;
        }
        pos += (sel - pos) * 0.2f;
        float entree = lisse(i / 25.0f);

        fondChateau(170);
        titre(g_tQui, 150, 7, 1000, -1, (int)(256 * entree));
        const int ECART = 380;
        for (int p = 0; p < g_nbProfils; p++) {
            int cx = W / 2 + (int)((p - (g_nbProfils - 1) / 2.0f) * ECART);
            float proche = 1.0f - fminf(fabsf(p - pos), 1.0f);
            int r = (int)(120 + 30 * proche), cy = 560 - (int)(20 * proche);
            if (proche > 0.5f) cercle(cx, cy, r + 10, 0xFFFFFF, (int)(256 * (proche - 0.5f) * 2));
            cercle(cx, cy, r, g_profils[p].couleur, (int)(256 * entree));
            char initiale[8] = { 0 };
            const char *s = g_profils[p].nom; int n = 1;
            if ((unsigned char)s[0] >= 0xC0) n = (unsigned char)s[0] >= 0xE0 ? 3 : 2;
            memcpy(initiale, s, n);
            int lw = largeurTexte(g_pGrand, initiale);
            texte(g_pGrand, initiale, cx - lw / 2, cy + 52, 0xFFFFFF, (int)(256 * entree));
            int nw = largeurTexte(g_pMoyen, g_profils[p].nom);
            texte(g_pMoyen, g_profils[p].nom, cx - nw / 2, cy + r + 80, proche > 0.5f ? 0xFFFFFF : 0x9AA0C0, (int)(256 * entree));
            if (g_profils[p].enfant) {
                int ew = largeurTexte(g_pPetit, "mode enfant");
                texte(g_pPetit, "mode enfant", cx - ew / 2, cy + r + 130, 0xFFC070, (int)(256 * entree));
            }
        }
        texteCentre(g_pPetit, "Gauche / Droite : choisir   —   X : c’est moi !", H - 60, 0x8890B0);
        presenter(++frame);
    }
}
