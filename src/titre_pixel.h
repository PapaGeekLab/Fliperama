// Titres en lettres pixel-art (style écran-titre 16 bits, dessinés lettre par lettre dans ce fichier) :
// lettres épaisses, dégradé en bandes, liseré clair en haut, ombre en bas, relief 3D et contour sombre.
// Chaque lettre est une petite Image (1 point = 1 pixel) que le moteur agrandit sans lissage : gros pixels nets.
// Nécessite struct Image { int w, h; uint32_t *px; } (moteur.h) avant l'inclusion.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct GlyphePixel { char c; const char *rangs[7]; };
static const GlyphePixel GLYPHES_PIXEL[] = {
    { 'A', { ".####.", "##..##", "##..##", "######", "##..##", "##..##", "##..##" } },
    { 'B', { "#####.", "##..##", "##..##", "#####.", "##..##", "##..##", "#####." } },
    { 'E', { "######", "##....", "##....", "#####.", "##....", "##....", "######" } },
    { 'G', { ".####.", "##..##", "##....", "##.###", "##..##", "##..##", ".#####" } },
    { 'I', { "####", ".##.", ".##.", ".##.", ".##.", ".##.", "####" } },
    { 'M', { "##...##", "###.###", "#######", "##.#.##", "##...##", "##...##", "##...##" } },
    { 'N', { "##..##", "###.##", "######", "##.###", "##..##", "##..##", "##..##" } },
    { 'O', { ".####.", "##..##", "##..##", "##..##", "##..##", "##..##", ".####." } },
    { 'P', { "#####.", "##..##", "##..##", "#####.", "##....", "##....", "##...." } },
    { 'R', { "#####.", "##..##", "##..##", "#####.", "##.##.", "##..##", "##..##" } },
    { 'S', { ".#####", "##....", "##....", ".####.", "....##", "....##", "#####." } },
    { 'T', { "######", "..##..", "..##..", "..##..", "..##..", "..##..", "..##.." } },
    { 'U', { "##..##", "##..##", "##..##", "##..##", "##..##", "##..##", ".####." } },
    { 'X', { "##..##", "##..##", ".####.", "..##..", ".####.", "##..##", "##..##" } },
    { 'Q', { ".####.", "##..##", "##..##", "##..##", "##.###", ".####.", "....##" } },
    { 'J', { "..####", "....##", "....##", "....##", "....##", "##..##", ".####." } },
    { '?', { ".####.", "##..##", "....##", "..###.", "..##..", "......", "..##.." } },
    { 'C', { ".####.", "##..##", "##....", "##....", "##....", "##..##", ".####." } },
    { 'D', { "#####.", "##..##", "##..##", "##..##", "##..##", "##..##", "#####." } },
    { 'F', { "######", "##....", "##....", "#####.", "##....", "##....", "##...." } },
    { 'H', { "##..##", "##..##", "##..##", "######", "##..##", "##..##", "##..##" } },
    { 'K', { "##..##", "##.##.", "####..", "###...", "####..", "##.##.", "##..##" } },
    { 'L', { "##....", "##....", "##....", "##....", "##....", "##....", "######" } },
    { 'V', { "##..##", "##..##", "##..##", "##..##", "##..##", ".####.", "..##.." } },
    { 'W', { "##...##", "##...##", "##...##", "##.#.##", "#######", "###.###", "##...##" } },
    { 'Y', { "##..##", "##..##", ".####.", "..##..", "..##..", "..##..", "..##.." } },
    { 'Z', { "######", "....##", "...##.", "..##..", ".##...", "##....", "######" } },
    { '0', { ".####.", "##..##", "##.###", "######", "###.##", "##..##", ".####." } },
    { '1', { "..##..", ".###..", "####..", "..##..", "..##..", "..##..", "######" } },
    { '2', { ".####.", "##..##", "....##", "..###.", ".##...", "##....", "######" } },
    { '3', { ".####.", "##..##", "....##", "..###.", "....##", "##..##", ".####." } },
    { '4', { "...###", "..####", ".##.##", "##..##", "######", "....##", "....##" } },
    { '5', { "######", "##....", "#####.", "....##", "....##", "##..##", ".####." } },
    { '6', { ".####.", "##....", "##....", "#####.", "##..##", "##..##", ".####." } },
    { '7', { "######", "....##", "...##.", "..##..", "..##..", "..##..", "..##.." } },
    { '8', { ".####.", "##..##", "##..##", ".####.", "##..##", "##..##", ".####." } },
    { '9', { ".####.", "##..##", "##..##", ".#####", "....##", "....##", ".####." } },
};

