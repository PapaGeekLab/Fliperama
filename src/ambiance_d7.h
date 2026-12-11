// D7 — Ambiance : musique d'ambiance (airs originaux composés pour l'appli, fabriqués par calcul en style 8-bit),
// sons d'interface au choix (classiques, 8-bit, coupés) et thèmes de couleurs. Tout est désactivable, réglé par profil
// dans <dossier de données>/ambiance.txt (une ligne par profil : profil musique volume sons thème).
// Inclus par profils.h (après son.h).
#pragma once
#include <pthread.h>
#include <math.h>
#include "son.h"

// ---------- Réglages ----------
enum { MUS_CHATEAU, MUS_ARCADE, MUS_COUPEE, NB_MUSIQUES };
static const char *NOMS_MUSIQUES[] = { "Château (calme)", "Arcade (entraînante)", "Coupée" };
enum { SONS_CLASSIQUES, SONS_8BIT, SONS_COUPES, NB_JEUX_SONS };
static const char *NOMS_SONS[] = { "Classiques", "8-bit", "Coupés" };
struct Theme { const char *nom; uint32_t teinte; int force; uint32_t accent; };
static const Theme THEMES[] = {
    { "Nuit",  0x000000,  0, 0x3A7BFF },
    { "Aube",  0xFF7A3D, 55, 0xFF9A50 },
    { "Néon",  0xD03CFF, 60, 0xE060FF },
    { "Forêt", 0x2FBF71, 50, 0x3FD080 },
    { "Glace", 0x4FC3FF, 55, 0x70D8FF },
};
static const int NB_THEMES = sizeof THEMES / sizeof *THEMES;

struct Ambiance { int musique = MUS_CHATEAU, volume = 6, sons = SONS_CLASSIQUES, theme = 0; };
static Ambiance g_ambiances[8];
static Ambiance g_amb;                // réglages du profil actuel
static int g_theme = 0;               // utilisé par fondChateau
static const char *FICHIER_AMBIANCE = DOSSIER_DATA "/ambiance.txt";

static void chargerAmbiances()
{
    static bool fait = false; if (fait) return; fait = true;
    FILE *f = fopen(FICHIER_AMBIANCE, "r");
    int p, m, v, s, t;
    while (f && fscanf(f, "%d %d %d %d %d", &p, &m, &v, &s, &t) == 5)
        if (p >= 0 && p < 8) {
            Ambiance &a = g_ambiances[p];
            a.musique = m >= 0 && m < NB_MUSIQUES ? m : MUS_CHATEAU;
            a.volume = v >= 0 && v <= 10 ? v : 6;
            a.sons = s >= 0 && s < NB_JEUX_SONS ? s : SONS_CLASSIQUES;
            a.theme = t >= 0 && t < NB_THEMES ? t : 0;
        }
    if (f) fclose(f);
}
static void enregistrerAmbiances(int nbProfils)
{
    if (FILE *f = fopen(FICHIER_AMBIANCE, "w")) {
        for (int p = 0; p < (nbProfils > 0 ? nbProfils : 1); p++) {
            const Ambiance &a = g_ambiances[p];
            fprintf(f, "%d %d %d %d %d\n", p, a.musique, a.volume, a.sons, a.theme);
        }
        fclose(f);
    }
}

// ---------- Composition ----------
// Une croche par case. -1 : silence ; -2 : la note précédente continue.
static const int ACCORDS[][3] = {
    { 57, 60, 64 },   // 0 la mineur
    { 53, 57, 60 },   // 1 fa
    { 48, 52, 55 },   // 2 do
    { 55, 59, 62 },   // 3 sol
    { 52, 56, 59 },   // 4 mi majeur
};
// « Château » : calme, 84 battements par minute
static const int CHATEAU_ACCORDS[8] = { 0, 1, 2, 3, 0, 1, 3, 4 };
static const int CHATEAU_MELODIE[64] = {
    76, -2, 72, -2, 69, -2, 72, 74,
    72, -2, 69, -2, 65, -2, -2, -1,
    67, -2, 72, -2, 76, -2, 79, -2,
    77, -2, 76, 74, -2, -2, 71, -1,
    76, -2, 72, -2, 69, -2, 72, 74,
    77, -2, 76, -2, 72, -2, 69, -2,
    71, -2, 74, -2, 79, -2, 77, 76,
    74, -2, 71, -2, 68, -2, -2, -1,
};
// « Arcade » : entraînante, 132 battements par minute
static const int ARCADE_ACCORDS[8] = { 2, 3, 0, 1, 2, 3, 1, 3 };
static const int ARCADE_MELODIE[64] = {
    72, 72, 79, -2, 76, -2, 72, -2,
    74, 74, 79, -2, 74, -2, 71, -2,
    72, -2, 76, -2, 81, -2, 79, 76,
    77, -2, -2, 76, 74, -2, 72, -2,
    72, 72, 79, -2, 76, -2, 84, -2,
    83, -2, 79, -2, 74, -2, 71, -2,
    77, -2, 81, -2, 84, -2, 81, 77,
    79, -2, -2, -2, 74, -2, 71, 74,
};

