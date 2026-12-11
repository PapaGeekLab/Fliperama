// D3 — Carrousel des consoles, en pixel-art devant l'image de fond (après « Qui joue ? »).
// Gauche / Droite : choisir ; X : ouvrir la liste des jeux ; Rond : changer de joueur.
// Les consoles « bientôt » sont celles dont la base de jeux est prête (hello/db) mais pas encore l'émulateur.
// Dessins faits maison (titre_pixel.h) : aucun logo officiel copié.
#pragma once
#include <dirent.h>
#include "profils.h"
#include "jeux.h"

struct CarteConsole { const char *nom; int console; uint32_t couleur; int dessin; };   // dessin : 0 NES, 1 GameCube, 2 cartouche
static const CarteConsole CARTES[] = {
    { "NES", 1, 0xD03030, 0 },              { "GAMECUBE", AVEC_GAMECUBE ? 0 : -1, 0x6A4FB8, 1 },
    { "SUPER NINTENDO", -1, 0x8C74D0, 2 },  { "NINTENDO 64", -1, 0x2E9A48, 2 },
    { "GAME BOY", -1, 0x8BAC0F, 2 },        { "GAME BOY COLOR", -1, 0x2F9BD8, 2 },
    { "GAME BOY ADVANCE", -1, 0x5A48C0, 2 },{ "MASTER SYSTEM", -1, 0xC83A3A, 2 },
    { "MEGA DRIVE", -1, 0x5A5A6A, 2 },      { "GAME GEAR", -1, 0x3E4A5A, 2 },
    { "PC ENGINE", -1, 0xE4E4EA, 2 },
};
static const int NB_CARTES = sizeof CARTES / sizeof CARTES[0];

static Image g_dessinCarte[NB_CARTES];
static TitrePixel g_nomCarte[NB_CARTES], g_tChoisis;
static int g_nbJeuxCarte[NB_CARTES];

static int compterJeux(int console)
{
    DIR *d = opendir(CONSOLES[console].dossier);
    if (!d) return 0;
    int n = 0; struct dirent *e;
    while ((e = readdir(d)))
        if (e->d_name[0] != '.' && (console == 0 ? extensionGC(e->d_name) : extensionNES(e->d_name))) n++;
    closedir(d);
    return n;
}

static void preparerCartes()
{
    static bool fait = false; if (fait) return; fait = true;
    for (int i = 0; i < NB_CARTES; i++) {
        const CarteConsole &c = CARTES[i];
        if (c.dessin == 0) spritePixel(g_dessinCarte[i], SPRITE_NES, sizeof SPRITE_NES / sizeof *SPRITE_NES, c.couleur);
        else if (c.dessin == 1) spritePixel(g_dessinCarte[i], SPRITE_GC, sizeof SPRITE_GC / sizeof *SPRITE_GC, c.couleur);
        else spritePixel(g_dessinCarte[i], SPRITE_CARTOUCHE, sizeof SPRITE_CARTOUCHE / sizeof *SPRITE_CARTOUCHE, c.couleur);
        fabriquerTitrePixel(g_nomCarte[i], c.nom, PAL_BLANC);
        g_nbJeuxCarte[i] = c.console >= 0 ? compterJeux(c.console) : 0;
    }
    fabriquerTitrePixel(g_tChoisis, "CHOISIS TA CONSOLE", PAL_OR);
    LOG("D3 cartes pretes : NES %d jeux, GameCube %d jeux", g_nbJeuxCarte[0], g_nbJeuxCarte[1]);
}

// Titre pixel centré sur cx, échelle non entière (les cartes rétrécissent)
static void titreEchelle(const TitrePixel &t, int cx, int y, float e, int op)
{
    float x0 = cx - t.largeur * e / 2;
    for (int i = 0; i < t.n; i++) {
        const Image &im = t.lettres[i];
        image(im, (int)(x0 + t.x[i] * e), y, (int)(im.w * e + 0.5f), (int)(im.h * e + 0.5f), op);
    }
}

