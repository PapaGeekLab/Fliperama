// Fliperama — Copyright (C) 2026 PapaGeekLab
//
// This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
// Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
// option) any later version. This program is distributed in the hope that it will be useful, but WITHOUT ANY
// WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License (file LICENSE) for more details.
//
// Programme principal : écran de démarrage, « Qui joue ? », choix de la console, écran des jeux.
// Les réglages de la version compilée sont dans config.h.

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#include <orbis/libkernel.h>
#include <orbis/Sysmodule.h>
#include "sysservice.h"

#include "config.h"
#include "netlog.h"
#include "gfx.h"
#include "relais.h"
#include "jeux.h"
#include "base.h"
#include "profils.h"
#include "consoles_d3.h"
#include "navigateur_d4.h"
#if AVEC_TESTS
#include "pages_test.h"
#endif

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *retour = chercherArg(argc, argv, "retour=");   // revient-on du programme relais ?
    netlogInit(retour ? "a" : "w");
    mkdir(DOSSIER_DATA "/roms", 0777);          // les dossiers où l'on dépose ses propres jeux (par FTP)
    for (const Console &c : CONSOLES) mkdir(c.dossier, 0777);
    LOG("%s demarre", NOM_APPLI);

    if (!videoInit() || !fontInit() || !padInit()) {
        LOG("Echec de l'initialisation, arret");
        for (;;) sceKernelUsleep(1000000);
    }
    LOG("Ecran, police et manette OK");
    moteurInit();                   // D1 : 4 fils de dessin
    sonInit();                      // D1 : sons d'interface

    // Sans cet appel, l'image de démarrage de la PS4 (pic1) reste affichée par-dessus l'app.
    int hs = sceSystemServiceHideSplashScreen();
    LOG("Ecran de demarrage masque (code %x)", hs);

    journaliserArgs("interface", argc, argv);
    if (retour) LOG("=== RETOUR DU RELAIS : %s ===", retour);
    char jeuQuitte[200] = "";
    bool retourJeu = retourDeJeu(jeuQuitte, sizeof jeuQuitte);
    // D2 : au vrai démarrage (pas au retour d’un jeu), animation puis « Qui joue ? »
    int numImage = 0;
    chargerProfils();
    chargerConsole();
    // Un vrai retour de jeu (NES, Game Boy…) arrive toujours avec « retour=<console> ». Une marque sans cet argument = partie
    // quittée par le menu PS (appli fermée) : c'est donc un vrai démarrage, avec l'intro.
    if (retourJeu && !retour && g_console != 0) { LOG("JEUX marque de jeu sans retour : appli fermee pendant la partie"); retourJeu = false; }
    if (retourJeu && g_nbProfils > 0 && g_partieConsole >= 0) ajouterPartie(g_profil, g_partieConsole, jeuQuitte, g_partieDebut);   // D5 : temps de jeu
    if (!retour && !retourJeu && g_nbProfils > 0) {
        animationDemarrage(numImage);
        do ecranProfils(numImage); while (carrouselConsoles(numImage) < 0);   // Rond dans le carrousel = changer de joueur
    }
    appliquerAmbiance(g_profil);    // D7 : au retour d'un jeu aussi (musique, sons, thème du profil)
    listerJeux();
    char msgJeux[256];
    if (retour && strncmp(retour, "b7", 2) == 0) { snprintf(msgJeux, sizeof msgJeux, "Test B7 : %s", retour + 3); LOG("B7 resultat : %s", retour); }
    else if (retourJeu) snprintf(msgJeux, sizeof msgJeux, "Retour du jeu : %s", jeuQuitte);
#if AVEC_GAMECUBE
    else if (!dolphinPresent()) snprintf(msgJeux, sizeof msgJeux, "Dolphin absent de ce paquet (/app0/dolphin.bin)");
#endif
    else msgJeux[0] = 0;

    for (int frame = numImage + 1;;) {
        // D4 : écran des jeux (carrousel, liste ou boîte 3D)
        int r = navigateurJeux(frame, msgJeux, jeuQuitte);
        msgJeux[0] = 0; jeuQuitte[0] = 0;
        if (r == 0) { while (carrouselConsoles(frame) < 0) ecranProfils(frame); listerJeux(); }
#if AVEC_TESTS
        else { pagesTest(frame, retour); listerJeux(); }
#endif
    }
}
