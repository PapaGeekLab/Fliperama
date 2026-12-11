// Fond pixel-art fabriqué par le programme (aucune image) : ciel étoilé, soleil rétro rayé, montagnes,
// sol quadrillé au néon et deux bornes d'arcade. Dessiné en 480 × 270 puis agrandi 4 fois (gros pixels).
#pragma once
#include <stdlib.h>
#include <stdint.h>

static uint32_t fondMelange(uint32_t a, uint32_t b, int t)   // t : 0..256
{
    int r = ((a >> 16 & 255) * (256 - t) + (b >> 16 & 255) * t) >> 8;
    int g = ((a >> 8 & 255) * (256 - t) + (b >> 8 & 255) * t) >> 8;
    int c = ((a & 255) * (256 - t) + (b & 255) * t) >> 8;
    return (uint32_t)(r << 16 | g << 8 | c);
}

static void fabriquerFondFliperama(Image &im)
{
    const int LW = 480, LH = 270, HORIZON = 158, E = 4;
    static uint32_t p[480 * 270];
    #define PX(x, y) p[(y) * LW + (x)]
    // ciel
    for (int y = 0; y < HORIZON; y++) {
        uint32_t c = fondMelange(0x07041A, 0x4A1068, y * 256 / HORIZON);
        for (int x = 0; x < LW; x++) PX(x, y) = c;
    }
    // étoiles (toujours les mêmes : générateur fixe)
    unsigned g = 2024;
    for (int k = 0; k < 140; k++) {
        g = g * 1103515245u + 12345u; int x = (g >> 8) % LW;
        g = g * 1103515245u + 12345u; int y = (g >> 8) % (HORIZON - 50);
        g = g * 1103515245u + 12345u;
        PX(x, y) = (g >> 8) % 5 ? 0x9A8CC8 : 0xFFFFFF;
    }
    // soleil : dégradé jaune → rose, coupé de bandes de plus en plus larges vers le bas
    const int SX = 240, SY = 120, SR = 62;
    for (int y = SY - SR; y < HORIZON; y++)
        for (int x = SX - SR; x <= SX + SR; x++) {
            int dx = x - SX, dy = y - SY;
            if (dx * dx + dy * dy > SR * SR || y < 0) continue;
            if (y > SY - 6) { int bande = (y - (SY - 6)) / 7, epais = 1 + bande / 2; if ((y - (SY - 6)) % 7 < epais) continue; }
            PX(x, y) = fondMelange(0xFFE45C, 0xFF3C8C, (y - (SY - SR)) * 256 / (2 * SR));
        }
    // montagnes : deux couches dentelées
    for (int couche = 0; couche < 2; couche++) {
        uint32_t c = couche ? 0x1B0A36 : 0x2E1257;
        int base = HORIZON, h = couche ? 26 : 40;
        for (int x = 0; x < LW; x++) {
            int a = (x * (couche ? 7 : 5) + couche * 90) % 120;
            int pic = a < 60 ? a : 120 - a;                          // dents de scie
            int haut = base - (pic * h / 60) - ((x * 13 + couche * 7) % 5);
            for (int y = haut; y < HORIZON; y++) if (y >= 0) PX(x, y) = c;
            if (!couche && haut >= 0 && haut < HORIZON) PX(x, haut) = 0x6A2C9A;   // arête éclairée
        }
    }
    // sol : fond sombre + grille au néon qui file vers l'horizon
    for (int y = HORIZON; y < LH; y++) {
        uint32_t c = fondMelange(0x1A0634, 0x05020E, (y - HORIZON) * 256 / (LH - HORIZON));
        for (int x = 0; x < LW; x++) PX(x, y) = c;
    }
    for (int k = 3; k < 14; k++) {                                   // lignes horizontales (de plus en plus serrées au loin)
        int y = HORIZON + (k * k * (LH - HORIZON)) / 169;
        if (y >= LH) continue;
        uint32_t c = fondMelange(0x6A1A8A, 0xFF3CC8, k * 256 / 14);
        for (int x = 0; x < LW; x++) PX(x, y) = c;
    }
    for (int x = 0; x < LW; x++) PX(x, HORIZON) = 0xFF5AD8;
    for (int k = -12; k <= 12; k++) {                                // lignes qui partent du point de fuite
        for (int y = HORIZON + 4; y < LH; y++) {
            int x = SX + k * 8 * (y - HORIZON) / 8;
            if (x >= 0 && x < LW) PX(x, y) = fondMelange(0x6A1A8A, 0x3CE0FF, (y - HORIZON) * 256 / (LH - HORIZON));
        }
    }
    // deux bornes d'arcade au premier plan
    for (int b = 0; b < 2; b++) {
        int x0 = b ? LW - 92 : 22, y0 = 150, w = 70, h = 120;
        uint32_t teinte = b ? 0x3CE0FF : 0xFF3CC8;
        for (int y = y0; y < LH; y++)
            for (int x = x0; x < x0 + w; x++) {
                bool bord = x == x0 || x == x0 + w - 1 || y == y0;
                PX(x, y) = bord ? fondMelange(teinte, 0x000000, 120) : 0x150C2A;
            }
        for (int y = y0 + 4; y < y0 + 18; y++) for (int x = x0 + 4; x < x0 + w - 4; x++) PX(x, y) = fondMelange(teinte, 0xFFFFFF, (y - y0) * 12);   // fronton
        for (int y = y0 + 24; y < y0 + 66; y++)                                                                                                   // écran
            for (int x = x0 + 8; x < x0 + w - 8; x++) PX(x, y) = (y % 3 == 0) ? 0x0A3A4A : fondMelange(0x0E5A70, teinte, 60);
        for (int y = y0 + 72; y < y0 + 82; y++) for (int x = x0 + 4; x < x0 + w - 4; x++) PX(x, y) = 0x2A1A4A;                                // tableau de commande
        for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) if (dx * dx + dy * dy <= 5) PX(x0 + 18 + dx, y0 + 77 + dy) = 0xFF4040;   // bouton
        for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) if (dx * dx + dy * dy <= 5) PX(x0 + 30 + dx, y0 + 77 + dy) = 0xFFD23C;
        for (int y = y0 + 70; y < y0 + 78; y++) PX(x0 + 48, y) = 0xC8C8D8;                                                                       // manche
        for (int dy = -2; dy <= 1; dy++) for (int dx = -2; dx <= 2; dx++) PX(x0 + 48 + dx, y0 + 69 + dy) = 0xFF4040;
    }
    #undef PX
    // agrandissement ×4
    free(im.px);
    im.w = LW * E; im.h = LH * E;
    im.px = (uint32_t *)malloc((size_t)im.w * im.h * 4);
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) im.px[y * im.w + x] = 0xFF000000u | p[(y / E) * LW + x / E];
}
