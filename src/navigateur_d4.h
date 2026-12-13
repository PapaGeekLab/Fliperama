// D4 — Trois façons d'afficher les jeux (30/11/2026), devant l'image de fond :
//   ① carrousel de jaquettes, ② liste avec grande jaquette à droite, ③ boîte en 3D qu'on fait tourner.
// Triangle change d'affichage (gardé dans <dossier de données>/affichage.txt).
// Les jaquettes sont lues par un fil de fond (pas de saccade) dans un petit cache autour du jeu choisi ;
// sans jaquette, on fabrique une jaquette de remplacement (couleur de la console, cartouche pixel, titre).
#pragma once
#include <pthread.h>
#include <math.h>
#include "profils.h"
#include "consoles_d3.h"
#include "jeux.h"
#include "base.h"

// ---------- Noms ----------
// « Super Mario Bros. (World) [!] » → « Super Mario Bros. »
static void nettoyerNom(const char *s, char *out, size_t n)
{
    size_t k = 0; int prof = 0;
    for (; *s && k + 1 < n; s++) {
        if (*s == '(' || *s == '[') { prof++; continue; }
        if (*s == ')' || *s == ']') { if (prof) prof--; continue; }
        if (!prof) out[k++] = *s;
    }
    while (k && out[k - 1] == ' ') k--;
    out[k] = 0;
    // « Legend of Zelda, The » → « The Legend of Zelda »
    char *v = strstr(out, ", The");
    if (v && v[5] == 0) { char t[200]; *v = 0; snprintf(t, sizeof t, "The %s", out); snprintf(out, n, "%s", t); }
}

static void nomDuJeu(int i, char *out, size_t n)
{
    char brut[200];
    if (infoReconnue(i)) snprintf(brut, sizeof brut, "%s", g_info[i].nom);
    else nomAffiche(g_jeux[i], brut, sizeof brut);
    nettoyerNom(brut, out, n);
    if (!out[0]) snprintf(out, n, "%s", brut);
}

static uint32_t couleurConsole(int console)
{
    for (const CarteConsole &c : CARTES) if (c.console == console) return c.couleur;
    return 0x6A4FB8;
}
static const char *nomPixelConsole(int console)
{
    for (const CarteConsole &c : CARTES) if (c.console == console) return c.nom;
    return "";
}

// ---------- Dessin dans une image (fil de fond) ----------
static void blitImage(Image &dst, const Image &src, int x0, int y0, int e)
{
    for (int y = 0; y < src.h * e; y++)
        for (int x = 0; x < src.w * e; x++) {
            int dx = x0 + x, dy = y0 + y;
            if (dx < 0 || dy < 0 || dx >= dst.w || dy >= dst.h) continue;
            uint32_t s = src.px[(y / e) * src.w + x / e];
            if (s >> 24) dst.px[dy * dst.w + dx] = s;
        }
}
static void texteDansImage(Image &im, Police &p, const char *s, int x, int yBase, uint32_t c)
{
    while (*s) {
        Lettre *l = lettre(p, utf8(s));
        if (l->bmp)
            for (int j = 0; j < l->h; j++)
                for (int i = 0; i < l->w; i++) {
                    int px = x + l->gauche + i, py = yBase - l->haut + j;
                    if (px < 0 || py < 0 || px >= im.w || py >= im.h) continue;
                    int a = l->bmp[j * l->w + i];
                    if (a) im.px[py * im.w + px] = 0xFF000000u | melanger(im.px[py * im.w + px], c, a + 1);
                }
        x += l->avance;
    }
}

static Police g_pJaq;   // réservée au fil des jaquettes (FreeType : une police par fil)

static const int JW = 360, JH = 500;
static void fabriquerRemplacement(Image &im, int console, const char *nom)
{
    uint32_t col = couleurConsole(console);
    free(im.px);
    im.px = (uint32_t *)malloc(JW * JH * 4);
    if (!im.px) { im.w = im.h = 0; LOG("D4 memoire pleine : pas de jaquette de remplacement"); return; }
    im.w = JW; im.h = JH;
    for (int y = 0; y < JH; y++) {
        uint32_t c = melanger(assombrir(col, 22), assombrir(col, 55), y * 256 / JH);
        for (int x = 0; x < JW; x++) im.px[y * JW + x] = 0xFF000000u | c;
    }
    for (int y = 0; y < 70; y++) for (int x = 0; x < JW; x++) im.px[y * JW + x] = 0xFF000000u | col;
    for (int y = 0; y < JH; y++) for (int x = 0; x < JW; x++)
        if (x < 6 || y < 6 || x >= JW - 6 || y >= JH - 6) im.px[y * JW + x] = 0xFF000000u | melanger(col, 0xFFFFFF, 90);
    TitrePixel t; fabriquerTitrePixel(t, nomPixelConsole(console), PAL_BLANC);
    int e = t.largeur * 3 <= JW - 40 ? 3 : 2;
    int x0 = (JW - t.largeur * e) / 2;
    for (int i = 0; i < t.n; i++) { blitImage(im, t.lettres[i], x0 + t.x[i] * e, 12, e); free(t.lettres[i].px); }
    Image cart; spritePixel(cart, SPRITE_CARTOUCHE, sizeof SPRITE_CARTOUCHE / sizeof *SPRITE_CARTOUCHE, col);
    blitImage(im, cart, (JW - cart.w * 8) / 2, 110, 8);
    free(cart.px);
    // titre coupé en lignes (au plus 4)
    char mots[200]; snprintf(mots, sizeof mots, "%s", nom);
    char ligne[200] = ""; int y = 340, nb = 0;
    char *reste = NULL;
    for (char *m = strtok_r(mots, " ", &reste); m && nb < 4; m = strtok_r(NULL, " ", &reste)) {
        char essai[200]; snprintf(essai, sizeof essai, "%s%s%s", ligne, ligne[0] ? " " : "", m);
        if (ligne[0] && largeurTexte(g_pJaq, essai) > JW - 36) {
            texteDansImage(im, g_pJaq, ligne, (JW - largeurTexte(g_pJaq, ligne)) / 2, y, 0xFFFFFF);
            y += 42; nb++; snprintf(ligne, sizeof ligne, "%s", m);
        } else snprintf(ligne, sizeof ligne, "%s", essai);
    }
    if (ligne[0] && nb < 4) texteDansImage(im, g_pJaq, ligne, (JW - largeurTexte(g_pJaq, ligne)) / 2, y, 0xFFFFFF);
}

