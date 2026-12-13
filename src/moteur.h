// D1 — Moteur de dessin de l'interface (choix B7 : dessin logiciel en mémoire normale).
// Principe : pendant une image, l'interface ENREGISTRE des ordres de dessin (dégradé, rectangle, image, texte).
// À la fin, 4 fils exécutent tous ces ordres en parallèle, chacun sur sa bande horizontale de l'écran, puis
// recopient leur bande vers la mémoire vidéo. Texte en UTF-8 (accents), lettres gardées en cache.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <math.h>
#include "gfx.h"

// ---------- Images (ARGB, alpha non prémultiplié) ----------
struct Image { int w = 0, h = 0; uint32_t *px = NULL; };

extern "C" unsigned char *stbi_load(const char *, int *, int *, int *, int);
extern "C" void stbi_image_free(void *);

// Charge un PNG/JPG ; si maxW/maxH > 0, réduit l'image (moyenne de pixels) pour tenir dedans.
static bool chargerImage(Image &img, const char *chemin, int maxW = 0, int maxH = 0)
{
    int w, h, c;
    unsigned char *p = stbi_load(chemin, &w, &h, &c, 4);
    if (!p) return false;
    int ow = w, oh = h;
    if (maxW > 0 && maxH > 0 && (w > maxW || h > maxH)) {
        float e = fminf((float)maxW / w, (float)maxH / h);
        ow = (int)(w * e); oh = (int)(h * e); if (ow < 1) ow = 1; if (oh < 1) oh = 1;
    }
    free(img.px);
    img.px = (uint32_t *)malloc((size_t)ow * oh * 4);
    if (!img.px) { img.w = img.h = 0; stbi_image_free(p); return false; }      // mémoire pleine : pas d'image plutôt qu'un plantage
    img.w = ow; img.h = oh;
    for (int y = 0; y < oh; y++) {
        int y0 = y * h / oh, y1 = (y + 1) * h / oh; if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < ow; x++) {
            int x0 = x * w / ow, x1 = (x + 1) * w / ow; if (x1 <= x0) x1 = x0 + 1;
            unsigned r = 0, g = 0, b = 0, a = 0, n = 0;
            for (int yy = y0; yy < y1; yy++) for (int xx = x0; xx < x1; xx++) {
                const unsigned char *q = p + ((size_t)yy * w + xx) * 4;
                r += q[0]; g += q[1]; b += q[2]; a += q[3]; n++;
            }
            img.px[y * ow + x] = (a / n) << 24 | (r / n) << 16 | (g / n) << 8 | (b / n);
        }
    }
    stbi_image_free(p);
    return true;
}

// ---------- Polices : cache des lettres par taille ----------
struct Lettre { bool ok; int w, h, gauche, haut, avance; uint8_t *bmp; };
struct Police { FT_Face face; int taille; int ascent; Lettre cache[0x2200]; };  // jusqu’à U+21FF : Latin, ponctuation (— « » …), symboles

static FT_Library g_ftLib = NULL;

static bool chargerPolice(Police &pol, const char *fichier, int taille)
{
    if (!g_ftLib) { sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL); if (FT_Init_FreeType(&g_ftLib)) return false; }
    memset(&pol, 0, sizeof pol);
    if (FT_New_Face(g_ftLib, fichier, 0, &pol.face)) return false;
    FT_Set_Pixel_Sizes(pol.face, 0, taille);
    pol.taille = taille;
    pol.ascent = pol.face->size->metrics.ascender >> 6;
    return true;
}

static Lettre *lettre(Police &pol, uint32_t cp)
{
    if (cp >= 0x2200) cp = '?';
    Lettre &l = pol.cache[cp];
    if (l.ok) return &l;
    // FreeType de la PS4 : un seul fil à la fois (l'interface et le fil des jaquettes D4 s'en servent tous les deux)
    static pthread_mutex_t ftMtx = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&ftMtx);
    if (!l.ok && FT_Load_Char(pol.face, cp, FT_LOAD_RENDER) == 0) {
        FT_GlyphSlot g = pol.face->glyph;
        l.w = g->bitmap.width; l.h = g->bitmap.rows; l.gauche = g->bitmap_left; l.haut = g->bitmap_top; l.avance = g->advance.x >> 6;
        l.bmp = (uint8_t *)malloc(l.w * l.h + 1);
        for (int y = 0; y < l.h; y++) memcpy(l.bmp + y * l.w, g->bitmap.buffer + y * g->bitmap.pitch, l.w);
    }
    l.ok = true;
    pthread_mutex_unlock(&ftMtx);
    return &l;
}

