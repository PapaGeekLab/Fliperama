// Frontend libretro commun (E1) : un programme du PKG par console (/app0/nes.bin, /app0/gb.bin…), chacun compilé
// avec son cœur d'émulation (FCEUmm pour la NES, Gambatte pour le Game Boy…) et deux réglages :
//   CONSOLE_ID  (dossier : "nes", "gb"…)   et   CONSOLE_NOM (journal et messages : "NES", "Game Boy"…).
// Il charge le jeu (fichier ou .zip), affiche l'image, joue le son, lit la manette.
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

// La console est choisie à la compilation (build.ps1) : -DCONSOLE_GB, sinon NES.
#if defined(CONSOLE_GB)
#define CONSOLE_ID  "gb"
#define CONSOLE_NOM "Game Boy"
#elif defined(CONSOLE_GBA)
#define CONSOLE_ID  "gba"
#define CONSOLE_NOM "Game Boy Advance"
#else
#define CONSOLE_ID  "nes"
#define CONSOLE_NOM "NES"
#endif
#define TAG CONSOLE_NOM " "                         // préfixe des lignes du journal
static const char *DOSSIER_CONSOLE = DOSSIER_DATA "/" CONSOLE_ID;
static struct retro_system_info g_sys;              // ce que le cœur accepte (extensions, besoin du fichier)

// ---------- Jeu : le fichier directement, ou dans un .zip le premier fichier qu'accepte le cœur ----------
static uint8_t *g_rom = NULL;
static size_t   g_romSize = 0;
static char     g_romName[256] = "";

static bool finitPar(const char *s, const char *ext)
{
    size_t n = strlen(s), m = strlen(ext);
    return n > m && strcasecmp(s + n - m, ext) == 0;
}
// extensions du cœur : « gb|gbc|dmg »
static bool accepteParCoeur(const char *nom)
{
    const char *d = strrchr(nom, '.');
    if (!d || !g_sys.valid_extensions) return false;
    char liste[128]; snprintf(liste, sizeof liste, "%s", g_sys.valid_extensions);
    for (char *e = strtok(liste, "|"); e; e = strtok(NULL, "|"))
        if (strcasecmp(d + 1, e) == 0) return true;
    return false;
}

static bool chargerRom(const char *chemin)
{
    if (finitPar(chemin, ".zip")) {
        mz_zip_archive zip; memset(&zip, 0, sizeof zip);
        if (!mz_zip_reader_init_file(&zip, chemin, 0)) { LOG(TAG "zip illisible : %s", chemin); return false; }
        int n = (int)mz_zip_reader_get_num_files(&zip);
        for (int i = 0; i < n; i++) {
            mz_zip_archive_file_stat st;
            if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory) continue;
            if (accepteParCoeur(st.m_filename)) {
                g_rom = (uint8_t *)mz_zip_reader_extract_to_heap(&zip, i, &g_romSize, 0);
                snprintf(g_romName, sizeof g_romName, "%s", st.m_filename);
                break;
            }
        }
        mz_zip_reader_end(&zip);
        if (!g_rom) { LOG(TAG "aucun jeu reconnu dans %s", chemin); return false; }
    } else {
        FILE *f = fopen(chemin, "rb");
        if (!f) { LOG(TAG "fichier introuvable : %s", chemin); return false; }
        fseek(f, 0, SEEK_END); g_romSize = ftell(f); fseek(f, 0, SEEK_SET);
        g_rom = (uint8_t *)malloc(g_romSize);
        fread(g_rom, 1, g_romSize, f);
        fclose(f);
        const char *b = strrchr(chemin, '/');
        snprintf(g_romName, sizeof g_romName, "%s", b ? b + 1 : chemin);
    }
    LOG(TAG "ROM chargee : %s (%u octets)", g_romName, (unsigned)g_romSize);
    return true;
}

