# Building Panic DX

**ビルパニック** (*Biru Panikku*) — boxed release: **ドカちゃんのビルパニック** (*Doka-chan no Biru Panikku*)

An unofficial, free, enhanced edition of **Building Panic** (2001), a Japanese freeware game by
**D-Yama** (Yamada No Ana Project): an arcade game mixing platform action and Othello, where you
cover the windows of a building faster than the rival workers.

*Version française plus bas.*

<p align="center"><img src="docs/images/partie_1.gif" width="640" alt="Building Panic DX gameplay"></p>

<p align="center">
<img src="docs/images/carreau.gif" width="400" alt="Covering a window">
<img src="docs/images/saut_ennemi.gif" width="400" alt="Jumping on a rival worker">
</p>

<p align="center">
<img src="docs/images/menu.png" width="400" alt="Main menu">
<img src="docs/images/versus.png" width="400" alt="Versus mode">
</p>
<p align="center">
<img src="docs/images/choix_joueur.png" width="400" alt="Player select">
<img src="docs/images/en_ligne.png" width="400" alt="Online play">
</p>

---

## What is it, technically?

Building Panic DX is a **partial decompilation and enhanced port** of the original Windows game
(`BPANIC.EXE`, 2001):

- most of the game (players, enemies, levels, screens, menus, input, sound, display) has been
  rewritten in C from the original machine code, and new features were added on top;
- the original executable is still embedded in `BuildingPanicDX.exe`: the new code loads it,
  replaces the rewritten functions, and still calls about 300 original functions directly.
  The original graphics, sounds and music are used as they are.

So it is **not** a full decompilation (yet): it only runs on Windows (x86), see *Linux / macOS*
below.

## Features

- **Playable again on today's PCs**: on Windows 10 / 11, the original game runs at a very low
  frame rate, with choppy animations, and is unplayable. No DirectX 7 or MIDI setup needed; one
  single `.exe`, nothing to install.
- **Smooth, locked 60 fps.**
- **PlayStation and Xbox controllers**: PS5 DualSense, PS4 DualShock 4 and Xbox, in USB or
  Bluetooth, with vibration, PlayStation light bar (and PS5 player lights), and on-screen
  button icons.
  **PS5 DualSense controllers are recommended**: this is the setup that was most worked on and
  tested.
- **Online multiplayer** for 2 players on 2 PCs, over the Internet or a local network (LAN), in
  Adventure (co-op) or Versus.
- **New VERSUS mode**: player against player, first to win 3 rounds.
- **Modernized interface and menus**: Adventure, Versus, Online, Leaderboard, Options (display,
  sound, controls), separate music and sound volumes.
- **Full French translation** (English / French).
- **Pause menu** with *Resume* and *Quit*: go back to the title screen without closing the game.
- Faithful to the original: same levels, enemies, rules and difficulty (see
  [DIFFERENCES.md](DIFFERENCES.md)), with many bug fixes and some balancing.

## Download and play

Download `BuildingPanicDX.exe` from **<https://n0sperad.itch.io/building-panic-dx>** or from the
**Releases** page of this repository (the only official sources), and double-click it. **No need to compile anything or to download the original game:**
the released exe already contains everything (the original game is freeware and may be
redistributed). Building from source (below) is only for developers. The player documentation (English / Français / Español) is in
[docs/README.txt](docs/README.txt).

The original 2001 game is preserved on the Internet Archive:
<https://archive.org/details/Building_Panic>

## Linux / macOS

There is no native version: about 300 original functions are still 32-bit x86 Windows code, and
some parts use Windows APIs (sound, MIDI music, controllers, UPnP for online play).
The game may run with **Wine / Proton** (Linux, Steam Deck) or CrossOver (macOS); this has not
been tested yet — feedback is welcome. A native port would first require finishing the
decompilation.

## Building

Requirements (Linux, WSL or MSYS2):

- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (i686 target)
- SDL2 MinGW development files (`SDL2-devel-2.x-mingw`, from
  [SDL releases](https://github.com/libsdl-org/SDL/releases))
- python3 (and `numpy`, `opencv-python`, `pillow` only to rebuild the logo)
- the original game files in `original/`: `BPANIC.EXE` and `BPBGM01.MID` … `BPBGM07.MID`
  (from the original freeware archive, see [original/README.txt](original/README.txt))

```sh
LLVM_MINGW=/path/to/llvm-mingw SDL2_MINGW=/path/to/SDL2-2.x/i686-w64-mingw32 ./build.sh
```

The result is `build/BuildingPanicDX.exe`. `./build.sh test` makes a developer build (replay and
test tools, log next to the exe). The menu logo can be rebuilt from `assets/logo_dx_source.png`
with `python3 tools/logo_dx.py`.

Repository layout: `src/` source code (comments in French), `assets/` logo source,
`tools/` logo converter, `docs/` player README, `original/` where the original files go
(not included).

## Credits and rights

**Building Panic** (ビルパニック) © 2001 D-Yama (だーやま), Yamada No Ana Project. All rights to the
original game (graphics, music, sounds, design) belong to its author.

The original help file states, word for word:

> 本プログラムは、フリーウェアです。
> 本プログラムの著作権は、Ｄ－Ｙａｍａ（だーやま）にあります。
> 本プログラムの二次配布・転載は自由です。

*"This program is freeware. The copyright of this program belongs to D-Yama. Redistribution and
reposting of this program are free."*

Building Panic DX is an unofficial fan edition, distributed for free in the same spirit, never
for sale. It will be taken down at the author's request.

- 2026 DX Edition by **NOSPERAD**.
- Developed with the assistance of **Claude Opus 5.5 (Anthropic)**.
- DX logo made with **Google Gemini (Nano Banana 3)**.

The new source code in this repository is released under the license in [LICENSE](LICENSE).
This license does **not** cover the original game (`BPANIC.EXE`, its graphics, sounds and
music), which remains the property of its author.

---

## Version française

**Building Panic DX** est une version améliorée, non officielle et gratuite de **Building Panic**
(2001), jeu japonais gratuit de **D-Yama** (Yamada No Ana Project).

**Techniquement**, c'est une **décompilation partielle et un portage amélioré** : la plus grande
partie du jeu a été réécrite en C à partir du code machine d'origine, avec de nouvelles
fonctions ; l'exe d'origine est encore embarqué dans `BuildingPanicDX.exe`, qui appelle encore
environ 300 de ses fonctions, et ses images, sons et musiques sont utilisés tels quels.

**Principales améliorations :**

- **De nouveau jouable sur les PC actuels** : sur Windows 10 / 11, le jeu d'origine tourne à
  très peu d'images par seconde, avec des animations saccadées, et il est injouable ; ni
  DirectX 7 ni réglage MIDI ; un seul `.exe`, rien à installer.
- **60 images/s fixes et fluides.**
- **Manettes PlayStation et Xbox** : PS5 DualSense, PS4 DualShock 4 et Xbox, en USB ou en
  Bluetooth, avec vibrations, barre lumineuse PlayStation (et voyants PS5), et icônes des
  boutons à l'écran.
- **Multijoueur en ligne** à 2 sur 2 PC, par Internet ou en réseau local (LAN), en Aventure
  (coopération) ou en Versus.
- **Nouveau mode VERSUS** : joueur contre joueur, le premier à 3 manches gagne.
- **Interface et menus modernisés** : Aventure, Versus, En ligne, Classement, Options
  (affichage, son, commandes), volumes séparés pour la musique et les sons.
- **Traduction complète en français** (français / anglais).
- **Menu pause** avec *Reprendre* et *Quitter* : retour à l'écran titre sans fermer le jeu.
- Fidèle à l'original : mêmes niveaux, ennemis, règles et difficulté, avec de nombreuses
  corrections de bugs et quelques équilibrages.

- **Jouer :** télécharger `BuildingPanicDX.exe` sur <https://n0sperad.itch.io/building-panic-dx> ou
  dans la page **Releases** de ce dépôt (seules sources officielles). Mode d'emploi complet (anglais, français, espagnol) :
  [docs/README.txt](docs/README.txt). Manettes **PS5 DualSense conseillées**.
- **Différences avec l'original :** [DIFFERENCES.md](DIFFERENCES.md).
- **Linux / Mac :** pas de version native ; le jeu fonctionnera peut-être avec Wine / Proton
  (non testé).
- **Compiler :** voir *Building* ci-dessus (il faut fournir `BPANIC.EXE` et les 7 musiques
  d'origine dans `original/`).
- **Droits :** jeu d'origine © 2001 D-Yama, freeware dont la redistribution est libre (texte
  d'origine ci-dessus). Édition non officielle, gratuite, retirée à la demande de l'auteur.
  Édition DX 2026 par NOSPERAD, réalisée avec l'aide de Claude Opus 5.5 (Anthropic) ;
  logo DX réalisé avec Google Gemini (Nano Banana 3).