// ---------- D6 : la vue (Tous / Favoris / Récents, filtrée par la recherche) ----------
static int g_vue[2048], g_nbVue = 0;   // position dans la vue → numéro du jeu dans g_jeux
static int g_posVue[2048];             // numéro du jeu → position dans la vue (-1 : pas dans la vue)
static bool g_fav[2048];               // le jeu est un favori du profil

// ---------- Cache des jaquettes ----------
struct Jaq { volatile int etat; int console, jeu, infoEtat; bool remplacement; char nom[160], chemin[320]; Image im; };   // etat : 0 libre, 1 demandée, 2 prête
static const int NB_JAQ = 40;
static Jaq g_jaqs[NB_JAQ];
static pthread_mutex_t g_jaqMtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_jaqCond = PTHREAD_COND_INITIALIZER;
static int g_jaqSel = 0;   // position choisie dans la vue (le fil sert d'abord les plus proches)
static int distanceVue(int jeu) { int p = jeu >= 0 && jeu < 2048 ? g_posVue[jeu] : -1; return p < 0 ? 1 << 19 : abs(p - g_jaqSel); }

// Diagnostic : mémoire libre du programme (journal), pour comprendre les plantages au défilé des jeux
extern "C" int32_t memFlexDispo(size_t *) __asm__("sceKernelAvailableFlexibleMemorySize");
static void logMemoire(const char *ou)
{
    size_t flex = 0; int r = memFlexDispo(&flex);
    size_t lo = 0, hi = 1024;                                   // plus gros bloc obtenu par malloc, en Mo (recherche par moitiés)
    while (lo < hi) { size_t m = (lo + hi + 1) / 2; void *p = malloc(m << 20); if (p) { free(p); lo = m; } else hi = m - 1; }
    LOG("MEM %s : flexible libre %u Mo (%x), plus gros bloc %u Mo", ou, (unsigned)(flex >> 20), r, (unsigned)lo);
}

static void *filJaquettes(void *)
{
    for (;;) {
        pthread_mutex_lock(&g_jaqMtx);
        int k = -1;
        for (;;) {
            int meilleur = 1 << 30;
            for (int i = 0; i < NB_JAQ; i++)
                if (g_jaqs[i].etat == 1 && distanceVue(g_jaqs[i].jeu) < meilleur) { meilleur = distanceVue(g_jaqs[i].jeu); k = i; }
            if (k >= 0) break;
            pthread_cond_wait(&g_jaqCond, &g_jaqMtx);
        }
        pthread_mutex_unlock(&g_jaqMtx);
        Jaq &j = g_jaqs[k];
        Image tmp;
        static int nbFaites = 0;
        LOG("D4 jaquette %d : %s", j.jeu, j.chemin[0] ? j.chemin : "(remplacement)");
        bool ok = j.chemin[0] && chargerImage(tmp, j.chemin, JW, JH);
        if (!ok) { LOG("D4 jaquette %d : remplacement pour %s", j.jeu, j.nom); fabriquerRemplacement(tmp, j.console, j.nom); }
        nbFaites++;
        LOG("D4 jaquette %d prete (%dx%d)", j.jeu, tmp.w, tmp.h);
        logMemoire("jaquette");
        j.remplacement = !ok;
        j.im = tmp;
        __sync_synchronize();
        j.etat = 2;
    }
    return NULL;
}

static void jaquettesInit()
{
    static bool fait = false; if (fait) return; fait = true;
    chargerPolice(g_pJaq, "/app0/assets/fonts/Gontserrat-Regular.ttf", 34);
    // pile large : le décodage PNG (stb_image) et la jaquette de remplacement utilisent la pile du fil
    pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 1024 * 1024);
    pthread_t t; int r = pthread_create(&t, &at, filJaquettes, NULL);
    pthread_attr_destroy(&at);
    LOG("D4 fil des jaquettes demarre (%d)", r);
}

static const Image *jaquette(int i)
{
    for (Jaq &j : g_jaqs) if (j.etat == 2 && j.console == g_console && j.jeu == i) return j.im.px ? &j.im : NULL;
    return NULL;
}

// Demande les jaquettes des positions [sel - avant, sel + apres] de la vue ; libère les plus éloignées si besoin.
static void demanderJaquettes(int sel, int avant, int apres)
{
    g_jaqSel = sel;
    // une jaquette de remplacement faite avant la reconnaissance du jeu est refaite ensuite
    for (Jaq &j : g_jaqs)
        if (j.etat == 2 && j.remplacement && j.console == g_console && j.infoEtat == 0 && g_recoConsole == g_console && g_info[j.jeu].etat != 0)
            { LOG("D4 jaquette %d refaite (jeu reconnu)", j.jeu); free(j.im.px); j.im.px = NULL; j.etat = 0; }
    bool reveil = false;
    for (int d = 0; d <= (avant > apres ? avant : apres); d++)
        for (int s = 0; s < 2; s++) {
            int p = s ? sel - d : sel + d;
            if ((s && (d == 0 || d > avant)) || (!s && d > apres) || p < 0 || p >= g_nbVue) continue;
            int i = g_vue[p];
            bool deja = false;
            for (Jaq &j : g_jaqs) if (j.etat && j.console == g_console && j.jeu == i) { deja = true; break; }
            if (deja) continue;
            int libre = -1, loin = -1;
            for (int k = 0; k < NB_JAQ; k++) {
                if (g_jaqs[k].etat == 0) { libre = k; break; }
                if (g_jaqs[k].etat == 2) {
                    int dist = g_jaqs[k].console != g_console ? 1 << 20 : distanceVue(g_jaqs[k].jeu);
                    if (dist > d && (loin < 0 || dist > (g_jaqs[loin].console != g_console ? 1 << 20 : distanceVue(g_jaqs[loin].jeu)))) loin = k;
                }
            }
            if (libre < 0 && loin >= 0) { free(g_jaqs[loin].im.px); g_jaqs[loin].im.px = NULL; g_jaqs[loin].etat = 0; libre = loin; }
            if (libre < 0) continue;
            Jaq &j = g_jaqs[libre];
            j.console = g_console; j.jeu = i;
            j.infoEtat = !estLibretro(g_console) ? 2 : g_recoConsole == g_console ? g_info[i].etat : 0;
            nomDuJeu(i, j.nom, sizeof j.nom);
            snprintf(j.chemin, sizeof j.chemin, "%s", infoReconnue(i) ? g_info[i].jaquette : "");
            pthread_mutex_lock(&g_jaqMtx); j.etat = 1; pthread_mutex_unlock(&g_jaqMtx);
            reveil = true;
        }
    if (reveil) { pthread_mutex_lock(&g_jaqMtx); pthread_cond_signal(&g_jaqCond); pthread_mutex_unlock(&g_jaqMtx); }
}