// Certains cœurs (FCEUmm) ignorent le jeu en mémoire (need_fullpath) et relisent le fichier par son chemin :
// pour un .zip, on écrit le jeu extrait dans <dossier de données>/<console>/tmp/ et c'est ce chemin qu'on donne.
static char g_cheminCoeur[400];
static const char *cheminPourCoeur(const char *chemin)
{
    if (!finitPar(chemin, ".zip") || !g_sys.need_fullpath) return chemin;
    mkdir(DOSSIER_CONSOLE, 0777);
    snprintf(g_cheminCoeur, sizeof g_cheminCoeur, "%s/tmp", DOSSIER_CONSOLE);
    mkdir(g_cheminCoeur, 0777);
    snprintf(g_cheminCoeur, sizeof g_cheminCoeur, "%s/tmp/%s", DOSSIER_CONSOLE, g_romName);
    FILE *f = fopen(g_cheminCoeur, "wb");
    if (!f) { LOG(TAG "impossible d'ecrire %s", g_cheminCoeur); return chemin; }
    fwrite(g_rom, 1, g_romSize, f);
    fclose(f);
    LOG(TAG "jeu extrait pour le coeur : %s", g_cheminCoeur);
    return g_cheminCoeur;
}

// ---------- Son : file circulaire remplie par le cœur, vidée par un fil dédié ----------
static const int AUDIO_BLOC = 256;                 // échantillons stéréo par envoi à la PS4
static int16_t   g_ring[48000 * 2];                // 0,5 s stéréo
static volatile int g_rd = 0, g_wr = 0;
static pthread_mutex_t g_audioMtx = PTHREAD_MUTEX_INITIALIZER;
static int g_audio = -1;