static void dessinerCarte(int i, float dx, int op0)
{
    const CarteConsole &c = CARTES[i];
    float proche = 1.0f - fminf(fabsf(dx), 1.0f), k = 0.72f + 0.28f * proche;
    int cw = (int)(460 * k), ch = (int)(600 * k), cx = W / 2 + (int)(dx * 500), y = 560 - ch / 2, x = cx - cw / 2;
    if (x > W || x + cw < 0) return;
    bool dispo = c.console >= 0;
    int op = (int)(op0 * (0.55f + 0.45f * proche));
    rect(x + 14, y + 16, cw, ch, 0x000000, op * 90 / 256);                        // ombre
    if (proche > 0.5f) {                                                            // cadre blanc de la sélection
        int a = (int)(op * (proche - 0.5f) * 2);
        rect(x - 6, y - 6, cw + 12, 6, 0xFFFFFF, a); rect(x - 6, y + ch, cw + 12, 6, 0xFFFFFF, a);
        rect(x - 6, y, 6, ch, 0xFFFFFF, a);          rect(x + cw, y, 6, ch, 0xFFFFFF, a);
    }
    rect(x, y, cw, ch, assombrir(c.couleur, 30), op * 225 / 256);
    rect(x, y, cw, (int)(14 * k), c.couleur, op);                                   // bandeau de couleur en haut
    // dessin de la console
    const Image &im = g_dessinCarte[i];
    float e = fminf(330.0f * k / im.w, 250.0f * k / im.h);
    int sw = (int)(im.w * e), sh = (int)(im.h * e);
    image(im, cx - sw / 2, y + (int)(60 * k) + ((int)(260 * k) - sh) / 2, sw, sh, dispo ? op : op / 2);
    // nom en lettres pixel
    const TitrePixel &t = g_nomCarte[i];
    float en = fminf(5.0f * k, (cw - 50.0f) / t.largeur);
    titreEchelle(t, cx, y + (int)(400 * k), en, dispo ? op : op * 2 / 3);
    if (proche > 0.5f) {
        char s[48];
        if (dispo) snprintf(s, sizeof s, "%d jeu%s", g_nbJeuxCarte[i], g_nbJeuxCarte[i] > 1 ? "x" : "");
        else snprintf(s, sizeof s, "bientôt");
        int a = (int)(op * (proche - 0.5f) * 2);
        texte(g_pMoyen, s, cx - largeurTexte(g_pMoyen, s) / 2, y + (int)(540 * k), dispo ? 0xFFFFFF : 0xFFC070, a);
    }
}

// Renvoie la console choisie (indice dans CONSOLES), ou -1 si Rond (changer de joueur).
static int carrouselConsoles(int &frame)
{
    policesInterface();
    chargerChateau();
    preparerCartes();
    int sel = 0;
    for (int i = 0; i < NB_CARTES; i++) if (CARTES[i].console == g_console) sel = i;
    float pos = sel;
    uint32_t prev = 0xFFFFFFFF;
    int sortie = -1, choix = -1, message = 0;
    jouer(g_sonPage);
    for (int f = 0;; f++) {
        OrbisPadData pd; scePadReadState(g_pad, &pd);
        uint32_t appui = pd.buttons & ~prev; prev = pd.buttons;
        if (sortie < 0) {
            if ((appui & ORBIS_PAD_BUTTON_RIGHT) && sel < NB_CARTES - 1) { sel++; jouer(g_sonDeplacer); }
            if ((appui & ORBIS_PAD_BUTTON_LEFT) && sel > 0) { sel--; jouer(g_sonDeplacer); }
            if (appui & ORBIS_PAD_BUTTON_CROSS) {
                if (CARTES[sel].console >= 0) { jouer(g_sonValider); choix = CARTES[sel].console; sortie = f; }
                else { jouer(g_sonRetour); message = 120; }
            }
            if (appui & ORBIS_PAD_BUTTON_CIRCLE) { jouer(g_sonRetour); choix = -1; sortie = f; }
        }
        pos += (sel - pos) * 0.2f;
        float entree = lisse(f / 20.0f);
        int op = (int)(256 * entree);

        fondChateau(150);
        titre(g_tChoisis, 70, 5, 1000, -1, op);
        // des cartes les plus éloignées aux plus proches : la sélection passe devant
        for (int d = 4; d >= 0; d--)
            for (int i = 0; i < NB_CARTES; i++) {
                float dx = i - pos;
                if ((int)(fabsf(dx) + 0.5f) == d) dessinerCarte(i, dx, op);
            }
        if (message > 0) {
            message--;
            texteCentre(g_pMoyen, "Cette console arrive bientôt !", H - 120, 0xFFC070, message > 20 ? 256 : message * 12);
        }
        texteCentre(g_pPetit, "Gauche / Droite : choisir   —   X : jouer   —   Rond : changer de joueur", H - 50, 0xB8C0E0, op);
        if (sortie >= 0) rect(0, 0, W, H, 0x000000, (int)(256 * lisse((f - sortie) / 15.0f)));
        presenter(++frame);
        if (sortie >= 0 && f - sortie >= 15) {
            if (choix >= 0) {
                g_console = choix;
                if (FILE *fc = fopen(DOSSIER_DATA "/console.txt", "w")) { fprintf(fc, "%d\n", g_console); fclose(fc); }
                LOG("D3 console choisie : %s", CONSOLES[g_console].nom);
            }
            return choix;
        }
    }
}
