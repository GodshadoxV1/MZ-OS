# Reconstruire MZ

Depuis la racine de MZ-OS, utilise le SDK Epsilon (GNU Make, GNU Arm Embedded, outils de compilation hôte, FreeType et libpng), Bash et Python avec les dépendances indiquées dans le SDK. Sous Windows, utilise MSYS2. Le script prépare les dossiers nécessaires à partir des sources du lanceur, puis compile les deux emplacements.

```sh
APP_VERSION=26.3.0 JOBS=4 bash userland/build.sh n0120
```

Les résultats sont `userland/firmware/n0120/mz.A.dfu`, `mz.B.dfu` et leurs fichiers ELF pour le placement des jeux. La commande de compilation ne transfère rien par USB.

`APP_VERSION` n’est que la version qu’un seul champ de l’en-tête du userland déclare au noyau ; le code est identique pour tout 26.x. Inutile de recompiler par version : l’installateur inscrit la version lue sur la calculatrice (26.3.0, 26.4.0 ou 26.4.1) dans ce champ au moment de l’écriture (`stampVersion` / `wallpaper.stamp_version`). Pour ajouter une version, mets-la dans `versions` (généré dans `kit.json` par `make_web_kit.py`) et dans `SUPPORTED_VERSIONS` (`userland/installer/mzos_install.py`).

Après chaque compilation, régénère le kit de l’installateur du navigateur (adresses des emplacements, environnement EADK des jeux), puis vérifie-le sur une N0120 simulée (Node.js et Playwright) :

```sh
make web-kit
make web-install-test
```

Le test de navigation sur hôte Linux utilise GCC ou Clang avec les contrôles mémoire et les en-têtes EADK fournis.

```sh
make -C firmware/v2 test-userland NWLINK=true EADK_INC=-I../../userland/epsilon-src/epsilon/eadk/include/eadk
```

## Simulateur dans le navigateur

`simulateur/MZ-Simulateur.html` (non publié : le dossier est ignoré par git) est le userland compilé en WebAssembly, en une seule page. Pour le reconstruire après une modification (Emscripten, à la version de `userland/epsilon-src/.emsdk-version`, est installé au premier lancement dans `~/.cache/mz-emsdk`, ou pris dans `EMSDK`) :

```sh
bash userland/build_simulator.sh
```