static float freqMidi(int n) { return 440.0f * powf(2.0f, (n - 69) / 12.0f); }
static float onde(float phase, int forme)   // phase en tours ; 0 douce, 1 carrée 25 %, 2 triangle, 3 carrée 12,5 %
{
    float x = phase - floorf(phase);
    switch (forme) {
    case 0: return sinf(x * 6.2831853f) + 0.22f * sinf(x * 3 * 6.2831853f);
    case 1: return x < 0.25f ? 1.0f : -1.0f;
    case 2: return x < 0.5f ? 4 * x - 1 : 3 - 4 * x;
    default: return x < 0.125f ? 1.0f : -1.0f;
    }
}
// Ajoute une note (enveloppe : attaque courte, décroissance vers 70 %, relâche à la fin)
static void ajouterNote(float *g, float *d, int total, int debut, int longueur, float f, int forme, float vol, float pan, bool percu, float vibrato)
{
    float ph = 0;
    int att = 48 * 4, rel = 48 * 25;
    for (int i = 0; i < longueur + rel && debut + i < total; i++) {
        float e;
        if (i < att) e = (float)i / att;
        else if (percu) e = expf(-(float)(i - att) / (48 * 70));
        else e = 0.7f + 0.3f * expf(-(float)(i - att) / (48 * 90));
        if (i >= longueur) e *= 1.0f - (float)(i - longueur) / rel;
        float fv = vibrato > 0 && i > 48 * 150 ? f * (1 + vibrato * sinf(i * 6.2831853f * 5.5f / 48000)) : f;
        ph += fv / 48000;
        float v = onde(ph, forme) * e * vol;
        g[debut + i] += v * (1 - pan); d[debut + i] += v * (1 + pan);
    }
}
static unsigned g_alea = 12345;
static float bruit() { g_alea = g_alea * 1103515245u + 12345u; return ((g_alea >> 16) & 0x7FFF) / 16384.0f - 1.0f; }
static void ajouterBatterie(float *g, float *d, int total, int debut, int type)   // 0 grosse caisse, 1 caisse claire, 2 charleston
{
    int n = type == 0 ? 48 * 90 : type == 1 ? 48 * 130 : 48 * 30;
    float ph = 0, avant = 0;
    for (int i = 0; i < n && debut + i < total; i++) {
        float t = (float)i / n, v;
        if (type == 0) { ph += (150 - 100 * t) / 48000; v = sinf(ph * 6.2831853f) * (1 - t) * 0.45f; }
        else if (type == 1) { ph += 190.0f / 48000; v = (bruit() * 0.7f + 0.3f * sinf(ph * 6.2831853f)) * (1 - t) * (1 - t) * 0.20f; }
        else { float b = bruit(); v = (b - avant) * (1 - t) * 0.05f; avant = b; }
        g[debut + i] += v; d[debut + i] += v;
    }
}

static void composer(Son &s, int bpm, const int *accords, const int *melodie, bool arcade)
{
    int croche = 48000 * 60 / bpm / 2, total = croche * 64;
    float *g = (float *)calloc(total, sizeof(float)), *d = (float *)calloc(total, sizeof(float));
    // mélodie
    for (int k = 0; k < 64; k++) {
        if (melodie[k] < 0) continue;
        int l = 1; while (k + l < 64 && melodie[k + l] == -2) l++;
        ajouterNote(g, d, total, k * croche, l * croche - 48 * 10, freqMidi(melodie[k]), arcade ? 1 : 0, arcade ? 0.16f : 0.24f, 0, false, arcade ? 0 : 0.006f);
    }
    for (int m = 0; m < 8; m++) {
        const int *a = ACCORDS[accords[m]];
        int debutMesure = m * 8 * croche;
        // arpège en doubles croches, un peu à droite
        for (int k = 0; k < 16; k++) {
            int note = a[k % 3] + 12 + (k % 6 >= 3 ? 12 : 0);
            ajouterNote(g, d, total, debutMesure + k * croche / 2, croche / 2 - 48 * 8, freqMidi(note), 3, arcade ? 0.05f : 0.045f, 0.45f, true, 0);
        }
        // basse
        int racine = a[0] - 12;
        if (arcade)
            for (int k = 0; k < 8; k++) ajouterNote(g, d, total, debutMesure + k * croche, croche - 48 * 20, freqMidi(racine + (k % 2 ? 12 : 0)), 2, 0.30f, 0, false, 0);
        else
            for (int k = 0; k < 2; k++) ajouterNote(g, d, total, debutMesure + k * 4 * croche, 4 * croche - 48 * 40, freqMidi(racine), 2, 0.30f, 0, false, 0);
        // batterie (Arcade seulement)
        if (arcade)
            for (int k = 0; k < 8; k++) {
                if (k == 0 || k == 4 || k == 5) ajouterBatterie(g, d, total, debutMesure + k * croche, 0);
                if (k == 2 || k == 6) ajouterBatterie(g, d, total, debutMesure + k * croche, 1);
                ajouterBatterie(g, d, total, debutMesure + k * croche + croche / 2, 2);
            }
    }
    // la fin de la boucle (relâche des dernières notes) revient au début
    float crete = 0.001f;
    for (int i = 0; i < total; i++) { crete = fmaxf(crete, fabsf(g[i])); crete = fmaxf(crete, fabsf(d[i])); }
    float k = 0.55f / crete;
    s.frames = total;
    s.data = (int16_t *)malloc((size_t)total * 4);
    for (int i = 0; i < total; i++) { s.data[i * 2] = (int16_t)(g[i] * k * 32767); s.data[i * 2 + 1] = (int16_t)(d[i] * k * 32767); }
    free(g); free(d);
}

