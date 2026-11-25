"""Prépare les répertoires utilisés par le Makefile, y compris sous Windows."""

from pathlib import Path
import shutil


here = Path(__file__).resolve().parent
epsilon = here / "epsilon-src" / "epsilon"
firmware = here.parent / "firmware"
shell = epsilon / "apps" / "sti2d"

for source, target in (
    (firmware / "sti2d-play-source-v1" / "launcher" / "src", shell / "play/launcher/src"),
    (firmware / "sti2d-play-source-v1" / "games" / "common", shell / "play/games/common"),
    (firmware / "v2" / "include", shell / "v2/include"),
    (firmware / "v2" / "src", shell / "v2/src"),
    (here / "epsilon-src/tools", epsilon / "tools"),
):
    if source.resolve() != target.resolve():
        shutil.copytree(source, target, dirs_exist_ok=True)