// Jaquette posée dans un cadre (garde ses proportions, calée en bas) ; en attente : un cadre sombre
static void dessinerJaquetteCadre(int i, int x, int y, int w, int h, int op, bool ombre = true)
{
    const Image *im = jaquette(i);
    if (!im) { rect(x, y, w, h, assombrir(couleurConsole(g_console), 25), op * 200 / 256); return; }
    float e = fminf((float)w / im->w, (float)h / im->h);
    int iw = (int)(im->w * e), ih = (int)(im->h * e);
    int ix = x + (w - iw) / 2, iy = y + h - ih;
    if (ombre) rect(ix + 12, iy + 14, iw, ih, 0x000000, op * 100 / 256);
    image(*im, ix, iy, iw, ih, op);
}

// ---------- Boîte 3D ----------
static Image g_tranche[NB_CONSOLES], g_dos[NB_CONSOLES];
static void preparerBoite()
{
    static bool fait = false; if (fait) return; fait = true;
    LOG("D4 preparation de la boite 3D");
    for (int c = 0; c < NB_CONSOLES; c++) {
        uint32_t col = couleurConsole(c);
        Image &t = g_tranche[c]; t.w = 16; t.h = 128; t.px = (uint32_t *)malloc(16 * 128 * 4);
        for (int y = 0; y < 128; y++) for (int x = 0; x < 16; x++) {
            uint32_t v = (x == 0 || x == 15) ? assombrir(col, 45) : (y > 10 && y < 18) || (y > 110 && y < 118) ? 0xF0F0F0 : col;
            t.px[y * 16 + x] = 0xFF000000u | v;
        }
        Image &d = g_dos[c]; d.w = 90; d.h = 125; d.px = (uint32_t *)malloc(90 * 125 * 4);
        for (int y = 0; y < 125; y++) for (int x = 0; x < 90; x++)
            d.px[y * 90 + x] = 0xFF000000u | melanger(assombrir(col, 18), assombrir(col, 40), y * 256 / 125);
        Image cart; spritePixel(cart, SPRITE_CARTOUCHE, sizeof SPRITE_CARTOUCHE / sizeof *SPRITE_CARTOUCHE, col);
        blitImage(d, cart, (90 - cart.w * 2) / 2, 30, 2);
        free(cart.px);
    }
}

// angle en radians ; la boîte tourne autour de son axe vertical
static void dessinerBoite(const Image &devant, int console, int cx, int cy, int hb, float angle, int op)
{
    preparerBoite();
    static bool vu = false; if (!vu) { vu = true; LOG("D4 premiere boite 3D (%dx%d)", devant.w, devant.h); }
    const float f = 1700;
    float wb = hb * (float)devant.w / devant.h, a = wb / 2, b = wb * 0.09f;
    struct P { float x, z; } coins[4] = { { -a, -b }, { a, -b }, { a, b }, { -a, b } };   // avant-gauche, avant-droit, arrière-droit, arrière-gauche
    float co = cosf(angle), si = sinf(angle);
    float sx[4], sh[4];
    for (int k = 0; k < 4; k++) {
        float x = coins[k].x * co - coins[k].z * si, z = coins[k].x * si + coins[k].z * co;
        float s = f / (f + z);
        sx[k] = cx + x * s; sh[k] = hb * s;
    }
    struct F { int a, b; float nx, nz; const Image *im; } faces[4] = {
        { 0, 1, 0, -1, &devant }, { 1, 2, 1, 0, &g_tranche[console] }, { 2, 3, 0, 1, &g_dos[console] }, { 3, 0, -1, 0, &g_tranche[console] } };
    // ombre au sol
    for (int k = 0; k < 6; k++) rect(cx - (int)(wb * (0.55f - k * 0.06f)), cy + hb / 2 + 6 + k * 3, (int)(wb * (1.1f - k * 0.12f)), 4, 0x000000, op * 40 / 256);
    for (F &fc : faces) {
        float nz = fc.nx * si + fc.nz * co;
        if (nz >= -0.01f) continue;                                 // face tournée vers l'arrière : cachée
        int lum = (int)(255 * (0.45f + 0.55f * -nz));
        float x0 = sx[fc.a], x1 = sx[fc.b];
        if (x0 <= x1) face(*fc.im, (int)x0, (int)(x1 - x0) + 1, cy, (int)sh[fc.a], (int)sh[fc.b], false, lum, op);
        else face(*fc.im, (int)x1, (int)(x0 - x1) + 1, cy, (int)sh[fc.b], (int)sh[fc.a], true, lum, op);
    }
}

#include "fiche_d5.h"

// ---------- D6 : collections (L1 / R1) et recherche (pavé tactile) ----------
enum { COL_TOUS, COL_FAVORIS, COL_RECENTS, NB_COLS };
static const char *NOMS_COLS[] = { "Tous les jeux", "Favoris", "Récemment joués" };
static const char *COURTS_COLS[] = { "Tous", "Favoris", "Récents" };
static int g_collection = COL_TOUS;
static int g_nbCol[NB_COLS];
static char g_recherche[40] = "";

