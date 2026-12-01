#!/usr/bin/env python3
"""Build base.o, the launcher of MZ Play (the pack app), from this repository's sources.

MZ Play is one app: its launcher (base.o) and the games picked in the installer, linked
together by the browser installer (web/assets/js/mzlink.js) from the kit in
web/installer/n0120/play. The games' objects come from the STI2D-OS V2 kit
(make_play_kit.py); the launcher is built here from firmware/sti2d-play-source-v1/launcher
and firmware/v2 with STI_PACK=1:

  - it opens on its games as a white terminal (launcher/src/hacker.c): each game is a file,
    OK starts the chosen one, Back or Home leave the app, Toolbox shows the cards (Matrices IA, Jeux, Favoris, Parametres);
  - it starts at once the game MZ asks for (G="id" in mzplay.py: MZ's terminal, Jeux and Favoris);
  - its settings and favourites are in mzplay.py, apart from MZ's sti2dplay.py;
  - Parametres keeps NumPlay's notice (its games are NumPlay's, GPLv3).

base.o keeps every C library, libm and libgcc function a game of the kit calls (as the
NumPlay Makefile does), so that any choice of games links.

    python3 userland/tools/build_play_base.py        (needs arm-none-eabi-gcc with newlib)
"""
import gzip
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "firmware" / "sti2d-play-source-v1"
V2 = ROOT / "firmware" / "v2"
KIT = ROOT / "web" / "installer" / "n0120" / "play"
EADK = ROOT / "userland" / "epsilon-src" / "epsilon" / "eadk" / "include" / "eadk"
NOT_GAMES = {"base.o", "arena.o", "name.o", "icon.o"}
# what a game may call in the launcher besides the C library (the NumPlay Makefile's KIT_API)
KIT_API = ["numplay_launcher", "np_keyboard_scan", "np_event_get", "np_display_draw_string", "np_sbrk"]
CPU = ["-mthumb", "-mfloat-abi=hard", "-mcpu=cortex-m7", "-mfpu=fpv5-sp-d16", "-DPLATFORM_DEVICE=1"]


def run(cmd, **kw):
    subprocess.run(cmd, check=True, **kw)


def build(out=KIT / "base.o.gz"):
    version = (SRC / "VERSION").read_text().strip()
    cflags = ["-std=gnu11", *CPU, f"-I{EADK}", f'-DNP_VERSION="{version}"', "-DSTI_PACK=1", "-DSTI_TARGET=120",
              "-Os", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-fno-math-errno",
              "-fno-tree-loop-distribute-patterns", "-ffunction-sections", "-fdata-sections",
              f"-I{SRC / 'launcher' / 'src'}", f"-I{V2 / 'include'}"]
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        objs = []
        for c in sorted((SRC / "launcher" / "src").glob("*.c")):
            o = t / (c.stem + ".o")
            run(["arm-none-eabi-gcc", *cflags, "-flto", "-c", str(c), "-o", str(o)])
            objs.append(str(o))
        for c in sorted((V2 / "src").glob("*.c")):
            o = t / ("v2_" + c.stem + ".o")
            run(["arm-none-eabi-gcc", *cflags, "-c", str(c), "-o", str(o)])
            objs.append(str(o))
        games = []
        for g in sorted(KIT.glob("*.o.gz")):
            name = g.name[:-3]
            if name in NOT_GAMES:
                continue
            (t / name).write_bytes(gzip.decompress(g.read_bytes()))
            games.append(str(t / name))
        nm = subprocess.run(["arm-none-eabi-nm", "-u", *games], check=True, capture_output=True, text=True).stdout
        needed = sorted({f.split()[1] for f in nm.splitlines() if len(f.split()) == 2 and f.split()[0] in ("U", "w")})
        base = t / "base.o"
        run(["arm-none-eabi-gcc", *cflags, "-nostartfiles", "--specs=nano.specs", "-Wl,--relocatable", "-Wl,--unique",
             "-Wl,--gc-sections", "-Wl,-e,main", "-Wl,-u,eadk_api_level", f"-Wl,-T,{SRC / 'tools' / 'kit_base.ld'}",
             "-flinker-output=nolto-rel", *objs, *[f"-Wl,-u,{s}" for s in KIT_API + needed], "-lm", "-lgcc",
             "-o", str(base)])
        # the launcher must give each game what it calls, but EADK (the installer links it), the games'
        # blocks and the RAM's bounds (the linker script's)
        defined = subprocess.run(["arm-none-eabi-nm", "--defined-only", str(base)], check=True, capture_output=True,
                                 text=True).stdout.split()
        missing = [s for s in needed if s not in defined and not s.startswith(("np_", "eadk_", "_"))]
        if missing:
            sys.exit("base.o: missing for the games: " + " ".join(missing))
        data = base.read_bytes()
        # play.json "overhead", the installer's estimate of MZ Play without its games: the launcher alone,
        # plus what the games pull in from the C library (21848 bytes: STI2D-OS V2's kit counted 77620 for
        # a launcher of 55772)
        meta = json.loads((KIT / "play.json").read_text(encoding="utf-8"))
        (t / "empty.ld").write_text(meta["head"] + meta["tail"])
        for n in ("arena.o", "name.o", "icon.o"):
            (t / n).write_bytes(gzip.decompress((KIT / (n + ".gz")).read_bytes()))
        run(["arm-none-eabi-ld", *meta["link"], "-T", "empty.ld", "base.o", "arena.o", "name.o", "icon.o",
             "-o", "empty.nwa"], cwd=t)
        size = subprocess.run(["arm-none-eabi-size", "empty.nwa"], cwd=t, check=True, capture_output=True,
                              text=True).stdout.splitlines()[1].split()
        meta["overhead"] = int(size[0]) + int(size[1]) + 21848
        meta["launcher"] = f"base.o built from the sources (userland/tools/build_play_base.py, NumPlay {version})"
        (KIT / "play.json").write_text(json.dumps(meta, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    out.write_bytes(gzip.compress(data, 9, mtime=0))
    print(f"{out}: {len(data) // 1024} Ko (launcher of MZ Play {version}, from the sources), "
          f"overhead {meta['overhead']}")


if __name__ == "__main__":
    build()
