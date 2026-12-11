// Programme NES du PKG (/app0/nes.bin) — test B6.
// Le cœur d'émulation est FCEUmm (libretro, GPL-2.0, externe/libretro-fceumm), compilé DANS ce programme.
// Ce fichier est le « frontend » : il charge la ROM (.nes ou .zip), affiche l'image, joue le son, lit la manette.
// Lancé par l'interface avec l'argument « rom=<chemin> » ; le pavé tactile rend la main à l'interface.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <pthread.h>
#include <orbis/AudioOut.h>
#include "../src/gfx.h"
#include "../src/relais.h"
#include "libretro.h"
#include "miniz.h"

// ---------- ROM : .nes directement, ou le premier .nes/.fds/.unf d'un .zip ----------
static uint8_t *g_rom = NULL;
static size_t   g_romSize = 0;
static char     g_romName[256] = "";

static bool finitPar(const char *s, const char *ext)
{
    size_t n = strlen(s), m = strlen(ext);
    return n > m && strcasecmp(s + n - m, ext) == 0;
}

static bool chargerRom(const char *chemin)
{
    if (finitPar(chemin, ".zip")) {
        mz_zip_archive zip; memset(&zip, 0, sizeof zip);
        if (!mz_zip_reader_init_file(&zip, chemin, 0)) { LOG("NES zip illisible : %s", chemin); return false; }
        int n = (int)mz_zip_reader_get_num_files(&zip);
        for (int i = 0; i < n; i++) {
            mz_zip_archive_file_stat st;
            if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory) continue;
            if (finitPar(st.m_filename, ".nes") || finitPar(st.m_filename, ".fds") || finitPar(st.m_filename, ".unf")) {
                g_rom = (uint8_t *)mz_zip_reader_extract_to_heap(&zip, i, &g_romSize, 0);
                snprintf(g_romName, sizeof g_romName, "%s", st.m_filename);
                break;
            }
        }
        mz_zip_reader_end(&zip);
        if (!g_rom) { LOG("NES aucun jeu NES dans %s", chemin); return false; }
    } else {
        FILE *f = fopen(chemin, "rb");
        if (!f) { LOG("NES fichier introuvable : %s", chemin); return false; }
        fseek(f, 0, SEEK_END); g_romSize = ftell(f); fseek(f, 0, SEEK_SET);
        g_rom = (uint8_t *)malloc(g_romSize);
        fread(g_rom, 1, g_romSize, f);
        fclose(f);
        const char *b = strrchr(chemin, '/');
        snprintf(g_romName, sizeof g_romName, "%s", b ? b + 1 : chemin);
    }
    LOG("NES ROM chargee : %s (%u octets)", g_romName, (unsigned)g_romSize);
    return true;
}

// FCEUmm ignore la ROM en mémoire (need_fullpath) et relit le fichier par son chemin : pour un .zip, on écrit
// le jeu extrait dans <dossier de données>/nes/tmp/ et c'est ce chemin qu'on lui donne.
static char g_cheminCoeur[400];
static const char *cheminPourCoeur(const char *chemin)
{
    if (!finitPar(chemin, ".zip")) return chemin;
    mkdir(DOSSIER_DATA "/nes", 0777);
    mkdir(DOSSIER_DATA "/nes/tmp", 0777);
    snprintf(g_cheminCoeur, sizeof g_cheminCoeur, DOSSIER_DATA "/nes/tmp/%s", g_romName);
    FILE *f = fopen(g_cheminCoeur, "wb");
    if (!f) { LOG("NES impossible d'ecrire %s", g_cheminCoeur); return chemin; }
    fwrite(g_rom, 1, g_romSize, f);
    fclose(f);
    LOG("NES jeu extrait pour le coeur : %s", g_cheminCoeur);
    return g_cheminCoeur;
}

// ---------- Son : file circulaire remplie par le cœur, vidée par un fil dédié ----------
static const int AUDIO_BLOC = 256;                 // échantillons stéréo par envoi à la PS4
static int16_t   g_ring[48000 * 2];                // 0,5 s stéréo
static volatile int g_rd = 0, g_wr = 0;
static pthread_mutex_t g_audioMtx = PTHREAD_MUTEX_INITIALIZER;
static int g_audio = -1;

