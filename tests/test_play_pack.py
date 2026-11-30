"""MZ Play, the pack app, runs: its launcher built from the sources (userland/tools/build_play_base.py).

Links an MZ Play pack from the installer's kit (web/installer/n0120/play) as the installer does,
and runs it in the ARM emulator (firmware/sti2d-play-source-v1/tools/emu.py):
  - it opens on its games in orbit (the sun in the middle, "MZ PLAY" in gold);
  - Right then OK starts a game (the orbit is gone);
  - G="snake" in mzplay.py (written by MZ: its orbit, Jeux and Favoris tabs) starts Snake at once,
    and is then removed from the file (asked once), the favourites kept.

    python3 -m unittest tests/test_play_pack.py   (needs arm-none-eabi-gcc, unicorn, pyelftools, pypng, nwlink)
"""
import gzip
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KIT = ROOT / "web" / "installer" / "n0120" / "play"
EMU = ROOT / "firmware" / "sti2d-play-source-v1" / "tools" / "emu.py"
GAMES = ["tetris", "snake", "g2048", "pacman", "balatro", "sudoku"]
NWLINK = os.environ.get("NWLINK") or shutil.which("nwlink") or "/tmp/claude-0/nw/node_modules/.bin/nwlink"


def have_tools():
    try:
        import unicorn, elftools, png  # noqa: F401
    except ImportError:
        return False
    return bool(shutil.which("arm-none-eabi-ld")) and os.path.exists(NWLINK)


def pixel(path, x, y):
    import png
    w, h, rows, info = png.Reader(bytes=Path(path).read_bytes()).asRGB8()
    for i, row in enumerate(rows):
        if i == y:
            return tuple(row[3 * x:3 * x + 3])


def record(name, content):
    n = name.encode() + b"\0"
    return struct.pack("<H", 2 + len(n) + len(content)) + n + content


def records(data):
    out, p = {}, 0
    while p + 2 <= len(data):
        size, = struct.unpack_from("<H", data, p)
        if not size:
            break
        name_end = data.index(b"\0", p + 2)
        out[data[p + 2:name_end].decode()] = data[name_end + 1:p + size]
        p += size
    return out


@unittest.skipUnless(have_tools(), "arm-none-eabi-ld, unicorn, pyelftools, pypng and nwlink are needed")
class PlayPack(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        t = cls.t = Path(cls.tmp.name)
        meta = json.loads((KIT / "play.json").read_text(encoding="utf-8"))
        games = sorted((g for g in meta["games"] if g["id"] in GAMES), key=lambda g: g["index"])
        names = meta["files"] + [g["id"] + ".o" for g in games]
        for n in names:
            (t / n).write_bytes(gzip.decompress((KIT / (n + ".gz")).read_bytes()))
        (t / "numplay.ld").write_text(meta["head"] + "".join(
            meta["block"].replace("@I", str(g["index"])).replace("@G", g["id"]) for g in games) + meta["tail"])
        subprocess.run(["arm-none-eabi-ld", *meta["link"], "-T", "numplay.ld", *names, "-o", "play.nwa"], cwd=t,
                       check=True)
        subprocess.run(["arm-none-eabi-objcopy", "--strip-unneeded", "play.nwa", "MZPlay.nwa"], cwd=t, check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_emu(self, name, ms, keys, shots, storage=None):
        out = self.t / name
        out.mkdir()
        args = [sys.executable, str(EMU), str(self.t / "MZPlay.nwa"), "--ms", str(ms), "--keys", keys,
                "--shots", ",".join(map(str, shots)), "--out", str(out), "--nwlink", NWLINK]
        if storage is not None:
            (out / "storage").write_bytes(storage)
            args += ["--storage", str(out / "storage")]
        run = subprocess.run(args, capture_output=True, text=True, timeout=900)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        return out

    def assert_orbit(self, shot, yes=True):
        r, g, b = pixel(shot, 160, 100)  # the sun
        sun = r > 200 and 120 < g < 230 and b < 120
        gold = any(p[0] > 200 and p[1] > 150 and p[2] < 120 for p in (pixel(shot, x, 12) for x in range(8, 60)))
        self.assertEqual(sun and gold, yes, f"{shot.name}: sun {(r, g, b)}, gold title {gold}")

    def test_orbit_then_a_game(self):
        out = self.run_emu("orbit", 5000, "2400-2500:right,3000-3100:ok", [2200, 4800])
        self.assert_orbit(out / "shot_002200.png", True)
        self.assert_orbit(out / "shot_004800.png", False)

    def test_game_asked_by_mz(self):
        body = b"\0# MZ Play : sauvegarde (ne pas modifier)\nT=0\nM=0\nC=1\nF=\"tetris\"\nG=\"snake\"\n\0"
        out = self.run_emu("launch", 2500, "", [2000], record("mzplay.py", body) + b"\0\0")
        self.assert_orbit(out / "shot_002000.png", False)
        saved = records((out / "storage").read_bytes())["mzplay.py"]
        self.assertNotIn(b"G=", saved)
        self.assertIn(b'F="tetris"', saved)


if __name__ == "__main__":
    unittest.main()
