# Reconstruire MZ

Depuis la racine de MZ-OS, utilise le SDK Epsilon (GNU Make, GNU Arm Embedded, outils de compilation hôte, FreeType et libpng), Bash et Python avec les dépendances indiquées dans le SDK. Sous Windows, utilise MSYS2. Le script prépare les dossiers nécessaires à partir des sources du lanceur, puis compile les deux emplacements.

```sh
APP_VERSION=26.3.0 JOBS=4 bash userland/build.sh n0120
```

Les résultats sont `userland/firmware/n0120/mz.A.dfu`, `mz.B.dfu` et leurs fichiers ELF pour le placement des jeux. La commande de compilation ne transfère rien par USB.

Après chaque compilation, régénère le kit de l’installateur du navigateur (adresses des emplacements, environnement EADK des jeux), puis vérifie-le sur une N0120 simulée (Node.js et Playwright) :

```sh
make web-kit
make web-install-test
```

Le test de navigation sur hôte Linux utilise GCC ou Clang avec les contrôles mémoire et les en-têtes EADK fournis.

```sh
make -C firmware/v2 test-userland NWLINK=true EADK_INC=-I../../userland/epsilon-src/epsilon/eadk/include/eadk
```
