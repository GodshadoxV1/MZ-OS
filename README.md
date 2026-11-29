# MZ pour NumWorks N0120

MZ reprend la grille à trois rangées, la sélection et les couleurs du thème par défaut de STI2D-OS V2. Une double pression sur π bascule entre la grille et le carrousel MZ Play.

**Calculatrice** donne accès aux douze applications NumWorks présentes dans l’archive, dont Calculs, Grapheur, Python et Paramètres. Le centre de contrôle propose les réglages d’interface et un raccourci vers les paramètres NumWorks. **Jeux** affiche les jeux sélectionnés à l’installation. La bibliothèque contient les 80 fichiers de jeux de l’archive dans `library/games`. Les sauvegardes et les favoris utilisent les noms de stockage d’origine.

## Configuration web

Sur Windows, extrais le ZIP puis double-clique sur **Ouvrir le site MZ.bat**. Python 3 lance le serveur local et ton navigateur ouvre le portail. Garde la fenêtre du lanceur ouverte pendant l’utilisation. Sur macOS et Linux, lance **start-server.sh**, puis ouvre `http://127.0.0.1:8000/web/`. Le portail permet de parcourir les 80 jeux, de choisir un thème et d’exporter ton profil `sti2dos.py`.

## Essayer et installer

Dans l’installateur, **Fond à installer** propose le fond « Touché du bout des doigts », le **logo MZ tournant sur fond noir** et l’import d’une image `#STIMG1` au format `.py`. L’accueil conserve ses onze tuiles hexagonales. Sur la calculatrice, le centre de contrôle permet de choisir **Installation** pour l’image ou **MZ rotation** pour le logo. Désactiver les animations immobilise le logo.

1. Ouvre `Accueil-MZ.png` pour voir l’accueil testé sur ordinateur.
2. Sur Windows, extrais le ZIP **en entier**, puis double-clique sur **Ouvrir le site MZ.bat**. Dans l’onglet qui s’ouvre (Chrome ou Edge), choisis **Installation → N0120 → Ouvrir l’installateur MZ**. Sur macOS et Linux, lance **start-server.sh** puis ouvre `http://127.0.0.1:8000/web/installer.html`.
3. Vérifie **N0120** au dos de la calculatrice et **26.3.0** dans **Paramètres → À propos**. Sauvegarde tes scripts et données avant tout transfert.
4. Branche la calculatrice : elle doit afficher « La calculatrice est connectée ». Si elle est sur l’accueil MZ, appuie d’abord sur **Reset** au dos. Ferme my.numworks.com et les autres pages connectées à la calculatrice.
5. Clique sur **Connecter la calculatrice**, choisis-la dans la fenêtre du navigateur, coche les jeux et applications voulus, choisis ton fond, puis clique sur **Installer MZ avec ma sélection** (ou **Installer MZ seul**). Attends la fin du transfert avant de débrancher le câble.

L’installateur du navigateur parle à la calculatrice par WebUSB et prépare les jeux dans la page (GNU ld en WebAssembly) : il n’a besoin ni de libusb, ni de dfu-util, ni de GNU Arm. L’ancien installateur Python (`userland/installer/server.py`) reste disponible ; il demande Python 3, PyUSB, libusb, dfu-util et GNU Arm Embedded pour les jeux.

L’espace des apps de MZ fait 2,31 Mo par emplacement : les plus gros jeux (FNAF World, GTA, Happy Wheels, Super Mario 64) n’y rentrent pas.

Les fichiers pour les deux emplacements se trouvent dans `userland/firmware/n0120`. La base Epsilon de l’archive correspond à la révision `ea4d93bac83ccdf2ab7bc562e994408f3be11d60`, avec la version de compilation ciblée 26.3.0. Les essais sur ordinateur vérifient la navigation. Le fonctionnement complet sur une N0120 physique reste à confirmer.

## Sources

Les écrans de la grille sont dans `firmware/v2/src`. Le carrousel et le thème sont dans `firmware/sti2d-play-source-v1/launcher/src/sti2d.c`. Les conditions de l’archive et des composants tiers sont conservées dans les sources. Voir `BUILD.md` pour la reconstruction.
