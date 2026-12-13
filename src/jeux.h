// La liste des jeux d'une console (DOSSIER_DATA/roms/<console>) et leur lancement : NES dans /app0/nes.bin,
// GameCube dans Dolphin (/app0/dolphin.bin, si AVEC_GAMECUBE).
// Dolphin démarre directement le jeu écrit dans /data/DolphinPS4/launch.txt (puis efface ce fichier),
// et quand on quitte le jeu il relance /app0/eboot.bin, c'est-à-dire notre interface.
#pragma once
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include "netlog.h"
#include "relais.h"

// Consoles : nom, identifiant (base de jeux, jaquettes), dossier des jeux, programme qui les lance, extensions.
// Les numéros ne changent jamais (ils sont gardés dans console.txt, favoris.txt, temps.txt…) : on ajoute à la fin.
struct Console { const char *nom, *id, *dossier, *programme; const char *ext[9]; };
static const Console CONSOLES[] = {
    { "GameCube", "gamecube", DOSSIER_DATA "/roms/gamecube", "/app0/dolphin.bin",
      { ".rvz", ".iso", ".gcm", ".gcz", ".ciso", ".wia", ".wbfs", ".tgc" } },
    { "NES", "nes", DOSSIER_DATA "/roms/nes", "/app0/nes.bin", { ".nes", ".zip", ".fds", ".unf" } },
    { "Game Boy", "gb", DOSSIER_DATA "/roms/gb", "/app0/gb.bin", { ".gb", ".zip" } },
    { "Game Boy Color", "gbc", DOSSIER_DATA "/roms/gbc", "/app0/gb.bin", { ".gbc", ".gb", ".zip" } },
#if AVEC_GBA
    { "Game Boy Advance", "gba", DOSSIER_DATA "/roms/gba", "/app0/gba.bin", { ".gba", ".zip" } },
#endif
};
static const int CONSOLE_GBA = AVEC_GBA ? 4 : -1;   // numéro de la Game Boy Advance (-1 : absente)
static const int NB_CONSOLES = sizeof CONSOLES / sizeof CONSOLES[0];
// Consoles lancées dans nos programmes libretro (toutes sauf le GameCube, qui passe par Dolphin)
static bool estLibretro(int c) { return c >= 1 && c < NB_CONSOLES; }
static int g_console = 0;
#define DOSSIER_GC CONSOLES[g_console].dossier
static const char *LAUNCH_TXT   = "/data/DolphinPS4/launch.txt";
static const char *MARQUE_JEU   = DOSSIER_DATA "/en-jeu.txt";   // posé avant de lancer un jeu
// D5 : la marque contient aussi la console et l'heure de début (pour le temps de jeu par profil)
static int g_partieConsole = -1;
static long g_partieDebut = 0;
static void poserMarque(const char *fichier)
{
    if (FILE *m = fopen(MARQUE_JEU, "w")) { fprintf(m, "%s\n%d\n%ld\n", fichier, g_console, (long)time(NULL)); fclose(m); }
}

static char g_jeux[2048][160];   // noms de fichiers
static int  g_nbJeux = 0;

static bool extensionOk(int console, const char *nom)
{
    size_t n = strlen(nom);
    for (const char *e : CONSOLES[console].ext) {
        if (!e) break;
        size_t m = strlen(e);
        if (n > m && strcasecmp(nom + n - m, e) == 0) return true;
    }
    return false;
}

static void listerJeux()
{
    g_nbJeux = 0;
    DIR *d = opendir(DOSSIER_GC);
    if (!d) { LOG("JEUX dossier %s illisible", DOSSIER_GC); return; }
    struct dirent *e;
    while ((e = readdir(d)) && g_nbJeux < 2048)
        if (e->d_name[0] != '.' && extensionOk(g_console, e->d_name))
            snprintf(g_jeux[g_nbJeux++], sizeof g_jeux[0], "%s", e->d_name);
    closedir(d);
    // tri alphabétique simple
    for (int i = 0; i < g_nbJeux; i++)
        for (int j = i + 1; j < g_nbJeux; j++)
            if (strcasecmp(g_jeux[j], g_jeux[i]) < 0) {
                char t[160]; strcpy(t, g_jeux[i]); strcpy(g_jeux[i], g_jeux[j]); strcpy(g_jeux[j], t);
            }
    LOG("JEUX %d jeu(x) %s dans %s", g_nbJeux, CONSOLES[g_console].nom, DOSSIER_GC);
}

