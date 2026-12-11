// Outils communs à tous les programmes du PKG : écran 1080p, texte FreeType, manette.
#pragma once
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/Sysmodule.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <proto-include.h>   // FreeType
#include "netlog.h"

static const int W = 1920;
static const int H = 1080;

// ---------- Écran ----------------------------------------------------------
static int       g_video;
static uint32_t *g_fb[2];
static int       g_cur = 0;
static OrbisKernelEqueue g_flipQueue;

static bool videoInit()
{
    g_video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, 0);
    if (g_video < 0) { LOG("sceVideoOutOpen a echoue: %x", g_video); return false; }

    sceKernelCreateEqueue(&g_flipQueue, "bb flip");
    sceVideoOutAddFlipEvent(g_flipQueue, g_video, 0);

    const size_t fbSize = (size_t)W * H * 4;
    const size_t align = 0x200000;
    const size_t total = (fbSize * 2 + align - 1) / align * align;

    off_t off;
    void *mem = NULL;
    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), total, align, 3, &off) < 0)
    { LOG("allocation memoire video impossible"); return false; }
    if (sceKernelMapDirectMemory(&mem, total, 0x33, 0, off, align) < 0)
    { LOG("mapping memoire video impossible"); return false; }

    g_fb[0] = (uint32_t *)mem;
    g_fb[1] = (uint32_t *)((char *)mem + fbSize);

    OrbisVideoOutBufferAttribute attr;
    sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, W, H, W);
    if (sceVideoOutRegisterBuffers(g_video, 0, (void **)g_fb, 2, &attr) != 0)
    { LOG("enregistrement des buffers impossible"); return false; }

    sceVideoOutSetFlipRate(g_video, 0);   // 60 Hz
    return true;
}

static void videoFlip(int frame)
{
    sceVideoOutSubmitFlip(g_video, g_cur, ORBIS_VIDEO_OUT_FLIP_VSYNC, frame);
    for (;;) {
        OrbisVideoOutFlipStatus st;
        sceVideoOutGetFlipStatus(g_video, &st);
        if (st.flipArg == frame) break;
        OrbisKernelEvent ev; int n;
        if (sceKernelWaitEqueue(g_flipQueue, &ev, 1, &n, 0) != 0) break;
    }
    g_cur ^= 1;
}

static inline uint32_t rgb(int r, int g, int b) { return 0x80000000u | (r << 16) | (g << 8) | b; }

static void fillRect(int x, int y, int w, int h, uint32_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    uint32_t *fb = g_fb[g_cur];
    for (int j = 0; j < h; j++) {
        uint32_t *row = fb + (y + j) * W + x;
        for (int i = 0; i < w; i++) row[i] = c;
    }
}

// Dégradé vertical entre deux couleurs
static void gradient(int r1, int g1, int b1, int r2, int g2, int b2)
{
    uint32_t *fb = g_fb[g_cur];
    for (int y = 0; y < H; y++) {
        int r = r1 + (r2 - r1) * y / H, g = g1 + (g2 - g1) * y / H, b = b1 + (b2 - b1) * y / H;
        uint32_t c = rgb(r, g, b);
        uint32_t *row = fb + y * W;
        for (int x = 0; x < W; x++) row[x] = c;
    }
}

// ---------- Texte (FreeType, avec lissage) ---------------------------------
static FT_Library g_ft;
static FT_Face    g_faceBig, g_faceSmall, g_faceTiny;

static bool fontInit()
{
    if (sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL) < 0) { LOG("FreeType introuvable"); return false; }
    if (FT_Init_FreeType(&g_ft) != 0) return false;
    const char *path = "/app0/assets/fonts/Gontserrat-Regular.ttf";
    if (FT_New_Face(g_ft, path, 0, &g_faceBig) != 0 || FT_New_Face(g_ft, path, 0, &g_faceSmall) != 0 ||
        FT_New_Face(g_ft, path, 0, &g_faceTiny) != 0)
    { LOG("police introuvable: %s", path); return false; }
    FT_Set_Pixel_Sizes(g_faceBig, 0, 110);
    FT_Set_Pixel_Sizes(g_faceSmall, 0, 48);
    FT_Set_Pixel_Sizes(g_faceTiny, 0, 34);
    return true;
}

// Lettre suivante d'un texte UTF-8 (accents : « Pokémon », « é »…)
static uint32_t gfxUtf8(const char *&s)
{
    unsigned char c = *s++;
    if (c < 0x80) return c;
    if ((c >> 5) == 6 && *s) return ((c & 31) << 6) | (*s++ & 63);
    if ((c >> 4) == 14 && s[0] && s[1]) { uint32_t r = ((c & 15) << 12) | ((s[0] & 63) << 6) | (s[1] & 63); s += 2; return r; }
    return '?';
}

// Mesure la largeur d'un texte (pour le centrer)
static int textWidth(FT_Face face, const char *s)
{
    int w = 0;
    while (*s) {
        if (FT_Load_Char(face, gfxUtf8(s), FT_LOAD_DEFAULT) == 0) w += face->glyph->advance.x >> 6;
    }
    return w;
}

static void drawText(FT_Face face, const char *s, int x, int y, int r, int g, int b)
{
    uint32_t *fb = g_fb[g_cur];
    while (*s) {
        if (FT_Load_Char(face, gfxUtf8(s), FT_LOAD_RENDER) != 0) continue;
        FT_GlyphSlot gl = face->glyph;
        for (int j = 0; j < (int)gl->bitmap.rows; j++) {
            int py = y + j - gl->bitmap_top;
            if (py < 0 || py >= H) continue;
            for (int i = 0; i < (int)gl->bitmap.width; i++) {
                int px = x + i + gl->bitmap_left;
                if (px < 0 || px >= W) continue;
                int a = gl->bitmap.buffer[j * gl->bitmap.pitch + i];
                if (!a) continue;
                uint32_t d = fb[py * W + px];
                int dr = (d >> 16) & 0xFF, dg = (d >> 8) & 0xFF, db = d & 0xFF;
                fb[py * W + px] = rgb(dr + (r - dr) * a / 255, dg + (g - dg) * a / 255, db + (b - db) * a / 255);
            }
        }
        x += gl->advance.x >> 6;
    }
}

static void drawTextCentered(FT_Face face, const char *s, int y, int r, int g, int b)
{
    drawText(face, s, (W - textWidth(face, s)) / 2, y, r, g, b);
}

// ---------- Manette --------------------------------------------------------
static int g_pad = -1;

static bool padInit()
{
    if (scePadInit() != 0) { LOG("scePadInit a echoue"); return false; }
    OrbisUserServiceInitializeParams p;
    p.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&p);
    int user;
    sceUserServiceGetInitialUser(&user);
    g_pad = scePadOpen(user, 0, 0, NULL);
    if (g_pad < 0) { LOG("scePadOpen a echoue: %x", g_pad); return false; }
    return true;
}

