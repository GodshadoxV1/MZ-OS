# Socle commun aux trois modèles

- `../mz-play-source-v1/launcher/src/` : launcher MZ-Play (rendu, stockage, jeux, MZ Classic).
- `../v2/` : couche MZ-OS.

Le Makefile principal compile `launcher/src/*.c` **et** `../v2/src/*.c` dans le même binaire (`LAUNCHER_SRC`). Les différences entre modèles passent par `-DSTI_TARGET` et par les vérifications de RAM, pas par des sources séparées.