// Décodage UTF-8 : renvoie le point de code et avance le pointeur
static uint32_t utf8(const char *&s)
{
    unsigned char c = *s++;
    if (c < 0x80) return c;
    if ((c >> 5) == 6 && *s) return ((c & 31) << 6) | (*s++ & 63);
    if ((c >> 4) == 14 && s[0] && s[1]) { uint32_t r = ((c & 15) << 12) | ((s[0] & 63) << 6) | (s[1] & 63); s += 2; return r; }
    if ((c >> 3) == 30 && s[0] && s[1] && s[2]) { s += 3; return '?'; }
    return '?';
}

// Préparer toutes les lettres d'un texte AVANT le dessin en parallèle (FreeType n'aime pas les fils multiples).
static int largeurTexte(Police &pol, const char *s)
{
    int w = 0;
    while (*s) w += lettre(pol, utf8(s))->avance;
    return w;
}

// ---------- Ordres de dessin ----------
enum TypeOrdre { O_DEGRADE, O_RECT, O_IMAGE, O_TEXTE, O_CERCLE, O_FACE };
struct Ordre {
    TypeOrdre type;
    int x, y, w, h;
    uint32_t c1, c2;            // couleurs (0xRRGGBB)
    int opacite;                // 0..256
    const Image *img;
    Police *pol;
    char *texte;
};

static uint32_t g_ecran[1920 * 1080];         // image en cours, en mémoire normale (rapide à relire)
static Ordre g_ordres[4096];
static int g_nbOrdres = 0;
static char g_textes[256 * 1024];             // copie des textes de l'image en cours
static int g_textesPos = 0;

static void degrade(uint32_t haut, uint32_t bas) { g_ordres[g_nbOrdres++] = { O_DEGRADE, 0, 0, W, H, haut, bas, 256 }; }
static void rect(int x, int y, int w, int h, uint32_t c, int opacite = 256)
{ if (g_nbOrdres < 4096) g_ordres[g_nbOrdres++] = { O_RECT, x, y, w, h, c, 0, opacite }; }
// Disque plein (bords adoucis), centre (cx, cy), rayon r
static void cercle(int cx, int cy, int r, uint32_t c, int opacite = 256)
{ if (g_nbOrdres < 4096) g_ordres[g_nbOrdres++] = { O_CERCLE, cx, cy, r, 0, c, 0, opacite }; }
static void image(const Image &im, int x, int y, int w, int h, int opacite = 256)
{ if (im.px && g_nbOrdres < 4096) { Ordre o = { O_IMAGE, x, y, w, h, 0, 0, opacite }; o.img = &im; g_ordres[g_nbOrdres++] = o; } }
// Face en perspective (D4, boîtes 3D) : image posée entre deux bords verticaux centrés sur cy,
// bord gauche en x (hauteur hg), bord droit en x + largeur (hauteur hd). inverse : image retournée. lum : 0..255.
static void face(const Image &im, int x, int largeur, int cy, int hg, int hd, bool inverse, int lum, int opacite = 256)
{
    if (!im.px || largeur < 1 || g_nbOrdres >= 4096) return;
    Ordre o = { O_FACE, x, cy, largeur, hg, (uint32_t)((lum & 255) << 8 | (inverse ? 1 : 0)), (uint32_t)hd, opacite };
    o.img = &im; g_ordres[g_nbOrdres++] = o;
}
static void texte(Police &pol, const char *s, int x, int y, uint32_t c, int opacite = 256)
{
    if (g_nbOrdres >= 4096) return;
    size_t n = strlen(s) + 1;
    if (g_textesPos + n > sizeof g_textes) return;
    largeurTexte(pol, s);                       // remplit le cache des lettres
    Ordre o = { O_TEXTE, x, y, 0, 0, c, 0, opacite };
    o.pol = &pol; o.texte = g_textes + g_textesPos;
    memcpy(o.texte, s, n); g_textesPos += n;
    g_ordres[g_nbOrdres++] = o;
}
static void texteCentre(Police &pol, const char *s, int y, uint32_t c, int opacite = 256)
{ texte(pol, s, (W - largeurTexte(pol, s)) / 2, y, c, opacite); }