static char minuscule(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static bool contient(const char *texte, const char *motif)
{
    if (!motif[0]) return true;
    for (; *texte; texte++) {
        int k = 0;
        while (motif[k] && texte[k] && minuscule(texte[k]) == minuscule(motif[k])) k++;
        if (!motif[k]) return true;
    }
    return false;
}

// Refait la vue : la collection choisie, filtrée par la recherche.
static void construireVue()
{
    static bool garde[2048];
    int nt = 0, nf = 0;
    bool enfant = profilEnfant();
    int collection = enfant ? COL_TOUS : g_collection;
    for (int i = 0; i < g_nbJeux; i++) {
        g_posVue[i] = -1;
        if (g_recherche[0]) {
            char nom[200]; nomDuJeu(i, nom, sizeof nom);
            garde[i] = contient(nom, g_recherche) || contient(g_jeux[i], g_recherche);
        } else garde[i] = true;
        if (enfant && !estAutorise(g_jeux[i])) garde[i] = false;          // D8 : seulement les jeux autorisés
        g_fav[i] = estFavori(g_jeux[i]);
        if (garde[i]) { nt++; if (g_fav[i]) nf++; }
    }
    // récents : parties du profil sur cette console, la plus récente d'abord
    chargerTemps();
    static int rec[512]; static long quand[512]; int nr = 0;
    for (int k = 0; k < g_nbParties && nr < 512; k++) {
        const Partie &p = g_parties[k];
        if (p.profil != profilActuel() || p.console != g_console || !p.parties) continue;
        for (int i = 0; i < g_nbJeux; i++)
            if (garde[i] && strcmp(g_jeux[i], p.fichier) == 0) { rec[nr] = i; quand[nr] = p.derniere; nr++; break; }
    }
    for (int a = 1; a < nr; a++)
        for (int b = a; b > 0 && quand[b] > quand[b - 1]; b--) {
            int ti = rec[b]; rec[b] = rec[b - 1]; rec[b - 1] = ti;
            long tq = quand[b]; quand[b] = quand[b - 1]; quand[b - 1] = tq;
        }
    g_nbCol[COL_TOUS] = nt; g_nbCol[COL_FAVORIS] = nf; g_nbCol[COL_RECENTS] = nr;
    g_nbVue = 0;
    if (collection == COL_RECENTS) for (int a = 0; a < nr; a++) g_vue[g_nbVue++] = rec[a];
    else for (int i = 0; i < g_nbJeux; i++) if (garde[i] && (collection == COL_TOUS || g_fav[i])) g_vue[g_nbVue++] = i;
    for (int p = 0; p < g_nbVue; p++) g_posVue[g_vue[p]] = p;
}

// Les onglets « Tous (n)   ★ Favoris (n)   Récents (n) »
static void dessinerOnglets(int y)
{
    char t[NB_COLS][64]; int w[NB_COLS], total = 0;
    for (int c = 0; c < NB_COLS; c++) {
        snprintf(t[c], sizeof t[c], "%s (%d)", COURTS_COLS[c], g_nbCol[c]);
        w[c] = largeurTexte(g_pPetit, t[c]) + (c == COL_FAVORIS ? 32 : 0);
        total += w[c];
    }
    total += 70 * (NB_COLS - 1);
    int x = (W - total) / 2;
    for (int c = 0; c < NB_COLS; c++) {
        bool on = c == g_collection;
        int tx = x;
        if (c == COL_FAVORIS) { image(g_etoile, x, y - 22, 22, 22, on ? 256 : 140); tx += 32; }
        texte(g_pPetit, t[c], tx, y, on ? 0xFFFFFF : 0x8890B0);
        if (on) rect(x, y + 12, w[c], 5, couleurConsole(g_console));
        x += w[c] + 70;
    }
}

// Clavier à la manette
struct Touche { const char *texte; char valeur; int rang, col, larg; };   // valeur : la lettre ; 2 effacer ; 3 OK
static Touche g_touches[48];
static int g_nbTouches = 0;
static void preparerClavier()
{
    if (g_nbTouches) return;
    static const char *R[] = { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ0123", "456789.-'!" };
    static char lettres[40][2];
    int n = 0;
    for (int r = 0; r < 4; r++)
        for (int c = 0; R[r][c]; c++, n++) {
            lettres[n][0] = R[r][c]; lettres[n][1] = 0;
            g_touches[g_nbTouches++] = { lettres[n], R[r][c], r, c, 1 };
        }
    g_touches[g_nbTouches++] = { "Espace", ' ', 4, 0, 4 };
    g_touches[g_nbTouches++] = { "Effacer", 2, 4, 4, 3 };
    g_touches[g_nbTouches++] = { "OK", 3, 4, 7, 3 };
}
static int toucheVoisine(int k, int dr, int dc)
{
    const Touche &t = g_touches[k];
    if (dc) {
        int j = k + dc;
        return j >= 0 && j < g_nbTouches && g_touches[j].rang == t.rang ? j : k;
    }
    int rang = t.rang + dr, best = k; float cx = t.col + t.larg / 2.0f, bd = 1e9f;
    for (int j = 0; j < g_nbTouches; j++)
        if (g_touches[j].rang == rang) {
            float d = fabsf(g_touches[j].col + g_touches[j].larg / 2.0f - cx);
            if (d < bd) { bd = d; best = j; }
        }
    return best;
}

static void rechercheClavier(int &frame)
{
    preparerClavier();
    static int k = 0;
    jouer(g_sonPage);
    LOG("D6 recherche ouverte (\"%s\")", g_recherche);
    uint32_t prev = 0xFFFFFFFF; int tenu = 0;
    const uint32_t DIR = ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT;
    uint32_t col = couleurConsole(g_console);
    for (int f = 0;; f++) {
        OrbisPadData pd; scePadReadState(g_pad, &pd);
        uint32_t now = pd.buttons, appui = now & ~prev; prev = now;
        tenu = (now & DIR) ? tenu + 1 : 0;
        uint32_t dir = appui | ((tenu > 18 && tenu % 4 == 0) ? now : 0);
        int ancien = k;
        if (dir & ORBIS_PAD_BUTTON_LEFT) k = toucheVoisine(k, 0, -1);
        else if (dir & ORBIS_PAD_BUTTON_RIGHT) k = toucheVoisine(k, 0, 1);
        else if (dir & ORBIS_PAD_BUTTON_UP) k = toucheVoisine(k, -1, 0);
        else if (dir & ORBIS_PAD_BUTTON_DOWN) k = toucheVoisine(k, 1, 0);
        if (k != ancien) jouer(g_sonDeplacer);
        size_t n = strlen(g_recherche);
        bool change = false, fini = false;
        if (appui & ORBIS_PAD_BUTTON_CROSS) {
            char v = g_touches[k].valeur;
            if (v == 3) fini = true;
            else if (v == 2) { if (n) { g_recherche[n - 1] = 0; change = true; } }
            else if (n + 1 < sizeof g_recherche && !(v == ' ' && (n == 0 || g_recherche[n - 1] == ' '))) {
                g_recherche[n] = v; g_recherche[n + 1] = 0; change = true;
            }
        }
        if ((appui & ORBIS_PAD_BUTTON_SQUARE) && n) { g_recherche[n - 1] = 0; change = true; }
        if ((appui & ORBIS_PAD_BUTTON_TRIANGLE) && n) { g_recherche[0] = 0; change = true; }
        if (appui & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS | ORBIS_PAD_BUTTON_TOUCH_PAD)) fini = true;
        if (change) construireVue();
        if (fini) {
            n = strlen(g_recherche);
            while (n && g_recherche[n - 1] == ' ') g_recherche[--n] = 0;
            construireVue();
            jouer(g_sonValider);
            LOG("D6 recherche : \"%s\" (%d jeux)", g_recherche, g_nbVue);
            return;
        }

        // ---- dessin ----
        fondChateau(205);
        texteCentre(g_pTitre, "Recherche", 130, 0xFFFFFF);
        rect(460, 180, 1000, 100, 0x000000, 150);
        rect(460, 276, 1000, 4, col);
        if (g_recherche[0]) {
            char t[64]; snprintf(t, sizeof t, "%s%s", g_recherche, (f / 30) % 2 ? "_" : "");
            texte(g_pTitre, t, 490, 255, 0xFFFFFF);
        } else texte(g_pMoyen, (f / 30) % 2 ? "Tape le nom d'un jeu_" : "Tape le nom d'un jeu", 490, 248, 0x8890B0);
        char t[160];
        snprintf(t, sizeof t, g_nbVue > 1 ? "%d jeux trouvés dans « %s »" : "%d jeu trouvé dans « %s »", g_nbVue, NOMS_COLS[g_collection]);
        texteCentre(g_pPetit, t, 335, g_nbVue ? 0xFFD080 : 0xFF9080);
        for (int p = 0; p < g_nbVue && p < 3; p++) {
            char nom[200]; nomDuJeu(g_vue[p], nom, sizeof nom);
            texteCentre(g_pPetit, nom, 385 + p * 40, 0xC8CCE0);
        }
        for (int j = 0; j < g_nbTouches; j++) {
            const Touche &tc = g_touches[j];
            int x = 310 + tc.col * 130, y = 510 + tc.rang * 96, w = tc.larg * 130 - 10;
            bool on = j == k;
            rect(x, y, w, 86, on ? col : 0x202438, on ? 245 : 200);
            if (on) rect(x, y, w, 5, 0xFFFFFF);
            int tw = largeurTexte(g_pMoyen, tc.texte);
            texte(g_pMoyen, tc.texte, x + (w - tw) / 2, y + 58, on ? 0xFFFFFF : 0xD0D4E8);
        }
        texteCentre(g_pPetit, "X : taper   —   Carré : effacer   —   Triangle : tout effacer   —   Rond : terminer", H - 45, 0xB8C0E0);
        presenter(++frame);
    }
}

// ---------- L'écran ----------
enum { MODE_CARROUSEL, MODE_LISTE, MODE_BOITE, NB_MODES };
static const char *NOMS_MODES[] = { "Carrousel", "Liste", "Boîte 3D" };
static int g_mode = -1;
static int g_selConsole[8];

static void chargerMode()
{
    if (g_mode >= 0) return;
    g_mode = MODE_CARROUSEL;
    if (FILE *f = fopen(DOSSIER_DATA "/affichage.txt", "r")) { int m; if (fscanf(f, "%d", &m) == 1 && m >= 0 && m < NB_MODES) g_mode = m; fclose(f); }
}
static void changerMode()
{
    g_mode = (g_mode + 1) % NB_MODES;
    if (FILE *f = fopen(DOSSIER_DATA "/affichage.txt", "w")) { fprintf(f, "%d\n", g_mode); fclose(f); }
    LOG("D4 affichage : %s", NOMS_MODES[g_mode]);
}

// Nom du jeu sous la jaquette, avec l'étoile si c'est un favori
static void nomSousJaquette(int jeu, int y, Police &pol = g_pMoyen)
{
    char nom[200]; nomDuJeu(jeu, nom, sizeof nom);
    // titre trop long : police moyenne, puis petite, puis coupé avec « … » (jamais d'appel sans fin)
    if (largeurTexte(pol, nom) > W - 120 && &pol != &g_pMoyen) { nomSousJaquette(jeu, y, g_pMoyen); return; }
    if (largeurTexte(pol, nom) > W - 120 && &pol == &g_pMoyen) {
        if (largeurTexte(g_pPetit, nom) <= W - 120) { texteCentre(g_pPetit, nom, y, 0xFFFFFF); return; }
        size_t c = strlen(nom);
        while (c > 0 && largeurTexte(g_pPetit, nom) > W - 160) {
            do c--; while (c > 0 && (nom[c] & 0xC0) == 0x80);           // ne pas couper une lettre accentuée
            nom[c] = 0;
        }
        strcat(nom, "…");
        texteCentre(g_pPetit, nom, y, 0xFFFFFF);
        return;
    }
    texteCentre(pol, nom, y, 0xFFFFFF);
    if (g_fav[jeu]) image(g_etoile, W / 2 - largeurTexte(pol, nom) / 2 - 48, y - 32, 33, 33);
}

// ---------- D7 : panneau « Ambiance » (OPTIONS) ----------
// Haut / Bas : ligne ; Gauche / Droite : changer (on entend et on voit tout de suite) ; Rond ou OPTIONS : fermer.
// Renvoie true si on a choisi « Pages de test ».
static bool panneauAmbiance(int &frame)
{
    int profil = g_nbProfils ? g_profil : 0;
    Ambiance &a = g_ambiances[profil];
    a = g_amb;
    enum { L_MUSIQUE, L_VOLUME, L_SONS, L_THEME, L_CODE, L_TESTS, NB_LIGNES };
    static int ligne = 0;
    bool enfant = profilEnfant();                       // D8 : un enfant ne voit ni le code parental ni les pages de test
    int nbLignes = enfant ? L_CODE : (AVEC_TESTS ? NB_LIGNES : L_TESTS);   // sans pages de test : pas de dernière ligne
    if (ligne >= nbLignes) ligne = 0;
    char msg[96] = ""; int msgT = 0;
    jouer(g_sonPage);
    uint32_t prev = 0xFFFFFFFF; int tenu = 0;
    for (int f = 0;; f++) {
        OrbisPadData pd; scePadReadState(g_pad, &pd);
        uint32_t now = pd.buttons, appui = now & ~prev; prev = now;
        const uint32_t GD = ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT;
        tenu = (now & GD) ? tenu + 1 : 0;
        uint32_t gd = appui | ((tenu > 20 && tenu % 5 == 0) ? now : 0);
        if ((appui & ORBIS_PAD_BUTTON_UP) && ligne > 0) { ligne--; jouer(g_sonDeplacer); }
        if ((appui & ORBIS_PAD_BUTTON_DOWN) && ligne < nbLignes - 1) { ligne++; jouer(g_sonDeplacer); }
        int sens = (gd & ORBIS_PAD_BUTTON_RIGHT) ? 1 : (gd & ORBIS_PAD_BUTTON_LEFT) ? -1 : 0;
        if (sens) {
            Ambiance avant = a;
            if (ligne == L_MUSIQUE) a.musique = (a.musique + sens + NB_MUSIQUES) % NB_MUSIQUES;
            if (ligne == L_VOLUME) a.volume = a.volume + sens < 0 ? 0 : a.volume + sens > 10 ? 10 : a.volume + sens;
            if (ligne == L_SONS) a.sons = (a.sons + sens + NB_JEUX_SONS) % NB_JEUX_SONS;
            if (ligne == L_THEME) a.theme = (a.theme + sens + NB_THEMES) % NB_THEMES;
            if (memcmp(&avant, &a, sizeof a)) { appliquerAmbiance(profil); jouer(g_sonDeplacer); }
        }
        if (ligne == L_CODE && (appui & ORBIS_PAD_BUTTON_CROSS)) {         // D8 : définir le code parental
            uint32_t c1[4], c2[4];
            if (saisirCode(frame, "Nouveau code parental", "Appuie sur 4 boutons, dans l'ordre", "", c1) &&
                saisirCode(frame, "Confirme le code", "Les mêmes 4 boutons", "", c2)) {
                if (!memcmp(c1, c2, sizeof c1)) { enregistrerCode(c1); jouer(g_sonValider); snprintf(msg, sizeof msg, "Code parental enregistré"); }
                else { jouer(g_sonRetour); snprintf(msg, sizeof msg, "Les deux codes sont différents : rien n'a changé"); }
                msgT = 240;
            }
            prev = 0xFFFFFFFF; continue;
        }
        if (ligne == L_CODE && (appui & ORBIS_PAD_BUTTON_TRIANGLE) && codeDefini()) {
            enregistrerCode(NULL); jouer(g_sonRetour); snprintf(msg, sizeof msg, "Code parental supprimé"); msgT = 240;
        }
        bool fermer = appui & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS);
        bool tests = (appui & ORBIS_PAD_BUTTON_CROSS) && ligne == L_TESTS;
        if (fermer || tests) {
            enregistrerAmbiances(g_nbProfils);
            jouer(g_sonRetour);
            LOG("D7 ambiance enregistree%s", tests ? " ; pages de test" : "");
            return tests;
        }

        // ---- dessin ----
        fondChateau(200);
        texteCentre(g_pTitre, "Ambiance", 150, 0xFFFFFF);
        if (g_nbProfils) {
            char t[96]; snprintf(t, sizeof t, "Réglages de %s", g_profils[g_profil].nom);
            texteCentre(g_pPetit, t, 205, 0xB8C0E0);
        }
        uint32_t acc = THEMES[g_theme].accent;
        static const char *LIBELLES[] = { "Musique", "Volume de la musique", "Sons de l'interface", "Thème de couleurs", "Code parental", "Pages de test" };
        for (int l = 0; l < nbLignes; l++) {
            int y = 270 + l * 105 + (l >= L_CODE ? 30 : 0);
            bool on = l == ligne;
            rect(360, y, 1200, 88, on ? acc : 0x101428, on ? 220 : 170);
            if (on) rect(360, y, 8, 88, 0xFFFFFF);
            texte(g_pMoyen, LIBELLES[l], 400, y + 58, 0xFFFFFF);
            char v[64] = "";
            if (l == L_MUSIQUE) snprintf(v, sizeof v, "%s", NOMS_MUSIQUES[a.musique]);
            if (l == L_SONS) snprintf(v, sizeof v, "%s", NOMS_SONS[a.sons]);
            if (l == L_THEME) snprintf(v, sizeof v, "%s", THEMES[a.theme].nom);
            if (l == L_VOLUME)
                for (int k = 0; k < 10; k++) rect(1140 + k * 38, y + 24, 28, 40, k < a.volume ? 0xFFFFFF : 0x40465E, on ? 256 : 200);
            if (l == L_TESTS) snprintf(v, sizeof v, "X");
            if (l == L_CODE) snprintf(v, sizeof v, "%s", codeDefini() ? "Défini" : "Aucun");
            if (v[0]) {
                char t[80]; snprintf(t, sizeof t, l >= L_CODE ? "%s" : "‹  %s  ›", v);
                int tw = largeurTexte(g_pMoyen, t);
                texte(g_pMoyen, t, 1520 - tw, y + 58, on ? 0xFFFFFF : 0xC8CCE0);
            }
        }
        if (msgT > 0) { msgT--; texteCentre(g_pMoyen, msg, 990, 0xFFD080, msgT > 30 ? 256 : msgT * 8); }
        texteCentre(g_pPetit, ligne == L_CODE
                    ? (codeDefini() ? "X : changer le code   —   Triangle : supprimer le code   —   Rond : fermer"
                                    : "X : choisir un code (demandé pour quitter un profil enfant)   —   Rond : fermer")
                    : "Haut / Bas : choisir   —   Gauche / Droite : changer   —   Rond : fermer", H - 45, 0xB8C0E0);
        presenter(++frame);
    }
}

