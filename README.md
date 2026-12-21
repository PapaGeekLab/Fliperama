# Fliperama

**Fliperama** est une interface rétro-gaming « tout-en-un » pour PS4 en homebrew : on choisit son profil, sa console, puis son jeu dans un carrousel de jaquettes, et le jeu se lance dans un émulateur intégré.

<p align="center"><img src="docs/demo.gif" alt="Démo de Fliperama : écran titre, choix du profil, choix de la console" width="640"></p>

Consoles prises en charge : **NES** (cœur FCEUmm), **Game Boy** et **Game Boy Color** (cœur Gambatte, depuis la v01.50). D'autres consoles viendront dans des mises à jour.

> 🇬🇧 *Fliperama is an all-in-one retro-gaming front-end for homebrew-enabled PS4 consoles. Pick a profile, a console, then a game from a cover carousel; it runs in a built-in emulator. Supported: NES (FCEUmm core), Game Boy and Game Boy Color (Gambatte core, since v01.50). English summary at the end.*

## ⚠️ Vos jeux, pas les nôtres

Fliperama **ne contient aucun jeu, aucun BIOS et ne télécharge aucun jeu**.
Utilisez uniquement des sauvegardes de **vos propres cartouches**. Les seules données téléchargées par l'appli sont les images de jaquettes (dépôts publics [libretro-thumbnails](https://github.com/libretro-thumbnails)).

## Ce que fait Fliperama

- Écran « Qui joue ? » avec plusieurs profils (Joueur 1, Joueur 2, Enfant…) ; favoris, jeux récents et temps de jeu par profil.
- Trois affichages des jeux : carrousel de jaquettes, liste, boîte en 3D. Recherche avec un clavier à l'écran.
- Fiche de chaque jeu (année, genre, éditeur, nombre de joueurs), d'après la base libretro-database.
- Jaquettes téléchargées une seule fois, puis gardées sur la console.
- **Mode enfant** : un profil enfant ne voit que les jeux qu'un adulte a autorisés, avec un affichage simplifié. Un **code parental** (4 boutons de la manette) protège le passage vers un profil adulte.
- **Ambiance** (bouton OPTIONS) : musique d'accueil originale, volume, sons de l'interface, 5 thèmes de couleur.

## Installation

1. Installez `Fliperama-vX.YY.pkg` avec l'installateur de paquets de votre console homebrew.
2. Lancez Fliperama une première fois : il crée les dossiers `/data/fliperama/roms/nes`, `roms/gb` et `roms/gbc`.
3. Copiez vos jeux dans le dossier de leur console, par exemple par FTP : NES en `.nes` ou `.zip`, Game Boy en `.gb` ou `.zip`, Game Boy Color en `.gbc` ou `.zip`.
4. Relancez Fliperama : vos jeux apparaissent, avec leurs jaquettes si la console est connectée à Internet.

Code parental oublié : supprimez `/data/fliperama/parental.txt` par FTP.

À savoir : les sauvegardes de partie (piles des cartouches) ne sont pas encore gardées quand on quitte un jeu. C'est prévu dans une prochaine version.

## Compiler

Sous Windows, avec :

- [OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) (variable `OO_PS4_TOOLCHAIN`, sinon `C:\OpenOrbis`) ;
- [LLVM](https://github.com/llvm/llvm-project/releases) (`C:\Program Files\LLVM`).

Placez les bibliothèques externes dans un dossier `externe` :

```powershell
git clone https://github.com/libretro/libretro-fceumm externe/libretro-fceumm
git -C externe/libretro-fceumm checkout fb919fb6fa881aaa6279b765d480220579e5c606
git clone https://github.com/libretro/gambatte-libretro externe/gambatte-libretro
git -C externe/gambatte-libretro checkout b14881d382d251c75dcf465ccc9e0f1e1bb39ca9
```

et [miniz 3.1.2](https://github.com/richgel999/miniz/releases/tag/3.1.2) (fichiers `miniz.c` et `miniz.h`) dans `externe/miniz`.

Puis :

```powershell
.\build.ps1
```

Le paquet est créé dans `build\out`.

## Signaler un problème

Un bug, une idée, une console qui manque ? Ouvrez une [issue](https://github.com/PapaGeekLab/Fliperama/issues) en décrivant la version de Fliperama, la console émulée et ce qui se passe. **Ne joignez jamais de jeu ni de lien vers un jeu.**

Le journal du projet : [papageeklab.com](https://papageeklab.com).

## Licence

Fliperama est un logiciel libre sous licence **GPL-2.0-or-later** (voir `LICENSE`). Les composants tiers et leurs licences sont listés dans `NOTICE.md`.

Fliperama n'est ni lié à Sony Interactive Entertainment ni à Nintendo, ni approuvé par eux. Les noms de consoles servent uniquement à indiquer la compatibilité.

---

## English summary

- **No games, no BIOS included or downloaded.** Only use backups of cartridges you own. Fliperama only downloads cover images from the public libretro-thumbnails repositories.
- Install the `.pkg`, launch once, then copy your games to `/data/fliperama/roms/nes` (`.nes`/`.zip`), `roms/gb` (`.gb`/`.zip`) or `roms/gbc` (`.gbc`/`.zip`).
- Features: player profiles, favourites, recents, play time, three browsing views, on-screen keyboard search, game info sheets, kid mode with parent-approved games and a 4-button parental code, original menu music and colour themes.
- Build: Windows + OpenOrbis toolchain + LLVM; put FCEUmm, Gambatte and miniz in `externe/` (see above), then run `.\build.ps1`.
- Bugs and ideas: open an [issue](https://github.com/PapaGeekLab/Fliperama/issues) (never attach or link a game).
- License: GPL-2.0-or-later. Third-party notices in `NOTICE.md`. Not affiliated with or endorsed by Sony Interactive Entertainment or Nintendo. In-game battery saves are not kept yet when you quit a game (planned).