static inline uint32_t melanger(uint32_t d, uint32_t s, int a)   // a : 0..256
{
    uint32_t rb = ((s & 0xFF00FF) * a + (d & 0xFF00FF) * (256 - a)) >> 8;
    uint32_t g = ((s & 0x00FF00) * a + (d & 0x00FF00) * (256 - a)) >> 8;
    return (rb & 0xFF00FF) | (g & 0x00FF00);
}

// Exécute un ordre sur les lignes [y0, y1[
static void executer(const Ordre &o, int y0, int y1)
{
    switch (o.type) {
    case O_DEGRADE:
        for (int y = y0; y < y1; y++) {
            int a = y * 256 / H;
            uint32_t c = melanger(o.c1, o.c2, a);
            uint32_t *l = g_ecran + y * W;
            for (int x = 0; x < W; x++) l[x] = c;
        }
        break;
    case O_RECT: {
        int ya = o.y > y0 ? o.y : y0, yb = o.y + o.h < y1 ? o.y + o.h : y1;
        int xa = o.x > 0 ? o.x : 0, xb = o.x + o.w < W ? o.x + o.w : W;
        for (int y = ya; y < yb; y++) {
            uint32_t *l = g_ecran + y * W;
            if (o.opacite >= 256) for (int x = xa; x < xb; x++) l[x] = o.c1;
            else for (int x = xa; x < xb; x++) l[x] = melanger(l[x], o.c1, o.opacite);
        }
        break; }
    case O_IMAGE: {
        const Image &im = *o.img;
        int ya = o.y > y0 ? o.y : y0, yb = o.y + o.h < y1 ? o.y + o.h : y1;
        int xa = o.x > 0 ? o.x : 0, xb = o.x + o.w < W ? o.x + o.w : W;
        if (xa >= xb || ya >= yb) break;
        for (int y = ya; y < yb; y++) {
            const uint32_t *src = im.px + ((y - o.y) * im.h / o.h) * im.w;
            uint32_t *l = g_ecran + y * W;
            for (int x = xa; x < xb; x++) {
                uint32_t s = src[(x - o.x) * im.w / o.w];
                int a = ((s >> 24) * o.opacite) >> 8;
                if (a >= 255) l[x] = s & 0xFFFFFF;
                else if (a > 0) l[x] = melanger(l[x], s, a + 1);
            }
        }
        break; }
    case O_CERCLE: {
        int r = o.w, ya = o.y - r > y0 ? o.y - r : y0, yb = o.y + r + 1 < y1 ? o.y + r + 1 : y1;
        for (int y = ya; y < yb; y++) {
            float dy = y - o.y, l = sqrtf((float)r * r - dy * dy + 0.0001f);
            if ((float)r * r - dy * dy < 0) continue;
            int xa = (int)(o.x - l - 1), xb = (int)(o.x + l + 2);
            if (xa < 0) xa = 0; if (xb > W) xb = W;
            uint32_t *ligne = g_ecran + y * W;
            for (int x = xa; x < xb; x++) {
                float d = sqrtf((x - o.x) * (float)(x - o.x) + dy * dy);
                float cov = r + 0.5f - d; if (cov <= 0) continue; if (cov > 1) cov = 1;
                int a = (int)(cov * o.opacite);
                ligne[x] = a >= 256 ? o.c1 : melanger(ligne[x], o.c1, a);
            }
        }
        break; }
    case O_FACE: {
        const Image &im = *o.img;
        float hg = (float)o.h, hd = (float)o.c2;
        bool inv = o.c1 & 1; int lum = (o.c1 >> 8) & 255;
        int xa = o.x > 0 ? o.x : 0, xb = o.x + o.w < W ? o.x + o.w : W;
        for (int x = xa; x < xb; x++) {
            float t = (x + 0.5f - o.x) / o.w, hh = hg + (hd - hg) * t;
            float u = t * hd / ((1 - t) * hg + t * hd);           // correction de perspective
            if (inv) u = 1 - u;
            int sx = (int)(u * im.w); if (sx < 0) sx = 0; if (sx >= im.w) sx = im.w - 1;
            float haut = o.y - hh / 2;
            int ya = (int)haut, yb = (int)(haut + hh);
            if (ya < y0) ya = y0; if (yb > y1) yb = y1;
            for (int y = ya; y < yb; y++) {
                int sy = (int)((y - haut) / hh * im.h); if (sy < 0) sy = 0; if (sy >= im.h) sy = im.h - 1;
                uint32_t s = im.px[sy * im.w + sx];
                int a = ((s >> 24) * o.opacite) >> 8;
                if (!a) continue;
                uint32_t rb = ((s & 0xFF00FF) * lum >> 8) & 0xFF00FF, g = ((s & 0x00FF00) * lum >> 8) & 0x00FF00;
                uint32_t *p = g_ecran + y * W + x;
                *p = a >= 255 ? (rb | g) : melanger(*p, rb | g, a + 1);
            }
        }
        break; }
    case O_TEXTE: {
        Police &pol = *o.pol;
        int x = o.x;
        for (const char *s = o.texte; *s;) {
            Lettre *l = &pol.cache[0];
            uint32_t cp = utf8(s); if (cp >= 0x2200) cp = '?';
            l = &pol.cache[cp];
            if (l->bmp) {
                int gx = x + l->gauche, gy = o.y - l->haut;
                for (int j = 0; j < l->h; j++) {
                    int py = gy + j; if (py < y0 || py >= y1) continue;
                    uint32_t *ligne = g_ecran + py * W;
                    for (int i = 0; i < l->w; i++) {
                        int px = gx + i; if (px < 0 || px >= W) continue;
                        int a = (l->bmp[j * l->w + i] * o.opacite) >> 8;
                        if (a) ligne[px] = melanger(ligne[px], o.c1, a + 1);
                    }
                }
            }
            x += l->avance;
        }
        break; }
    }
}