// bandes : dégradé du haut vers le bas ; clair : bord supérieur ; sombre : bord inférieur
struct PalettePixel { uint32_t bandes[4], clair, sombre, relief, contour; };
static const PalettePixel PAL_OR    = { { 0xFFF3A6, 0xFFD23C, 0xF7A928, 0xE0781A }, 0xFFFBE0, 0xA8500C, 0x6E300A, 0x241005 };
static const PalettePixel PAL_CYAN  = { { 0xD8FFFF, 0x72EEFF, 0x2CC4EE, 0x1590D2 }, 0xFFFFFF, 0x0C5C9C, 0x0A3470, 0x060F2C };
static const PalettePixel PAL_BLANC = { { 0xFFFFFF, 0xF2F4FF, 0xDDE2F5, 0xC4CBE8 }, 0xFFFFFF, 0x8890B0, 0x30344C, 0x0A0C18 };

static const int PIX_U = 2;       // points par case du dessin
static const int PIX_RELIEF = 3;  // épaisseur du relief vers le bas (points)
static const int PIX_MARGE = 1;   // place du contour

static const GlyphePixel *glyphePixel(char c)
{
    for (const GlyphePixel &g : GLYPHES_PIXEL) if (g.c == c) return &g;
    return NULL;
}

// Fabrique l'image d'une lettre ; renvoie l'avance (en points) jusqu'à la lettre suivante.
static int lettrePixel(Image &im, char c, const PalettePixel &p)
{
    const GlyphePixel *g = glyphePixel(c);
    if (!g) return 0;
    const int lw = (int)strlen(g->rangs[0]), fw = lw * PIX_U, fh = 7 * PIX_U;
    const int iw = fw + 2 * PIX_MARGE, ih = fh + PIX_RELIEF + 2 * PIX_MARGE;
    uint8_t t[32][32] = { { 0 } };   // 0 vide, 1 lettre, 2 relief, 3 contour
    for (int y = 0; y < fh; y++)
        for (int x = 0; x < fw; x++)
            if (g->rangs[y / PIX_U][x / PIX_U] == '#') t[y + PIX_MARGE][x + PIX_MARGE] = 1;
    for (int y = ih - 1; y >= 0; y--)
        for (int x = 0; x < iw; x++)
            if (t[y][x] == 1) for (int d = 1; d <= PIX_RELIEF && y + d < ih; d++) if (!t[y + d][x]) t[y + d][x] = 2;
    for (int y = 0; y < ih; y++)
        for (int x = 0; x < iw; x++) {
            if (t[y][x]) continue;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                int yy = y + dy, xx = x + dx;
                if (yy >= 0 && yy < ih && xx >= 0 && xx < iw && (t[yy][xx] == 1 || t[yy][xx] == 2)) t[y][x] = 3;
            }
        }
    free(im.px);
    im.w = iw; im.h = ih;
    im.px = (uint32_t *)calloc((size_t)iw * ih, 4);
    for (int y = 0; y < ih; y++)
        for (int x = 0; x < iw; x++) {
            uint32_t c2;
            switch (t[y][x]) {
            case 1: {
                int ly = y - PIX_MARGE;
                if (ly == 0 || t[y - 1][x] != 1) c2 = p.clair;
                else if (t[y + 1][x] != 1) c2 = p.sombre;
                else c2 = p.bandes[ly * 4 / fh];
                break; }
            case 2: c2 = p.relief; break;
            case 3: c2 = p.contour; break;
            default: continue;
            }
            im.px[y * iw + x] = 0xFF000000u | c2;
        }
    return fw + PIX_U;
}

struct TitrePixel { Image lettres[24]; int x[24]; int n = 0, largeur = 0, hauteur = 0; };

static void fabriquerTitrePixel(TitrePixel &t, const char *s, const PalettePixel &p)
{
    int x = 0;
    t.n = 0;
    for (; *s && t.n < 24; s++) {
        if (*s == ' ') { x += 3 * PIX_U; continue; }
        int av = lettrePixel(t.lettres[t.n], *s, p);
        if (!av) continue;
        t.x[t.n++] = x;
        x += av;
    }
    t.largeur = x - PIX_U + 2 * PIX_MARGE;
    t.hauteur = 7 * PIX_U + PIX_RELIEF + 2 * PIX_MARGE;
}