static size_t audioBatch(const int16_t *data, size_t frames)
{
    pthread_mutex_lock(&g_audioMtx);
    const int cap = sizeof g_ring / sizeof g_ring[0];
    for (size_t i = 0; i < frames * 2; i++) {
        int next = (g_wr + 1) % cap;
        if (next == g_rd) break;                    // plein : on jette le reste
        g_ring[g_wr] = data[i]; g_wr = next;
    }
    pthread_mutex_unlock(&g_audioMtx);
    return frames;
}
static void audioSample(int16_t l, int16_t r) { int16_t s[2] = { l, r }; audioBatch(s, 1); }

static void *filAudio(void *)
{
    static int16_t bloc[AUDIO_BLOC * 2];
    const int cap = sizeof g_ring / sizeof g_ring[0];
    for (;;) {
        pthread_mutex_lock(&g_audioMtx);
        int dispo = (g_wr - g_rd + cap) % cap;
        if (dispo >= AUDIO_BLOC * 2) {
            for (int i = 0; i < AUDIO_BLOC * 2; i++) { bloc[i] = g_ring[g_rd]; g_rd = (g_rd + 1) % cap; }
        } else memset(bloc, 0, sizeof bloc);        // pas assez : silence (évite de bloquer)
        pthread_mutex_unlock(&g_audioMtx);
        sceAudioOutOutput(g_audio, bloc);           // bloque ~5,3 ms : donne le rythme
    }
    return NULL;
}

// ---------- Image : 256x240 agrandi x4 (1024x960) au centre de l'écran 1080p ----------
static const int ECHELLE = 4;
static int g_fmt = RETRO_PIXEL_FORMAT_0RGB1555;

static void videoRefresh(const void *data, unsigned w, unsigned h, size_t pitch)
{
    if (!data) return;                               // image identique à la précédente
    int ox = (W - (int)w * ECHELLE) / 2, oy = (H - (int)h * ECHELLE) / 2;
    if (ox < 0) ox = 0; if (oy < 0) oy = 0;
    uint32_t *fb = g_fb[g_cur];
    for (unsigned y = 0; y < h; y++) {
        const uint8_t *src = (const uint8_t *)data + y * pitch;
        uint32_t ligne[1024];
        for (unsigned x = 0; x < w && x < 256; x++) {
            uint32_t c;
            if (g_fmt == RETRO_PIXEL_FORMAT_XRGB8888) c = ((const uint32_t *)src)[x] & 0xFFFFFF;
            else {                                    // RGB565
                uint16_t p = ((const uint16_t *)src)[x];
                c = ((p >> 11 & 31) * 255 / 31) << 16 | ((p >> 5 & 63) * 255 / 63) << 8 | ((p & 31) * 255 / 31);
            }
            c |= 0x80000000u;
            for (int k = 0; k < ECHELLE; k++) ligne[x * ECHELLE + k] = c;
        }
        for (int k = 0; k < ECHELLE; k++) {
            int py = oy + (int)y * ECHELLE + k;
            if (py >= H) break;
            memcpy(fb + py * W + ox, ligne, w * ECHELLE * 4);
        }
    }
}

// ---------- Manette : X = A (sauter), Carré = B (courir), OPTIONS = Start, R1/L1 = Select ----------
static uint32_t g_boutons = 0;
static void inputPoll() {}
static int16_t inputState(unsigned port, unsigned device, unsigned, unsigned id)
{
    if (port != 0 || device != RETRO_DEVICE_JOYPAD) return 0;
    uint32_t b = g_boutons;
    switch (id) {
        case RETRO_DEVICE_ID_JOYPAD_A:      return (b & (ORBIS_PAD_BUTTON_CROSS | ORBIS_PAD_BUTTON_CIRCLE)) != 0;
        case RETRO_DEVICE_ID_JOYPAD_B:      return (b & (ORBIS_PAD_BUTTON_SQUARE | ORBIS_PAD_BUTTON_TRIANGLE)) != 0;
        case RETRO_DEVICE_ID_JOYPAD_START:  return (b & ORBIS_PAD_BUTTON_OPTIONS) != 0;
        case RETRO_DEVICE_ID_JOYPAD_SELECT: return (b & (ORBIS_PAD_BUTTON_R1 | ORBIS_PAD_BUTTON_L1)) != 0;
        case RETRO_DEVICE_ID_JOYPAD_UP:     return (b & ORBIS_PAD_BUTTON_UP) != 0;
        case RETRO_DEVICE_ID_JOYPAD_DOWN:   return (b & ORBIS_PAD_BUTTON_DOWN) != 0;
        case RETRO_DEVICE_ID_JOYPAD_LEFT:   return (b & ORBIS_PAD_BUTTON_LEFT) != 0;
        case RETRO_DEVICE_ID_JOYPAD_RIGHT:  return (b & ORBIS_PAD_BUTTON_RIGHT) != 0;
    }
    return 0;
}