// ---------- 4 fils de dessin ----------
static const int NB_FILS = 4;
static pthread_mutex_t g_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_condTravail = PTHREAD_COND_INITIALIZER, g_condFini = PTHREAD_COND_INITIALIZER;
static int g_generation = 0, g_finis = 0;
static uint32_t *g_cible = NULL;

static void *filDessin(void *arg)
{
    int n = (int)(intptr_t)arg, vue = 0;
    int y0 = H * n / NB_FILS, y1 = H * (n + 1) / NB_FILS;
    for (;;) {
        pthread_mutex_lock(&g_mtx);
        while (g_generation == vue) pthread_cond_wait(&g_condTravail, &g_mtx);
        vue = g_generation;
        pthread_mutex_unlock(&g_mtx);
        for (int i = 0; i < g_nbOrdres; i++) executer(g_ordres[i], y0, y1);
        // recopie de la bande vers la mémoire vidéo (bit d'opacité de l'écran PS4)
        uint32_t *src = g_ecran + y0 * W, *dst = g_cible + y0 * W;
        for (int k = 0; k < (y1 - y0) * W; k++) dst[k] = src[k] | 0x80000000u;
        pthread_mutex_lock(&g_mtx);
        if (++g_finis == NB_FILS) pthread_cond_signal(&g_condFini);
        pthread_mutex_unlock(&g_mtx);
    }
    return NULL;
}

static void moteurInit()
{
    for (int i = 0; i < NB_FILS; i++) { pthread_t t; pthread_create(&t, NULL, filDessin, (void *)(intptr_t)i); }
}

// Dessine tous les ordres de l'image (en parallèle), l'affiche, puis vide la liste. Renvoie le temps de dessin (ms).
static double presenter(int numero)
{
    uint64_t t0 = sceKernelGetProcessTime();
    pthread_mutex_lock(&g_mtx);
    g_cible = g_fb[g_cur]; g_finis = 0; g_generation++;
    pthread_cond_broadcast(&g_condTravail);
    while (g_finis < NB_FILS) pthread_cond_wait(&g_condFini, &g_mtx);
    pthread_mutex_unlock(&g_mtx);
    double ms = (sceKernelGetProcessTime() - t0) / 1000.0;
    g_nbOrdres = 0; g_textesPos = 0;
    videoFlip(numero);
    return ms;
}