static Son g_musiques[2];
static volatile bool g_musiquesPretes = false;
static void musiqueAppliquer();
static void *filComposer(void *)
{
    composer(g_musiques[MUS_CHATEAU], 84, CHATEAU_ACCORDS, CHATEAU_MELODIE, false);
    composer(g_musiques[MUS_ARCADE], 132, ARCADE_ACCORDS, ARCADE_MELODIE, true);
    __sync_synchronize();
    g_musiquesPretes = true;
    LOG("D7 musiques pretes (%d et %d images)", g_musiques[0].frames, g_musiques[1].frames);
    musiqueAppliquer();      // la musique démarre dès qu'elle est prête
    return NULL;
}

// ---------- Sons d'interface ----------
static void fabriquerBip8(Son &s, float f0, float f1, int ms, float force)
{
    s.frames = 48 * ms;
    s.data = (int16_t *)malloc(s.frames * 4);
    float ph = 0;
    for (int i = 0; i < s.frames; i++) {
        float t = (float)i / s.frames;
        float f = t < 0.5f ? f0 : f1;                 // deux notes sèches, façon console 8-bit
        ph += f / 48000;
        float v = onde(ph, 1) * (1 - t) * force * 0.6f;
        int16_t e = (int16_t)(v * 32767);
        s.data[i * 2] = e; s.data[i * 2 + 1] = e;
    }
}
static int g_jeuSonsFait = SONS_CLASSIQUES;
static void changerJeuDeSons(int jeu)
{
    g_sonsCoupes = jeu == SONS_COUPES;
    if (jeu == SONS_COUPES || jeu == g_jeuSonsFait || g_sonPort < 0) return;
    pthread_mutex_lock(&g_sonMtx);
    for (Voix &v : g_voix) v.son = NULL;
    Son *tous[] = { &g_sonDeplacer, &g_sonValider, &g_sonRetour, &g_sonPage };
    for (Son *s : tous) { free(s->data); s->data = NULL; }
    if (jeu == SONS_8BIT) {
        fabriquerBip8(g_sonDeplacer, 1760, 1760, 30, 0.22f);
        fabriquerBip8(g_sonValider, 1046, 1568, 110, 0.32f);
        fabriquerBip8(g_sonRetour, 784, 523, 100, 0.30f);
        fabriquerBip8(g_sonPage, 880, 1318, 70, 0.25f);
    } else {
        fabriquerBip(g_sonDeplacer, 1400, 1500, 35, 0.18f);
        fabriquerBip(g_sonValider, 700, 1400, 120, 0.35f);
        fabriquerBip(g_sonRetour, 900, 500, 110, 0.30f);
        fabriquerBip(g_sonPage, 600, 900, 80, 0.25f);
    }
    g_jeuSonsFait = jeu;
    pthread_mutex_unlock(&g_sonMtx);
}

// ---------- Appliquer ----------
static void musiqueAppliquer()
{
    static bool lance = false;
    if (!lance && g_sonPort >= 0) {
        lance = true;
        pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 256 * 1024);
        pthread_t t; pthread_create(&t, &at, filComposer, NULL);
        pthread_attr_destroy(&at);
    }
    if (g_amb.musique == MUS_COUPEE || g_amb.volume == 0 || !g_musiquesPretes) { g_musiqueCible = 0; return; }
    const Son *voulue = &g_musiques[g_amb.musique];
    if (g_musique != voulue) {
        pthread_mutex_lock(&g_sonMtx);
        g_musique = voulue; g_musiquePos = 0; g_musiqueVol = 0;
        pthread_mutex_unlock(&g_sonMtx);
    }
    g_musiqueCible = g_amb.volume * 150 / 10;
}

static void appliquerAmbiance(int profil)
{
    chargerAmbiances();
    if (profil < 0 || profil >= 8) profil = 0;
    g_amb = g_ambiances[profil];
    g_theme = g_amb.theme;
    changerJeuDeSons(g_amb.sons);
    musiqueAppliquer();
    LOG("D7 ambiance profil %d : musique %s, volume %d, sons %s, theme %s", profil, NOMS_MUSIQUES[g_amb.musique], g_amb.volume, NOMS_SONS[g_amb.sons], THEMES[g_theme].nom);
}