// ---------- Environnement libretro (ce que le cœur demande au frontend) ----------
static void logCoeur(enum retro_log_level, const char *fmt, ...)
{
    char buf[400]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    size_t n = strlen(buf); if (n && buf[n - 1] == '\n') buf[n - 1] = 0;
    LOG("FCEUmm %s", buf);
}

static bool environnement(unsigned cmd, void *data)
{
    static const char *DOSSIER = DOSSIER_DATA "/nes";
    switch (cmd) {
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            int f = *(const enum retro_pixel_format *)data;
            if (f == RETRO_PIXEL_FORMAT_XRGB8888 || f == RETRO_PIXEL_FORMAT_RGB565) { g_fmt = f; LOG("NES format d'image %d", f); return true; }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            mkdir(DOSSIER, 0777);
            *(const char **)data = DOSSIER; return true;
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
            ((struct retro_log_callback *)data)->log = logCoeur; return true;
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            *(bool *)data = true; return true;
        default:
            return false;                             // options : valeurs par défaut du cœur
    }
}

static void quitter(const char *pourquoi)
{
    LOG("NES retour a l'interface (%s)", pourquoi);
    passerLaMain("/app0/eboot.bin", "retour=nes");
    for (;;) sceKernelUsleep(1000000);
}

int main(int argc, char **argv)
{
    netlogInit("a");
    LOG("=== Programme NES demarre ===");
    journaliserArgs("nes", argc, argv);
    const char *rom = chercherArg(argc, argv, "rom=");

    if (!videoInit() || !padInit()) { LOG("NES echec ecran/manette"); quitter("echec init"); }
    sceSystemServiceHideSplashScreen();
    for (int i = 0; i < 2; i++) { memset(g_fb[i], 0, (size_t)W * H * 4); }   // fond noir

    if (!rom || !chargerRom(rom)) quitter("ROM illisible");

    // Son : 48 kHz stéréo, blocs de 256 échantillons
    sceAudioOutInit();
    g_audio = sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0, AUDIO_BLOC, 48000,
                              ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
    LOG("NES sortie son : %x", g_audio);
    if (g_audio >= 0) { pthread_t t; pthread_create(&t, NULL, filAudio, NULL); }

    retro_set_environment(environnement);
    retro_set_video_refresh(videoRefresh);
    retro_set_audio_sample(audioSample);
    retro_set_audio_sample_batch(audioBatch);
    retro_set_input_poll(inputPoll);
    retro_set_input_state(inputState);
    retro_init();

    struct retro_game_info jeu = { cheminPourCoeur(rom), g_rom, g_romSize, NULL };
    if (!retro_load_game(&jeu)) {
        LOG("NES le coeur refuse le jeu");
        // message à l'écran 4 s au lieu d'un écran noir
        if (fontInit()) for (int i = 1; i <= 240; i++) {
            gradient(40, 10, 10, 10, 10, 10);
            drawTextCentered(g_faceSmall, "Ce jeu NES n'a pas pu demarrer", 480, 255, 255, 255);
            drawTextCentered(g_faceTiny, g_romName, 580, 220, 200, 200);
            videoFlip(i);
        }
        quitter("jeu refuse");
    }
    struct retro_system_av_info av; retro_get_system_av_info(&av);
    LOG("NES jeu lance : %ux%u, %.3f images/s, son %.0f Hz", av.geometry.base_width, av.geometry.base_height,
        av.timing.fps, av.timing.sample_rate);

    for (int frame = 1;; frame++) {
        OrbisPadData pd;
        scePadReadState(g_pad, &pd);
        g_boutons = pd.buttons;
        // stick gauche = croix directionnelle
        if (pd.leftStick.x < 64)  g_boutons |= ORBIS_PAD_BUTTON_LEFT;
        if (pd.leftStick.x > 192) g_boutons |= ORBIS_PAD_BUTTON_RIGHT;
        if (pd.leftStick.y < 64)  g_boutons |= ORBIS_PAD_BUTTON_UP;
        if (pd.leftStick.y > 192) g_boutons |= ORBIS_PAD_BUTTON_DOWN;
        if (pd.buttons & ORBIS_PAD_BUTTON_TOUCH_PAD) { retro_unload_game(); retro_deinit(); quitter("pave tactile"); }

        retro_run();
        videoFlip(frame);
        if (frame % 600 == 0) LOG("NES image %d", frame);
    }
}
