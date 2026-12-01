<div align="center">

# MZ OS

**Un système d’accueil complet pour la calculatrice NumWorks N0120**

Grille d’apps, carrousel de jeux, fonds animés, LED RGB et installateur 100 % navigateur.

![Epsilon](https://img.shields.io/badge/Epsilon-26.3.0%20%7C%2026.4.0%20%7C%2026.4.1-ffa42b)
![Modèle](https://img.shields.io/badge/calculatrice-N0120-222)
![Jeux](https://img.shields.io/badge/jeux-80-4caf50)
![Installation](https://img.shields.io/badge/installation-WebUSB-1e88e5)

<img src="Accueil-MZ.png" alt="Accueil de MZ OS" width="420">

</div>

---

## ✨ Fonctionnalités

| | |
|---|---|
| 🏠 **Accueil MZ** | Grille hexagonale à onze tuiles, thème STI2D-OS V2, centre de contrôle intégré |
| 🧮 **Calculatrice** | Les douze apps NumWorks d’origine (Calculs, Grapheur, Python, Paramètres…) |
| 🎮 **MZ Play** | 80 jeux, favoris, carrousel par double appui sur **π**, lanceur style terminal |
| 🖼️ **Fonds animés** | Mains MZ, Chess, logo MZ tournant ou ta propre image `#STIMG1` |
| 💡 **LED (NUMLED)** | Effets pour la LED RGB qui persistent dans toutes les apps, plus deux mini-jeux |
| 🌐 **Installateur web** | WebUSB + GNU ld en WebAssembly : aucun outil à installer, juste Chrome ou Edge |

## 🚀 Installation rapide

1. Télécharge le dépôt (**Code → Download ZIP**) et extrais-le **en entier**.
2. Windows : double-clique sur **Ouvrir le site MZ.bat**. macOS / Linux : `./start-server.sh` puis ouvre <http://127.0.0.1:8000/web/installer.html>.
3. Branche ta N0120 (Epsilon 26.3.0, 26.4.0 ou 26.4.1), clique sur **Connecter la calculatrice**, choisis tes jeux et ton fond, puis **Installer MZ**.

> ⚠️ Sauvegarde tes scripts avant l’installation. Le fonctionnement sur N0120 physique reste à confirmer.

Le détail de chaque étape est plus bas.

## 📑 Sommaire

- [Configuration web](#configuration-web)
- [Essayer et installer](#essayer-et-installer)
- [MZ Play en terminal](#mz-play-en-terminal)
- [LED (NUMLED)](#led-numled)
- [Versions d’Epsilon gérées](#versions-depsilon-gérées-2630-2640-2641)
- [Simulateur](#simulateur-pour-les-tests)
- [Sources](#sources)

## 📖 À propos

MZ reprend la grille à trois rangées, la sélection et les couleurs du thème par défaut de STI2D-OS V2. Une double pression sur π bascule entre la grille et le carrousel MZ Play.

**Calculatrice** donne accès aux douze applications NumWorks présentes dans l’archive, dont Calculs, Grapheur, Python et Paramètres. Le centre de contrôle propose les réglages d’interface et un raccourci vers les paramètres NumWorks. **Jeux** affiche les jeux sélectionnés à l’installation. La bibliothèque contient les 80 fichiers de jeux de l’archive dans `library/games`. Les sauvegardes et les favoris utilisent les noms de stockage d’origine.

## Configuration web

Sur Windows, extrais le ZIP puis double-clique sur **Ouvrir le site MZ.bat**. Python 3 lance le serveur local et ton navigateur ouvre le portail. Garde la fenêtre du lanceur ouverte pendant l’utilisation. Sur macOS et Linux, lance **start-server.sh**, puis ouvre `http://127.0.0.1:8000/web/`. Le portail permet de parcourir les 80 jeux, de choisir un thème et d’exporter ton profil `sti2dos.py`.

## Essayer et installer

Dans l’installateur, **Fond à installer** propose **Mains MZ** (par défaut : deux mains et le logo MZ lumineux qui tourne entre elles), **Chess** (les mêmes mains et un pion qui tourne, d’après la vidéo `firmware/v2/assets/chess.mp4`), le fond « Touché du bout des doigts », le **logo MZ tournant sur fond noir** et l’import d’une image `#STIMG1` au format `.py`. L’accueil conserve ses onze tuiles hexagonales. Sur la calculatrice, le centre de contrôle (**Fond d’écran**) permet de choisir **Mains MZ**, **Chess**, **Installation** pour l’image ou **MZ rotation** pour le logo ; les fonds Uni, Dégradé, Image (Galerie) et les styles animés ont été retirés. Désactiver les animations immobilise le fond. Pour changer la vidéo : `python3 userland/tools/make_chess_wallpaper.py ma-video.mp4`, puis recompiler MZ.

1. Ouvre `Accueil-MZ.png` pour voir l’accueil testé sur ordinateur.
2. Sur Windows, extrais le ZIP **en entier**, puis double-clique sur **Ouvrir le site MZ.bat**. Dans l’onglet qui s’ouvre (Chrome ou Edge), choisis **Installation → N0120 → Ouvrir l’installateur MZ**. Sur macOS et Linux, lance **start-server.sh** puis ouvre `http://127.0.0.1:8000/web/installer.html`.
3. Vérifie **N0120** au dos de la calculatrice et une version **Epsilon gérée** (26.3.0, 26.4.0 ou 26.4.1) dans **Paramètres → À propos**. Sauvegarde tes scripts et données avant tout transfert.
4. Branche la calculatrice : elle doit afficher « La calculatrice est connectée ». Si elle est sur l’accueil MZ, appuie d’abord sur **Reset** au dos. Ferme my.numworks.com et les autres pages connectées à la calculatrice.
5. Clique sur **Connecter la calculatrice** et choisis-la dans la fenêtre du navigateur.
6. Coche tes jeux, dans un onglet ou les deux (ils s’installent ensemble) :
   - **Jeux dans le menu** : chaque jeu coché s’installe à part ; il apparaît dans les onglets **Jeux** et **Favoris** (Shift sur un jeu) de l’accueil MZ et dans le carrousel MZ Play (double π).
   - **Pack MZ Play (option)** : une app MZ Play qui regroupe les jeux cochés derrière son lanceur (35 jeux au choix). Ces jeux et leurs favoris restent dans l’app.
7. Choisis ton fond, puis clique sur **Installer MZ**. Laisse tout décoché pour installer MZ seul. Attends la fin du transfert avant de débrancher le câble.

L’installateur du navigateur parle à la calculatrice par WebUSB et prépare les jeux dans la page (GNU ld en WebAssembly) : il n’a besoin ni de libusb, ni de dfu-util, ni de GNU Arm. L’ancien installateur Python (`userland/installer/server.py`) reste disponible ; il demande Python 3, PyUSB, libusb, dfu-util et GNU Arm Embedded pour les jeux.

MZ Play, l’app pack, réunit un lanceur et les jeux cochés. Ses jeux viennent du kit compilé de l’installateur STI2D-OS V2 (`userland/tools/make_play_kit.py`) ; son lanceur est compilé depuis les sources de ce dépôt (`userland/tools/build_play_base.py`), et la mention GPLv3 de NumPlay reste dans ses Paramètres (ligne Credits).

L’espace des apps de MZ fait 2,31 Mo par emplacement : les plus gros jeux (FNAF World, GTA, Happy Wheels, Super Mario 64) n’y rentrent pas.

Les fichiers pour les deux emplacements se trouvent dans `userland/firmware/n0120`. La base Epsilon de l’archive correspond à la révision `ea4d93bac83ccdf2ab7bc562e994408f3be11d60`, avec la version de compilation ciblée 26.3.0. Les essais sur ordinateur vérifient la navigation. Le fonctionnement complet sur une N0120 physique reste à confirmer.

## MZ Play en terminal

L’app **MZ Play** (le pack, ouvert depuis les apps) et le double appui sur **π** depuis l’accueil MZ ouvrent le même écran de choix des jeux : un terminal blanc sur noir. Chaque jeu y est un fichier (`tetris.exe`), le jeu choisi a une barre blanche, et le panneau **CIBLE** montre son initiale, son nom, sa description et un PID. En bas, l’invite `root@mzplay:~# ./tetris.exe` a un curseur qui clignote. L’écran s’ouvre sur une courte pluie de code. Avec **OK**, la commande `sudo` s’écrit toute seule, suivie du mot de passe, d’une barre « contournement du pare-feu » et de « ACCES AUTORISE », puis le jeu se lance.

Touches : ▲ ▼ choisissent un jeu, ◀ ▶ changent de page, **OK** le lance, **Shift** le met en favori, **Boîte à outils** ouvre les cartes de MZ Play (Matrices IA, Jeux, Favoris, Paramètres ; et Calculatrice depuis MZ). **Back** ou **Home** ramènent à l’accueil MZ. Le double π de MZ montre aussi les jeux installés seuls. Un jeu du pack choisi depuis MZ démarre directement : MZ l’écrit dans `mzplay.py` (`G="id"`), et l’app le lance au démarrage, une seule fois. Le style vient de [HACKER-OS](https://github.com/derim00/hacker-os) de derim00 (CC BY-NC-SA 4.0), redessiné en blanc et seulement pour choisir les jeux (`launcher/src/hacker.c`).

## LED (NUMLED)

Sur l’accueil MZ, la tuile **LED** ouvre l’app de [NUMLED](https://github.com/derim00/numled) par derim00 : des effets pour la LED RGB de la calculatrice (menu lumineux, couleur fixe, arc-en-ciel, respiration, gyrophare, feu, disco, Morse, éteinte ; **+** et **−** pour la luminosité) et deux jeux, **Simon** et **Réflexes**. L’effet choisi continue dans toutes les apps et sur l’accueil MZ. NUMLED est sous licence [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/) (usage non commercial, même licence pour ses modifications) : voir `userland/epsilon-src/epsilon/apps/led/LICENSE-NUMLED`.

## Versions d’Epsilon gérées (26.3.0, 26.4.0, 26.4.1)

MZ s’installe sur une N0120 en **Epsilon 26.3.0, 26.4.0 ou 26.4.1**. Le noyau officiel ne démarre un userland que si la version qu’il annonce est la sienne (`userland_header.cpp`, `m_expectedSoftwareVersion`). Or l’interface entre le noyau et le userland (le trampoline, les appels système, le découpage de la flash) est fixée par le bootloader, pas par le numéro de version : le code de MZ est le **même binaire** pour tout 26.x. Seuls ces 8 octets changent.

L’installateur lit la version officielle de la calculatrice et **inscrit** cette version dans l’en-tête de MZ avant de l’écrire (`web/assets/js/installer.js` `stampVersion`, `userland/installer/wallpaper.py` `stamp_version`). Le résultat est, octet pour octet, celui qu’on obtiendrait en recompilant avec `APP_VERSION=<la version>` (vérifié par un test). Pour gérer une version de plus, il suffit de l’ajouter à la liste `versions` (générée dans `kit.json`) et à `SUPPORTED_VERSIONS` ; aucune recompilation n’est nécessaire tant que NumWorks ne change pas cette interface noyau/userland. **Non testé sur une 26.4.0/26.4.1 physique** : la compatibilité repose sur la stabilité de cette interface entre 26.3 et 26.4.

## Simulateur (pour les tests)

`make -C userland/epsilon-src/epsilon PLATFORM=linux epsilon.bin` (après `python3 userland/prepare_sources.py`) compile MZ dans le simulateur d’Epsilon, avec le même code que sur la calculatrice. La mémoire flash et le système de fichiers sont placés aux adresses de la N0120. `MZ_SIM_APPS` charge une image d’apps (comme l’installateur l’écrit), `MZ_SIM_FILES` des fichiers (`nom<TAB>contenu`), et `MZ_SIM_SCRIPT` lance un script de touches et de captures (`wait 500`, `key ok`, `shot a.ppm`, `quit`), qui commence 1,5 s après le démarrage : `xvfb-run -a output/release/linux/epsilon.bin --language fr`. Les apps installées (code ARM) ne s’y lancent pas ; `tests/test_play_pack.py` fait tourner l’app MZ Play dans l’émulateur ARM.

## Sources

Les écrans de la grille sont dans `firmware/v2/src`. Le carrousel et le thème sont dans `firmware/sti2d-play-source-v1/launcher/src/sti2d.c`. Les conditions de l’archive et des composants tiers sont conservées dans les sources. Voir `BUILD.md` pour la reconstruction.