// Nom affiché : sans l'extension
static void nomAffiche(const char *fichier, char *out, size_t n)
{
    snprintf(out, n, "%s", fichier);
    char *p = strrchr(out, '.');
    if (p) *p = 0;
}

// access() ne marche pas sur la PS4 (renvoie toujours une erreur, comme statfs en B1) : on ouvre le fichier.
static bool fichierExiste(const char *p)
{
    int fd = open(p, O_RDONLY);
    if (fd < 0) return false;
    close(fd);
    return true;
}
static bool dolphinPresent()
{
    static int connu = -1;
    if (connu < 0) {
        connu = fichierExiste("/app0/dolphin.bin");
        LOG("JEUX /app0/dolphin.bin %s (errno %d)", connu ? "present" : "ABSENT", connu ? 0 : errno);
    }
    return connu;
}

// Lance un jeu : écrit launch.txt, pose la marque « en jeu », puis passe la main à Dolphin.
// Ne revient que si la PS4 refuse.
static void lancerJeuGC(const char *fichier)
{
    mkdir("/data/DolphinPS4", 0777);
    char chemin[300];
    snprintf(chemin, sizeof chemin, "%s/%s", DOSSIER_GC, fichier);
    FILE *f = fopen(LAUNCH_TXT, "w");
    if (!f) { LOG("JEUX impossible d'ecrire %s", LAUNCH_TXT); return; }
    fprintf(f, "%s\n", chemin);
    fclose(f);
    poserMarque(fichier);
    LOG("JEUX lancement de %s dans Dolphin", chemin);
    passerLaMain("/app0/dolphin.bin", ARG_DOLPHIN);
}

// Jeu d'une console libretro → son programme (/app0/nes.bin, /app0/gb.bin…), avec « rom=<chemin> ».
static void lancerJeuCoeur(const char *fichier)
{
    static char arg[320];   // doit rester valide pendant LoadExec
    snprintf(arg, sizeof arg, "rom=%s/%s", CONSOLES[g_console].dossier, fichier);
    poserMarque(fichier);
    LOG("JEUX lancement %s : %s (%s)", CONSOLES[g_console].nom, arg, CONSOLES[g_console].programme);
    passerLaMain(CONSOLES[g_console].programme, arg);
}

// La console choisie est gardée dans un fichier, pour revenir dessus après une partie.
static void chargerConsole()
{
    if (FILE *f = fopen(DOSSIER_DATA "/console.txt", "r")) {
        int c = 0; if (fscanf(f, "%d", &c) == 1 && c >= 0 && c < NB_CONSOLES) g_console = c; fclose(f);
    }
#if !AVEC_GAMECUBE
    if (g_console == 0) g_console = 1;      // pas de GameCube dans cette version
#endif
}
static void changerConsole(int sens)
{
    do g_console = (g_console + sens + NB_CONSOLES) % NB_CONSOLES; while (!AVEC_GAMECUBE && g_console == 0);
    if (FILE *f = fopen(DOSSIER_DATA "/console.txt", "w")) { fprintf(f, "%d\n", g_console); fclose(f); }
    listerJeux();
}

static void lancerJeu(const char *fichier)
{
    if (g_console == 0) lancerJeuGC(fichier); else lancerJeuCoeur(fichier);
}

// Au démarrage de l'interface :
//  - launch.txt présent = Dolphin a demandé « Redémarrer le jeu » → on relance Dolphin tout de suite ;
//  - sinon, marque « en jeu » présente = on revient d'une partie → renvoie le nom du jeu (pour l'afficher).
static bool retourDeJeu(char *jeu, size_t n)
{
    if (fichierExiste(LAUNCH_TXT) && dolphinPresent()) {
        LOG("JEUX launch.txt present au demarrage : redemarrage du jeu demande par Dolphin");
        passerLaMain("/app0/dolphin.bin", ARG_DOLPHIN);
    }
    FILE *m = fopen(MARQUE_JEU, "r");
    if (!m) return false;
    jeu[0] = 0;
    if (fgets(jeu, n, m)) { size_t l = strlen(jeu); while (l && (jeu[l - 1] == '\n' || jeu[l - 1] == '\r')) jeu[--l] = 0; }
    if (fscanf(m, "%d %ld", &g_partieConsole, &g_partieDebut) != 2) { g_partieConsole = -1; g_partieDebut = 0; }
    fclose(m);
    unlink(MARQUE_JEU);
    LOG("JEUX retour de Dolphin apres %s", jeu);
    return true;
}