// Renvoie 0 : Rond (retour au choix de la console) ; 1 : OPTIONS (pages de test).
// message : texte à afficher quelques secondes (retour de jeu…) ; jeuQuitte : fichier à sélectionner.
static int navigateurJeux(int &frame, const char *message, const char *jeuQuitte)
{
    policesInterface(); chargerChateau(); titresPixel(); jaquettesInit(); preparerEtoile();
    // D8 : profil enfant = grand carrousel, seulement les jeux autorisés, commandes simples
    bool enfant = profilEnfant();
    if (enfant) { g_mode = MODE_CARROUSEL; g_recherche[0] = 0; } else { g_mode = -1; chargerMode(); }
    static int consoleRecherche = -1;                      // la recherche ne suit pas d'une console à l'autre
    if (consoleRecherche != g_console) { g_recherche[0] = 0; consoleRecherche = g_console; }
    int &choisi = g_selConsole[g_console];                 // numéro du jeu choisi dans g_jeux
    if (jeuQuitte && jeuQuitte[0]) for (int i = 0; i < g_nbJeux; i++) if (strcmp(g_jeux[i], jeuQuitte) == 0) choisi = i;
    if (choisi >= g_nbJeux) choisi = 0;
    int sel = 0;                                           // position dans la vue
    auto refaireVue = [&]() {
        construireVue();
        if (choisi < g_nbJeux && g_posVue[choisi] >= 0) sel = g_posVue[choisi];
        else if (sel >= g_nbVue) sel = g_nbVue > 0 ? g_nbVue - 1 : 0;
    };
    refaireVue();
    LOG("D4 ecran des jeux : %s, %d jeux, affichage %s, collection %s (%d)", CONSOLES[g_console].nom, g_nbJeux, NOMS_MODES[g_mode], NOMS_COLS[g_collection], g_nbVue);
    float pos = sel, spin = 0, angle = 0, manuel = 0;
    TitrePixel tConsole; int consoleTitre = -1;
    uint32_t prev = 0xFFFFFFFF;
    int tenu = 0, msgT = message && message[0] ? 300 : 0, erreurT = 0;
    char msg[256]; snprintf(msg, sizeof msg, "%s", message ? message : "");
    for (int f = 0;; f++) {
        if (consoleTitre != g_console) {
            for (int i = 0; i < tConsole.n; i++) { free(tConsole.lettres[i].px); tConsole.lettres[i].px = NULL; }
            fabriquerTitrePixel(tConsole, nomPixelConsole(g_console), PAL_OR);
            consoleTitre = g_console;
        }
        lancerReconnaissance(g_console, g_nbJeux);   // une fois par console, en fond
        OrbisPadData pd; scePadReadState(g_pad, &pd);
        uint32_t now = pd.buttons, appui = now & ~prev; prev = now;
        const uint32_t AVANT = ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_LEFT, APRES = ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_RIGHT;
        tenu = (now & (AVANT | APRES)) ? tenu + 1 : 0;
        bool repete = tenu > 18 && tenu % 3 == 0;
        int ancien = sel;
        if (((appui & AVANT) || (repete && (now & AVANT))) && sel > 0) sel--;
        if (((appui & APRES) || (repete && (now & APRES))) && sel < g_nbVue - 1) sel++;
        if (appui & ORBIS_PAD_BUTTON_L2) sel = sel > 10 ? sel - 10 : 0;
        if (appui & ORBIS_PAD_BUTTON_R2) sel = sel + 10 < g_nbVue ? sel + 10 : (g_nbVue > 0 ? g_nbVue - 1 : 0);
        if (sel != ancien) { jouer(g_sonDeplacer); spin += sel > ancien ? 6.2832f : -6.2832f; if (fabsf(spin) > 6.3f) spin = spin > 0 ? 6.2832f : -6.2832f; }
        if (g_nbVue) choisi = g_vue[sel];
        if ((appui & ORBIS_PAD_BUTTON_TRIANGLE) && !enfant) { jouer(g_sonPage); changerMode(); }
        if (appui & ORBIS_PAD_BUTTON_CIRCLE) { jouer(g_sonRetour); return 0; }
        if (appui & ORBIS_PAD_BUTTON_OPTIONS) {                            // D7 : panneau Ambiance
            if (panneauAmbiance(frame)) return 1;
            prev = 0xFFFFFFFF;
        }
        if ((appui & (ORBIS_PAD_BUTTON_L1 | ORBIS_PAD_BUTTON_R1)) && !enfant) {   // D6 : Tous / Favoris / Récents
            g_collection = (g_collection + ((appui & ORBIS_PAD_BUTTON_L1) ? NB_COLS - 1 : 1)) % NB_COLS;
            jouer(g_sonPage);
            refaireVue(); pos = sel;
            LOG("D6 collection : %s (%d jeux)", NOMS_COLS[g_collection], g_nbVue);
        }
        if ((appui & ORBIS_PAD_BUTTON_TOUCH_PAD) && !enfant) {             // D6 : recherche
            rechercheClavier(frame); prev = 0xFFFFFFFF;
            refaireVue(); pos = sel;
        }
        bool jouerMaintenant = (appui & ORBIS_PAD_BUTTON_CROSS) && g_nbVue > 0;
        if ((appui & ORBIS_PAD_BUTTON_SQUARE) && g_nbVue > 0 && !enfant) { // D5 : fiche du jeu
            jouerMaintenant = ficheJeu(frame, choisi); prev = 0xFFFFFFFF;
            refaireVue(); pos = sel;                                        // un favori a pu changer
        }
        if (jouerMaintenant && g_nbVue > 0) {
            if (g_console == 0 && !dolphinPresent()) { snprintf(msg, sizeof msg, "Dolphin absent de ce paquet"); msgT = 240; }
            else {
                jouer(g_sonValider);
                g_musiqueCible = 0;                                        // D7 : la musique s'efface
                for (int k = 0; k < 12; k++) { rect(0, 0, W, H, 0x000000, k * 22); presenter(++frame); }
                lancerJeu(g_jeux[choisi]);
                snprintf(msg, sizeof msg, "La PS4 a refusé de lancer l'émulateur (voir le journal)"); msgT = 300; erreurT = 1;
            }
        }
        // rotation manuelle de la boîte : stick droit
        int rx = pd.rightStick.x - 128;
        if (rx > 24 || rx < -24) manuel += rx / 128.0f * 0.07f;
        else manuel *= 0.97f;
        spin *= 0.86f;
        angle = 0.32f * sinf(f * 0.02f) + manuel + spin;
        pos += (sel - pos) * 0.2f;
        demanderJaquettes(sel, g_mode == MODE_LISTE ? 6 : 4, g_mode == MODE_LISTE ? 8 : 5);

        // ---- dessin ----
        fondChateau(g_mode == MODE_LISTE ? 200 : 175);
        titre(tConsole, 36, 4);
        texte(g_pPetit, enfant ? "Mode enfant" : NOMS_MODES[g_mode], 60, 70, enfant ? 0xFFC070 : 0xB8C0E0);
        if (g_recherche[0]) {
            char t[96]; snprintf(t, sizeof t, "Recherche : « %s »", g_recherche);
            texte(g_pPetit, t, 60, 115, 0xFFD080);
        }
        if (g_nbProfils) {
            const Profil &p = g_profils[g_profil];
            int lw = largeurTexte(g_pPetit, p.nom);
            cercle(W - 90 - lw, 60, 12, p.couleur);
            texte(g_pPetit, p.nom, W - 60 - lw, 70, 0xFFFFFF);
        }
        if (g_nbJeux && !enfant) dessinerOnglets(172);
        if (g_nbJeux == 0) {
            char t[200]; snprintf(t, sizeof t, "Aucun jeu dans %s", CONSOLES[g_console].dossier);
            texteCentre(g_pMoyen, t, 540, 0xFFD080);
        } else if (g_nbVue == 0) {
            char t[200];
            if (enfant) snprintf(t, sizeof t, "Pas encore de jeu ici : demande à un adulte de t'en ajouter !");
            else if (g_recherche[0]) snprintf(t, sizeof t, "Aucun jeu ne contient « %s » ici", g_recherche);
            else if (g_collection == COL_FAVORIS) snprintf(t, sizeof t, "Pas encore de favori : Carré (fiche du jeu), puis Triangle");
            else snprintf(t, sizeof t, "Aucune partie récente pour ce profil sur cette console");
            texteCentre(g_pMoyen, t, 540, 0xFFD080);
        } else if (g_mode == MODE_CARROUSEL) {
            for (int d = 4; d >= 0; d--)
                for (int p = sel - 5; p <= sel + 5; p++) {
                    if (p < 0 || p >= g_nbVue) continue;
                    float dx = p - pos;
                    if ((int)(fabsf(dx) + 0.5f) != d) continue;
                    float proche = 1.0f - fminf(fabsf(dx), 1.0f), k = 0.62f + 0.38f * proche;
                    float gros = enfant ? 1.25f : 1.0f;                     // D8 : jaquettes plus grandes
                    int w = (int)(380 * k * gros), h = (int)(530 * k * gros);
                    int x = W / 2 + (int)(dx * 400 * gros) - w / 2, y = 800 - h;
                    if (x > W || x + w < 0) continue;
                    dessinerJaquetteCadre(g_vue[p], x, y, w, h, (int)(256 * (0.5f + 0.5f * proche)));
                }
            if (enfant) nomSousJaquette(g_vue[sel], 915, g_pTitre); else nomSousJaquette(g_vue[sel], 900);
        } else if (g_mode == MODE_LISTE) {
            int premier = sel > 5 ? sel - 5 : 0;
            if (premier + 11 > g_nbVue) premier = g_nbVue > 11 ? g_nbVue - 11 : 0;
            uint32_t col = couleurConsole(g_console);
            for (int p = premier; p < g_nbVue && p < premier + 11; p++) {
                int i = g_vue[p];
                char n2[200]; nomDuJeu(i, n2, sizeof n2);
                if (largeurTexte(g_pMoyen, n2) > 920) { int c = 38; while (c > 0 && (n2[c] & 0xC0) == 0x80) c--; n2[c] = 0; strcat(n2, "…"); }
                int y = 200 + (p - premier) * 68;
                if (p == sel) { rect(110, y - 4, 1040, 64, col, 230); rect(110, y - 4, 8, 64, 0xFFFFFF); }
                texte(g_pMoyen, n2, 140, y + 46, p == sel ? 0xFFFFFF : 0xC8CCE0);
                if (g_fav[i]) image(g_etoile, 1100, y + 11, 33, 33);
            }
            dessinerJaquetteCadre(g_vue[sel], 1250, 180, 560, 720, 256);
        } else {
            for (int s = -1; s <= 1; s += 2) {                    // voisins à plat, en retrait
                int p = sel + s; if (p < 0 || p >= g_nbVue) continue;
                dessinerJaquetteCadre(g_vue[p], W / 2 + s * 620 - 130, 330, 260, 360, 110, false);
            }
            const Image *im = jaquette(g_vue[sel]);
            if (im) dessinerBoite(*im, g_console, W / 2, 520, 600, angle, 256);
            nomSousJaquette(g_vue[sel], 900);
        }
        if (g_nbVue && !enfant) {
            char t[64]; snprintf(t, sizeof t, "%d / %d", sel + 1, g_nbVue);
            texteCentre(g_pPetit, t, g_mode == MODE_LISTE ? 960 : 950, 0x9AA0C0);
        }
        if (msgT > 0) { msgT--; texteCentre(g_pPetit, msg, H - 100, erreurT ? 0xFF9080 : 0xFFD080, msgT > 30 ? 256 : msgT * 8); }
        else if (estLibretro(g_console) && g_recoConsole == g_console && g_infoFaits < g_nbJeux) {
            char t[128]; snprintf(t, sizeof t, "Recherche des jaquettes : %d / %d jeux", g_infoFaits, g_nbJeux);
            texteCentre(g_pPetit, t, H - 100, 0x9AA0C0);
        }
        const char *aide = g_mode == MODE_BOITE
            ? "Gauche / Droite : jeu   —   stick droit : tourner   —   X : jouer   —   Carré : fiche   —   L1 / R1 : Tous, Favoris, Récents   —   Pavé tactile : recherche   —   Triangle : affichage   —   Rond : consoles"
            : "Flèches : jeu   —   L2 / R2 : par 10   —   X : jouer   —   Carré : fiche   —   L1 / R1 : Tous, Favoris, Récents   —   Pavé tactile : recherche   —   Triangle : affichage   —   Rond : consoles";
        if (largeurTexte(g_pPetit, aide) > W - 60)
            aide = g_mode == MODE_BOITE
                ? "Gauche / Droite : jeu  —  stick : tourner  —  X : jouer  —  Carré : fiche  —  L1 / R1 : collection  —  Pavé : recherche  —  Triangle : affichage  —  Rond : consoles"
                : "Flèches : jeu  —  X : jouer  —  Carré : fiche  —  L1 / R1 : collection  —  Pavé : recherche  —  Triangle : affichage  —  Rond : consoles";
        if (enfant) texteCentre(g_pMoyen, "Gauche / Droite : choisir        X : jouer        Rond : retour", H - 40, 0xFFFFFF);
        else texteCentre(g_pPetit, aide, H - 45, 0xB8C0E0);
        presenter(++frame);
    }
}
