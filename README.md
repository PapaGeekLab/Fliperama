# Fliperama

**Fliperama** est une interface rétro-gaming « tout-en-un » pour PS4 en homebrew : on choisit son profil, sa console, puis son jeu dans un carrousel de jaquettes, et le jeu se lance dans un émulateur intégré.

Cette première version contient **la NES** (cœur FCEUmm). D'autres consoles viendront dans des mises à jour.

> 🇬🇧 *Fliperama is an all-in-one retro-gaming front-end for homebrew-enabled PS4 consoles. Pick a profile, a console, then a game from a cover carousel; it runs in a built-in emulator. This first release supports the NES (FCEUmm core). English summary at the end.*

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
2. Lancez Fliperama une première fois : il crée le dossier `/data/fliperama/roms/nes`.
3. Copiez vos jeux NES (`.nes` ou `.zip`) dans ce dossier, par exemple par FTP.
4. Relancez Fliperama : vos jeux apparaissent, avec leurs jaquettes si la console est connectée à Internet.

Code parental oublié : supprimez `/data/fliperama/parental.txt` par FTP.

## Compiler

Sous Windows, avec :

- [OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) (variable `OO_PS4_TOOLCHAIN`, sinon `C:\OpenOrbis`) ;
- [LLVM](https://github.com/llvm/llvm-project/releases) (`C:\Program Files\LLVM`).

Placez les bibliothèques externes dans un dossier `externe` :

```powershell
git clone https://github.com/libretro/libretro-fceumm externe/libretro-fceumm
git -C externe/libretro-fceumm checkout fb919fb6fa881aaa6279b765d480220579e5c606
```

et [miniz 3.1.2](https://github.com/richgel999/miniz/releases/tag/3.1.2) (fichiers `miniz.c` et `miniz.h`) dans `externe/miniz`.

Puis :

```powershell
.\build.ps1
```

Le paquet est créé dans `build\out`.

## Licence

Fliperama est un logiciel libre sous licence **GPL-2.0-or-later** (voir `LICENSE`). Les composants tiers et leurs licences sont listés dans `NOTICE.md`.

Fliperama n'est ni lié à Sony Interactive Entertainment ni à Nintendo, ni approuvé par eux. Les noms de consoles servent uniquement à indiquer la compatibilité.

---

## English summary

- **No games, no BIOS included or downloaded.** Only use backups of cartridges you own. Fliperama only downloads cover images from the public libretro-thumbnails repositories.
- Install the `.pkg`, launch once, then copy your `.nes`/`.zip` files to `/data/fliperama/roms/nes`.
- Features: player profiles, favourites, recents, play time, three browsing views, on-screen keyboard search, game info sheets, kid mode with parent-approved games and a 4-button parental code, original menu music and colour themes.
- Build: Windows + OpenOrbis toolchain + LLVM; put FCEUmm and miniz in `externe/` (see above), then run `.\build.ps1`.
- License: GPL-2.0-or-later. Third-party notices in `NOTICE.md`. Not affiliated with or endorsed by Sony Interactive Entertainment or Nintendo.