// ---------- Petits dessins pixel-art (consoles) -------------------------------------------------------------
// Une lettre = une couleur : k contour, g gris clair, w blanc cassé, d gris foncé, r rouge, p violet, l violet clair,
// c couleur de la console (teinte), s teinte assombrie, y jaune, . transparent.
static const char *SPRITE_NES[] = {
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "kggggggggggggggggggggggggggggk",
    "kgwwwwwwwwwwwwwwwwwwwwwwwwwwgk",
    "kgwddddddddddddddddddddddddwgk",
    "kgwdkkkkkkkkkkkkkkkkkkkkkkdwgk",
    "kgwddddddddddddddddddddddddwgk",
    "kgwwwwwwwwwwwwwwwwwwwwwwwwwwgk",
    "kggggggggggggggggggggggggggggk",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "kddddddddddddddddddddddddddddk",
    "kdggggggggggggggggggggggggggdk",
    "kdgrrgggggggggggggkkkgkkkgggdk",
    "kdgrrgggwwgwwgggggkdkgkdkgggdk",
    "kdggggggggggggggggkkkgkkkgggdk",
    "kdggggggggggggggggggggggggggdk",
    "kddddddddddddddddddddddddddddk",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
};
static const char *SPRITE_GC[] = {
    ".....kkkkkkkkkkkkkk.....",
    ".....kddddddddddddk.....",
    ".....kdkkkkkkkkkkdk.....",
    "kkkkkkdkkkkkkkkkkdkkkkkk",
    "kppppppppppppppppppppppk",
    "kppppppppppppppppppppppk",
    "kpppppppkkkkkkkkpppppppk",
    "kppppppkllllllllkppppppk",
    "kpppppkllllllllllkpppppk",
    "kpppppklllllkllllkpppppk",
    "kpppppkllllkpkllllkppppk",
    "kpppppklllllkllllkpppppk",
    "kpppppkllllllllllkpppppk",
    "kppppppkllllllllkppppppk",
    "kpppppppkkkkkkkkpppppppk",
    "kppppppppppppppppppppppk",
    "kppppppppppppppppppyyppk",
    "kssssssssssssssssssssssk",
    "kkkkkkkkkkkkkkkkkkkkkkkk",
};
static const char *SPRITE_CARTOUCHE[] = {
    "kkkkkkkkkkkkkkkkkk",
    "kcccccccccccccccck",
    "kcckkkkkkkkkkkkcck",
    "kcckwwwwwwwwwwkcck",
    "kcckwyywwwwyywkcck",
    "kcckwwwwwwwwwwkcck",
    "kcckwwwkkkkwwwkcck",
    "kcckwwwwwwwwwwkcck",
    "kcckwwwwwwwwwwkcck",
    "kcckkkkkkkkkkkkcck",
    "kcccccccccccccccck",
    "kcssssssssssssssck",
    "kcccccccccccccccck",
    "kcssssssssssssssck",
    "kcccccccccccccccck",
    "kssssssssssssssssk",
    "kkkkkkkkkkkkkkkkkk",
};

static uint32_t assombrir(uint32_t c, int pct)
{
    int r = ((c >> 16) & 255) * pct / 100, g = ((c >> 8) & 255) * pct / 100, b = (c & 255) * pct / 100;
    return (uint32_t)(r << 16 | g << 8 | b);
}

// Fabrique l'image d'un dessin (n rangées de même largeur) ; teinte = couleur « c ».
static void spritePixel(Image &im, const char *const *rangs, int n, uint32_t teinte)
{
    int w = (int)strlen(rangs[0]);
    free(im.px);
    im.w = w; im.h = n;
    im.px = (uint32_t *)calloc((size_t)w * n, 4);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < w && rangs[y][x]; x++) {
            uint32_t c;
            switch (rangs[y][x]) {
            case 'k': c = 0x141018; break;   case 'g': c = 0xC4C4CA; break;   case 'w': c = 0xE9E9EE; break;
            case 'd': c = 0x5E5E68; break;   case 'r': c = 0xE03434; break;   case 'p': c = 0x6A4FB8; break;
            case 'l': c = 0x9D86E0; break;   case 'y': c = 0xFFD23C; break;
            case 'c': c = teinte; break;     case 's': c = assombrir(teinte, 62); break;
            default: continue;
            }
            im.px[y * w + x] = 0xFF000000u | c;
        }
}
