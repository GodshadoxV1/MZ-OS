# MZ pour NumWorks N0120

MZ reprend le système de l’archive STI2D-OS V2. La grille d’accueil garde ses trois rangées, avec un thème turquoise et une bordure de sélection. Une double pression sur π bascule entre la grille et le carrousel MZ Classic.

**Calculatrice** donne accès aux deux applications NumWorks intégrées, Calculs et Paramètres. Le centre de contrôle conserve ses réglages d’interface et son raccourci vers les paramètres NumWorks. **Jeux** affiche les jeux sélectionnés à l’installation. La bibliothèque contient les 80 fichiers de jeux de l’archive dans `library/games`. Les sauvegardes et les favoris utilisent les noms de stockage d’origine.

## Configuration web

Ouvre [le portail MZ](https://godshadoxv1.github.io/MZ-OS/) pour parcourir les 80 jeux, choisir un thème et exporter ton profil `sti2dos.py`. Le portail conserve tes préférences et tes imports dans ce navigateur. Pour utiliser le portail hors ligne avec ses fichiers locaux, lance `python scripts/serve.py` depuis le dossier extrait et ouvre `http://localhost:8000/web/`.

## Essayer et installer

1. Ouvre `Accueil-MZ.png` pour voir l’accueil testé sur ordinateur.
2. Sur Windows, extrais le ZIP puis ouvre **Ouvrir MZ.cmd**. Dans le portail local, choisis **Installation → N0120 → Ouvrir l’installateur MZ**. Ce PC utilise le SDK du projet. Sur un autre PC, il faut Python 3, GNU Arm Embedded (GCC et binutils), dfu-util et libusb dans le PATH.
3. Vérifie **N0120** au dos de la calculatrice et **26.3.0** dans les paramètres. Sauvegarde tes scripts et données avant tout transfert. Branche la calculatrice par USB sur le logiciel officiel et ferme les autres pages connectées à la calculatrice.
4. Choisis les jeux dans l’installateur, selon la place indiquée. Snake est présélectionné au premier lancement. L’installateur écrit dans l’emplacement inactif après un clic sur **Installer MZ**. Le bouton Reset au dos permet de redémarrer sur le système officiel.

Les fichiers pour les deux emplacements se trouvent dans `userland/firmware/n0120`. La base Epsilon de l’archive correspond à la révision `ea4d93bac83ccdf2ab7bc562e994408f3be11d60`, avec la version de compilation ciblée 26.3.0. Les essais sur ordinateur vérifient la navigation. Le fonctionnement complet sur une N0120 physique reste à confirmer.

## Sources

Les écrans de la grille sont dans `firmware/v2/src`. Le carrousel et le thème sont dans `firmware/sti2d-play-source-v1/launcher/src/sti2d.c`. Les conditions de l’archive et des composants tiers sont conservées dans les sources. Voir `BUILD.md` pour la reconstruction.