// Le cœur donne son propre rythme (FCEUmm 48 kHz, Gambatte ~32 kHz…) : on le convertit en 48 kHz (interpolation).
static double  g_pas = 1.0, g_phase = 0.0;          // échantillons du cœur par échantillon PS4
static int16_t g_prec[2] = { 0, 0 };
static size_t audioBatch(const int16_t *data, size_t frames)
{
    pthread_mutex_lock(&g_audioMtx);
    const int cap = sizeof g_ring / sizeof g_ring[0];
    for (size_t k = 0; k < frames; k++) {
        const int16_t *cur = data + 2 * k;
        while (g_phase < 1.0) {
            int next = (g_wr + 2) % cap;
            if (next == g_rd || (g_wr + 1) % cap == g_rd) break;     // plein : on jette
            for (int c = 0; c < 2; c++) g_ring[(g_wr + c) % cap] = (int16_t)(g_prec[c] + (cur[c] - g_prec[c]) * g_phase);
            g_wr = next;
            g_phase += g_pas;
        }
        if (g_phase >= 1.0) g_phase -= 1.0;
        g_prec[0] = cur[0]; g_prec[1] = cur[1];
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

// ---------- Image : agrandie du plus grand nombre entier qui tient dans l'écran 1080p (NES x4, Game Boy x7…) ----------
static int g_fmt = RETRO_PIXEL_FORMAT_0RGB1555;

static void videoRefresh(const void *data, unsigned w, unsigned h, size_t pitch)
{
    if (!data || !w || !h) return;                   // image identique à la précédente
    int ECHELLE = (int)(W / w) < (int)(H / h) ? (int)(W / w) : (int)(H / h);
    if (ECHELLE < 1) ECHELLE = 1;
    if (w * ECHELLE > 1920) w = 1920 / ECHELLE;
    int ox = (W - (int)w * ECHELLE) / 2, oy = (H - (int)h * ECHELLE) / 2;
    if (ox < 0) ox = 0; if (oy < 0) oy = 0;
    uint32_t *fb = g_fb[g_cur];
    for (unsigned y = 0; y < h; y++) {
        const uint8_t *src = (const uint8_t *)data + y * pitch;
        uint32_t ligne[1920];
        for (unsigned x = 0; x < w; x++) {
            uint32_t c;
            if (g_fmt == RETRO_PIXEL_FORMAT_XRGB8888) c = ((const uint32_t *)src)[x] & 0xFFFFFF;
            else if (g_fmt == RETRO_PIXEL_FORMAT_RGB565) {
                uint16_t p = ((const uint16_t *)src)[x];
                c = ((p >> 11 & 31) * 255 / 31) << 16 | ((p >> 5 & 63) * 255 / 63) << 8 | ((p & 31) * 255 / 31);
            } else {                                  // 0RGB1555 (format par défaut de libretro)
                uint16_t p = ((const uint16_t *)src)[x];
                c = ((p >> 10 & 31) * 255 / 31) << 16 | ((p >> 5 & 31) * 255 / 31) << 8 | ((p & 31) * 255 / 31);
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
// Game Boy Advance : L1 = L, R1 = R, et Select passe sur L2/R2.
#if defined(CONSOLE_GBA)
#define BOUTONS_SELECT (ORBIS_PAD_BUTTON_L2 | ORBIS_PAD_BUTTON_R2)
#else
#define BOUTONS_SELECT (ORBIS_PAD_BUTTON_R1 | ORBIS_PAD_BUTTON_L1)
#endif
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
        case RETRO_DEVICE_ID_JOYPAD_SELECT: return (b & BOUTONS_SELECT) != 0;
#if defined(CONSOLE_GBA)
        case RETRO_DEVICE_ID_JOYPAD_L:      return (b & ORBIS_PAD_BUTTON_L1) != 0;
        case RETRO_DEVICE_ID_JOYPAD_R:      return (b & ORBIS_PAD_BUTTON_R1) != 0;
#endif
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
    LOG(TAG "coeur %s", buf);
}

static bool environnement(unsigned cmd, void *data)
{
    const char *DOSSIER = DOSSIER_CONSOLE;
    switch (cmd) {
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            int f = *(const enum retro_pixel_format *)data;
            if (f == RETRO_PIXEL_FORMAT_XRGB8888 || f == RETRO_PIXEL_FORMAT_RGB565) { g_fmt = f; LOG(TAG "format d'image %d", f); return true; }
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
    LOG(TAG "retour a l'interface (%s)", pourquoi);
    passerLaMain("/app0/eboot.bin", "retour=" CONSOLE_ID);
    for (;;) sceKernelUsleep(1000000);
}

int main(int argc, char **argv)
{
    netlogInit("a");
    LOG("=== Programme " CONSOLE_NOM " demarre ===");
    journaliserArgs(CONSOLE_ID, argc, argv);
    retro_get_system_info(&g_sys);
    LOG(TAG "coeur %s %s, extensions %s, fichier %s", g_sys.library_name, g_sys.library_version,
        g_sys.valid_extensions, g_sys.need_fullpath ? "oui" : "non");
    const char *rom = chercherArg(argc, argv, "rom=");

    if (!videoInit() || !padInit()) { LOG(TAG "echec ecran/manette"); quitter("echec init"); }
    sceSystemServiceHideSplashScreen();
    for (int i = 0; i < 2; i++) { memset(g_fb[i], 0, (size_t)W * H * 4); }   // fond noir

    if (!rom || !chargerRom(rom)) quitter("ROM illisible");

    // Son : 48 kHz stéréo, blocs de 256 échantillons
    sceAudioOutInit();
    g_audio = sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0, AUDIO_BLOC, 48000,
                              ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
    LOG(TAG "sortie son : %x", g_audio);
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
        LOG(TAG "le coeur refuse le jeu");
        // message à l'écran 4 s au lieu d'un écran noir
        if (fontInit()) for (int i = 1; i <= 240; i++) {
            gradient(40, 10, 10, 10, 10, 10);
            drawTextCentered(g_faceSmall, "Ce jeu " CONSOLE_NOM " n'a pas pu demarrer", 480, 255, 255, 255);
            drawTextCentered(g_faceTiny, g_romName, 580, 220, 200, 200);
            videoFlip(i);
        }
        quitter("jeu refuse");
    }
    struct retro_system_av_info av; retro_get_system_av_info(&av);
    LOG(TAG "jeu lance : %ux%u, %.3f images/s, son %.0f Hz", av.geometry.base_width, av.geometry.base_height,
        av.timing.fps, av.timing.sample_rate);
    if (av.timing.sample_rate > 1000) g_pas = av.timing.sample_rate / 48000.0;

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
        if (frame % 600 == 0) LOG(TAG "image %d", frame);
    }
}
