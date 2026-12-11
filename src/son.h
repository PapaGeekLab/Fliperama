// D1 — Sons d'interface : un petit mélangeur (8 voix) sur la sortie son de la PS4 (48 kHz stéréo).
// Les sons de base (déplacement, validation, retour) sont fabriqués par calcul : aucun fichier nécessaire.
// Un fichier WAV 16 bits (mono ou stéréo, 48 kHz) peut aussi être chargé (thèmes de sons, phase D7).
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include <orbis/AudioOut.h>
#include <orbis/UserService.h>
#include "netlog.h"

struct Son { int16_t *data = NULL; int frames = 0; };   // stéréo entrelacé

static const int SON_BLOC = 256;
static int g_sonPort = -1;
static pthread_mutex_t g_sonMtx = PTHREAD_MUTEX_INITIALIZER;
struct Voix { const Son *son; int pos; int volume; };
static Voix g_voix[8];
static int g_volumeGeneral = 200;      // 0..256
static bool g_sonsCoupes = false;      // D7 : sons d'interface coupés
// D7 : musique d'ambiance (une boucle jouée en continu, volume qui glisse doucement vers la cible)
static const Son *g_musique = NULL;
static int g_musiquePos = 0, g_musiqueVol = 0;
static volatile int g_musiqueCible = 0;   // 0..256

// Note courte : fréquence de départ -> d'arrivée (glissando), durée en ms, enveloppe douce
static void fabriquerBip(Son &s, float f0, float f1, int ms, float force = 0.35f)
{
    s.frames = 48 * ms;
    s.data = (int16_t *)malloc(s.frames * 4);
    float phase = 0;
    for (int i = 0; i < s.frames; i++) {
        float t = (float)i / s.frames;
        float f = f0 + (f1 - f0) * t;
        phase += 2 * 3.14159265f * f / 48000;
        float env = (t < 0.05f ? t / 0.05f : 1.0f) * (1 - t) * (1 - t);
        float v = (sinf(phase) + 0.25f * sinf(2 * phase)) * env * force;
        int16_t e = (int16_t)(v * 32767);
        s.data[i * 2] = e; s.data[i * 2 + 1] = e;
    }
}

static bool chargerWav(Son &s, const char *chemin)
{
    FILE *f = fopen(chemin, "rb"); if (!f) return false;
    uint8_t h[44];
    if (fread(h, 1, 44, f) != 44 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) { fclose(f); return false; }
    int canaux = h[22], bits = h[34];
    fseek(f, 0, SEEK_END); long n = ftell(f) - 44; fseek(f, 44, SEEK_SET);
    if (bits != 16 || canaux < 1 || canaux > 2) { fclose(f); return false; }
    int16_t *brut = (int16_t *)malloc(n); fread(brut, 1, n, f); fclose(f);
    s.frames = n / (2 * canaux);
    s.data = (int16_t *)malloc(s.frames * 4);
    for (int i = 0; i < s.frames; i++) {
        s.data[i * 2] = brut[i * canaux]; s.data[i * 2 + 1] = brut[i * canaux + canaux - 1];
    }
    free(brut);
    return true;
}

static void jouer(const Son &s, int volume = 256)
{
    if (g_sonPort < 0 || !s.data || g_sonsCoupes) return;
    pthread_mutex_lock(&g_sonMtx);
    int libre = 0;
    for (int i = 0; i < 8; i++) if (!g_voix[i].son) { libre = i; break; } else if (g_voix[i].pos > g_voix[libre].pos) libre = i;
    g_voix[libre] = { &s, 0, volume };
    pthread_mutex_unlock(&g_sonMtx);
}

static void *filSon(void *)
{
    static int16_t bloc[SON_BLOC * 2];
    static int32_t mix[SON_BLOC * 2];
    for (;;) {
        memset(mix, 0, sizeof mix);
        pthread_mutex_lock(&g_sonMtx);
        for (Voix &v : g_voix) {
            if (!v.son) continue;
            int n = v.son->frames - v.pos; if (n > SON_BLOC) n = SON_BLOC;
            for (int i = 0; i < n * 2; i++) mix[i] += v.son->data[v.pos * 2 + i] * v.volume >> 8;
            v.pos += n;
            if (v.pos >= v.son->frames) v.son = NULL;
        }
        // musique d'ambiance en boucle
        int cible = g_musiqueCible;
        if (g_musiqueVol < cible) g_musiqueVol++; else if (g_musiqueVol > cible) g_musiqueVol--;
        if (g_musique && g_musique->data && g_musiqueVol > 0) {
            const Son *m = g_musique;
            for (int i = 0; i < SON_BLOC; i++) {
                if (g_musiquePos >= m->frames) g_musiquePos = 0;
                mix[i * 2] += m->data[g_musiquePos * 2] * g_musiqueVol >> 8;
                mix[i * 2 + 1] += m->data[g_musiquePos * 2 + 1] * g_musiqueVol >> 8;
                g_musiquePos++;
            }
        }
        pthread_mutex_unlock(&g_sonMtx);
        for (int i = 0; i < SON_BLOC * 2; i++) {
            int x = mix[i] * g_volumeGeneral >> 8;
            bloc[i] = x > 32767 ? 32767 : x < -32768 ? -32768 : x;
        }
        sceAudioOutOutput(g_sonPort, bloc);
    }
    return NULL;
}

// Les sons de l'interface
static Son g_sonDeplacer, g_sonValider, g_sonRetour, g_sonPage;

static void sonInit()
{
    sceAudioOutInit();
    g_sonPort = sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0, SON_BLOC, 48000,
                                ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
    LOG("SON sortie : %x", g_sonPort);
    if (g_sonPort < 0) return;
    fabriquerBip(g_sonDeplacer, 1400, 1500, 35, 0.18f);
    fabriquerBip(g_sonValider, 700, 1400, 120, 0.35f);
    fabriquerBip(g_sonRetour, 900, 500, 110, 0.30f);
    fabriquerBip(g_sonPage, 600, 900, 80, 0.25f);
    pthread_t t; pthread_create(&t, NULL, filSon, NULL);
}
