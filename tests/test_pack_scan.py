"""MZ lists the games of MZ Play, the pack app, in its Jeux and Favoris tabs.

Links an MZ Play pack from the installer's kit (web/installer/n0120/play), places it as the
installers do (userland/tools/link_apps.py, slot A), and runs launcher/src/pack.c on the
image: it must find each game of the pack with its id, title and tagline, and keep the
pack's favourites file (mzplay.py) readable by the pack.

    python3 -m unittest tests/test_pack_scan.py
"""
import gzip
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KIT = ROOT / "web" / "installer" / "n0120" / "play"
SRC = ROOT / "firmware" / "sti2d-play-source-v1" / "launcher" / "src"
sys.path.insert(0, str(ROOT / "userland" / "tools"))
GAMES = ["tetris", "snake", "g2048", "pacman", "chess", "balatro", "matrices"]


@unittest.skipUnless(shutil.which("arm-none-eabi-gcc") and shutil.which("cc"), "arm-none-eabi-gcc and cc are needed")
class PackScan(unittest.TestCase):
    def test_games_and_favourites(self):
        import link_apps
        meta = json.loads((KIT / "play.json").read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            games = sorted((g for g in meta["games"] if g["id"] in GAMES), key=lambda g: g["index"])
            names = meta["files"] + [g["id"] + ".o" for g in games]
            for n in names:
                (t / n).write_bytes(gzip.decompress((KIT / (n + ".gz")).read_bytes()))
            (t / "numplay.ld").write_text(meta["head"] + "".join(
                meta["block"].replace("@I", str(g["index"])).replace("@G", g["id"]) for g in games) + meta["tail"])
            subprocess.run(["arm-none-eabi-ld", *meta["link"], "-T", "numplay.ld", *names, "-o", "play.nwa"], cwd=t, check=True)
            subprocess.run(["arm-none-eabi-objcopy", "--strip-unneeded", "play.nwa", "MZPlay.nwa"], cwd=t, check=True)
            elf = ROOT / "userland" / "firmware" / "n0120" / "mz.A.elf"
            image, start, _ = link_apps.link("n0120", str(elf), [str(t / "MZPlay.nwa")], str(t / "image.bin"),
                                             log=lambda s: None)
            subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(SRC),
                            str(ROOT / "tests" / "pack_scan" / "main.c"), str(SRC / "pack.c"), "-o", str(t / "scan")],
                           check=True)
            run = subprocess.run([str(t / "scan"), str(t / "image.bin"), hex(start)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            found = [line.split("\t") for line in run.stdout.splitlines() if "\t" in line]
            self.assertEqual([f[0] for f in found], [g["id"] for g in games])
            self.assertEqual([f[1] for f in found], [g["title"] for g in games])
            self.assertEqual([f[2] for f in found], [g["tagline"] for g in games])
            self.assertIn("favoris OK", run.stdout)
            # MZ's compiled code, run on this flash: the Jeux and Favoris tiles
            try:
                import unicorn, elftools  # noqa: F401
            except ImportError:
                return
            emu = subprocess.run([sys.executable, str(ROOT / "tests" / "pack_scan" / "emu_menu.py"), str(elf),
                                  str(t / "image.bin"), hex(start)], capture_output=True, text=True, timeout=600)
            self.assertIn(f"tuile Jeux : n = {len(games)} ", emu.stdout, emu.stdout + emu.stderr)
            self.assertIn("tuile Favoris : n = 2 ", emu.stdout, emu.stdout + emu.stderr)


if __name__ == "__main__":
    unittest.main()
