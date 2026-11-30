# MZ pour NumWorks N0120

MZ reprend la grille à trois rangées, la sélection et les couleurs du thème par défaut de STI2D-OS V2. Une double pression sur π bascule entre la grille et le carrousel MZ Play.

**Calculatrice** donne accès aux douze applications NumWorks présentes dans l’archive, dont Calculs, Grapheur, Python et Paramètres. Le centre de contrôle propose les réglages d’interface et un raccourci vers les paramètres NumWorks. **Jeux** affiche les jeux sélectionnés à l’installation. La bibliothèque contient les 80 fichiers de jeux de l’archive dans `library/games`. Les sauvegardes et les favoris utilisent les noms de stockage d’origine.

## Configuration web

Sur Windows, extrais le ZIP puis double-clique sur **Ouvrir le site MZ.bat**. Python 3 lance le serveur local et ton navigateur ouvre le portail. Garde la fenêtre du lanceur ouverte pendant l’utilisation. Sur macOS et Linux, lance **start-server.sh**, puis ouvre `http://127.0.0.1:8000/web/`. Le portail permet de parcourir les 80 jeux, de choisir un thème et d’exporter ton profil `sti2dos.py`.

## Essayer et installer

Dans l’installateur, **Fond à installer** propose **Mains MZ** (par défaut : deux mains et le logo MZ lumineux qui tourne entre elles), **Chess** (les mêmes mains et un pion qui tourne, d’après la vidéo `firmware/v2/assets/chess.mp4`), le fond « Touché du bout des doigts », le **logo MZ tournant sur fond noir** et l’import d’une image `#STIMG1` au format `.py`. L’accueil conserve ses onze tuiles hexagonales. Sur la calculatrice, le centre de contrôle (**Fond d’écran**) permet de choisir **Mains MZ**, **Chess**, **Installation** pour l’image ou **MZ rotation** pour le logo ; les fonds Uni, Dégradé, Image (Galerie) et les styles animés ont été retirés. Désactiver les animations immobilise le fond. Pour changer la vidéo : `python3 userland/tools/make_chess_wallpaper.py ma-video.mp4`, puis recompiler MZ.

1. Ouvre `Accueil-MZ.png` pour voir l’accueil testé sur ordinateur.
2. Sur Windows, extrais le ZIP **en entier**, puis double-clique sur **Ouvrir le site MZ.bat**. Dans l’onglet qui s’ouvre (Chrome ou Edge), choisis **Installation → N0120 → Ouvrir l’installateur MZ**. Sur macOS et Linux, lance **start-server.sh** puis ouvre `http://127.0.0.1:8000/web/installer.html`.
3. Vérifie **N0120** au dos de la calculatrice et **26.3.0** dans **Paramètres → À propos**. Sauvegarde tes scripts et données avant tout transfert.
4. Branche la calculatrice : elle doit afficher « La calculatrice est connectée ». Si elle est sur l’accueil MZ, appuie d’abord sur **Reset** au dos. Ferme my.numworks.com et les autres pages connectées à la calculatrice.
5. Clique sur **Connecter la calculatrice** et choisis-la dans la fenêtre du navigateur.
6. Coche tes jeux, dans un onglet ou les deux (ils s’installent ensemble) :
   - **Jeux dans le menu** : chaque jeu coché s’installe à part ; il apparaît dans les onglets **Jeux** et **Favoris** (Shift sur un jeu) de l’accueil MZ et dans le carrousel MZ Play (double π).
   - **Pack MZ Play (option)** : une app MZ Play qui regroupe les jeux cochés derrière son lanceur (35 jeux au choix). Ces jeux et leurs favoris restent dans l’app.
7. Choisis ton fond, puis clique sur **Installer MZ**. Laisse tout décoché pour installer MZ seul. Attends la fin du transfert avant de débrancher le câble.

L’installateur du navigateur parle à la calculatrice par WebUSB et prépare les jeux dans la page (GNU ld en WebAssembly) : il n’a besoin ni de libusb, ni de dfu-util, ni de GNU Arm. L’ancien installateur Python (`userland/installer/server.py`) reste disponible ; il demande Python 3, PyUSB, libusb, dfu-util et GNU Arm Embedded pour les jeux.

MZ Play est STI2D-Play renommé : ses jeux viennent du kit compilé de l’installateur STI2D-OS V2 (`userland/tools/make_play_kit.py`) ; son écran de crédits et la mention GPLv3 de NumPlay sont conservés.

L’espace des apps de MZ fait 2,31 Mo par emplacement : les plus gros jeux (FNAF World, GTA, Happy Wheels, Super Mario 64) n’y rentrent pas.

Les fichiers pour les deux emplacements se trouvent dans `userland/firmware/n0120`. La base Epsilon de l’archive correspond à la révision `ea4d93bac83ccdf2ab7bc562e994408f3be11d60`, avec la version de compilation ciblée 26.3.0. Les essais sur ordinateur vérifient la navigation. Le fonctionnement complet sur une N0120 physique reste à confirmer.

## MZ Play en orbite

Un double appui sur **π** ouvre MZ Play : les jeux installés (seuls ou dans le pack MZ Play) sont des **planètes** autour d’un soleil, sur trois orbites (3, 4 et 5 jeux, puis d’autres pages). ◀ ▶ choisissent une planète, ▲ ▼ changent d’orbite, **OK** décolle vers la planète et lance le jeu, **Shift** met en favori, **2** change la vitesse, **4** envoie une comète, **5** change l’angle de vue, **Boîte à outils** ouvre les cartes de MZ Play (Calculatrice, Matrices IA, Jeux, Favoris, Paramètres). L’idée vient d’[ORBITE](https://github.com/derim00/orbite-os) de derim00 (CC BY-NC-SA 4.0), redessinée pour les seuls jeux de MZ (`launcher/src/orbit.c`).

## LED (NUMLED)

Sur l’accueil MZ, la tuile **LED** ouvre l’app de [NUMLED](https://github.com/derim00/numled) par derim00 : des effets pour la LED RGB de la calculatrice (menu lumineux, couleur fixe, arc-en-ciel, respiration, gyrophare, feu, disco, Morse, éteinte ; **+** et **−** pour la luminosité) et deux jeux, **Simon** et **Réflexes**. L’effet choisi continue dans toutes les apps et sur l’accueil MZ. NUMLED est sous licence [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/) (usage non commercial, même licence pour ses modifications) : voir `userland/epsilon-src/epsilon/apps/led/LICENSE-NUMLED`.

## Sources

Les écrans de la grille sont dans `firmware/v2/src`. Le carrousel et le thème sont dans `firmware/sti2d-play-source-v1/launcher/src/sti2d.c`. Les conditions de l’archive et des composants tiers sont conservées dans les sources. Voir `BUILD.md` pour la reconstruction.
