<div align="center">

# MZ OS

**Un nouvel accueil pour la calculatrice NumWorks N0120**

<img src="Accueil-MZ.png" alt="Accueil de MZ OS" width="420">

</div>

## Ce que fait MZ OS

- 🏠 **Accueil MZ** : une grille d'apps hexagonale et un centre de contrôle.
- 🧮 **Calculatrice** : toutes les apps NumWorks restent disponibles (Calculs, Grapheur, Python…).
- 🎮 **MZ Play** : 80 jeux, des favoris, et un accès rapide par double appui sur **π**.
- 🖼️ **Fonds animés** : Mains MZ ou Chess.
- 🐾 **Tamagotchi** : un œuf propre à chaque espèce qui éclot en axolotl, dragon (4 styles : classique, épineux, oriental, cristal) ou renard, à nourrir, laver, soigner et faire grandir ; 8 mini-jeux avec records (Gauche/droite, Attrape-fruits, Saut, Mémoire, Gobelets, Chifoumi, Réflexe, Plus ou moins) ; une interface compacte à icônes ; thème kawaii ou réaliste, couleurs dont noir, blanc et pie, filtre noir et blanc ; une boutique par rayons avec une promo du jour (chapeaux, visage, cou, décors, meubles).
- 👁️ **MZ Tools** : de faux outils de hacker (scan Wi-Fi, craqueur de mot de passe, pluie Matrix…), purement visuels.

## Installer MZ OS

**Il te faut :** une NumWorks **N0120** en Epsilon **26.3.0, 26.4.0 ou 26.4.1**, un câble USB et Chrome ou Edge.

1. Télécharge le projet (**Code → Download ZIP**) et extrais-le en entier.
2. Ouvre l'installateur :
   - **Windows** : double-clique sur **Ouvrir le site MZ.bat**.
   - **macOS / Linux** : lance `./start-server.sh`, puis ouvre <http://127.0.0.1:8000/web/installer.html>.
3. Branche la calculatrice et clique sur **Connecter la calculatrice**.
4. Coche tes jeux, choisis ton fond, puis clique sur **Installer MZ**.
5. Attends la fin du transfert avant de débrancher le câble.

> ⚠️ Sauvegarde tes scripts avant l'installation. MZ OS n'a pas encore été testé sur une vraie N0120.

## Utiliser MZ OS

| Touche | Action |
|---|---|
| Double **π** | Ouvrir MZ Play |
| ▲ ▼ ◀ ▶ | Se déplacer |
| **OK** | Lancer |
| **Shift** | Ajouter aux favoris |
| **Back** / **Home** | Revenir à l'accueil |

Si un gros jeu ne s'installe pas, c'est normal : l'espace pour les apps est limité à 2,31 Mo.

## Pour les développeurs

Les étapes de compilation sont dans [BUILD.md](BUILD.md) et le fonctionnement interne dans [docs/](docs/).

## Licence et crédits

Voir [LICENSE](LICENSE).
