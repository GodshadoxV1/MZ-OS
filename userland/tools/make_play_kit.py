#!/usr/bin/env python3
"""Build the MZ Play pack kit of the browser installer from the STI2D-OS V2 installer.

MZ Play is STI2D-Play (the NumPlay launcher with its games, in one app) under the
name "MZ Play". Its game objects are not all built from this repository's sources
(several games' sources are missing): they come, already compiled, from the kit
embedded in the STI2D-OS V2 installer (installer/Installer-STI2D-OS-V2.html of
https://github.com/osyamiii/STI2D-OS-V2).

Changes made to that kit:
  name.o  the app's name on the calculator: "MZ Play" (was "STI2D-Play")
  base.o  the launcher's title "MZ Play" and its "STI2D" theme named "MZ"; the
          credits screen keeps its people and NumPlay's GPLv3 notice

Output, read by web/assets/js/installer.js:
  web/installer/n0120/play/play.json     linker script pieces, link options, games
  web/installer/n0120/play/<name>.o.gz   base, arena, name, icon and each game

  python3 userland/tools/make_play_kit.py path/to/Installer-STI2D-OS-V2.html
"""

import base64
import gzip
import json
import re
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[2]
OUT = PROJECT / "web" / "installer" / "n0120" / "play"


def replace_cstring(data, old, new):
    """Rewrite each NUL-terminated string equal to old (same place, padded with NULs)."""
    assert len(new) <= len(old)
    out, count, pos = bytearray(data), 0, 0
    while True:
        i = data.find(old + b"\0", pos)
        if i < 0:
            break
        if i == 0 or data[i - 1] == 0:
            out[i:i + len(old)] = new + b"\0" * (len(old) - len(new))
            count += 1
        pos = i + 1
    return bytes(out), count


def rewrite_inside(data, old, new):
    """Rewrite the NUL-terminated strings containing old, text shifted, padded with NULs."""
    out, count, pos = bytearray(data), 0, 0
    while True:
        i = data.find(old, pos)
        if i < 0:
            break
        start = data.rfind(b"\0", 0, i) + 1
        end = data.index(b"\0", i)
        text = data[start:end]
        if text != old:
            fixed = text.replace(old, new)
            out[start:end] = fixed + b"\0" * (len(text) - len(fixed))
            count += 1
        pos = end
    return bytes(out), count


def main():
    html = Path(sys.argv[1]).read_text(encoding="utf-8")
    payload = json.loads(re.search(r"const PAYLOAD = (\{.*?\});\n", html, re.S).group(1))
    kit = payload["kit"]
    unpack = lambda b64: gzip.decompress(base64.b64decode(b64))
    files = {name: unpack(data) for name, data in kit["files"].items()}

    files["name.o"], n = replace_cstring(files["name.o"], b"STI2D-Play", b"MZ Play")
    assert n == 1, "name.o: app name not found"
    base = files["base.o"]
    base, n_title = replace_cstring(base, b"STI2D-Play", b"MZ Play")
    base, n_theme = replace_cstring(base, b"STI2D", b"MZ")
    base, n_text = rewrite_inside(base, b"Installed next to STI2D-Play.", b"Installed next to MZ Play.")
    assert (n_title, n_theme, n_text) == (1, 1, 1), (n_title, n_theme, n_text)
    files["base.o"] = base

    OUT.mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("*.o.gz"):
        old.unlink()
    for name, data in files.items():
        (OUT / (name + ".gz")).write_bytes(gzip.compress(data, 9, mtime=0))
    games = []
    for g in kit["games"]:
        (OUT / (g["id"] + ".o.gz")).write_bytes(gzip.compress(unpack(g["object"]), 9, mtime=0))
        games.append({k: g[k] for k in ("id", "title", "tagline", "accent", "index", "size", "default", "thumb")})
    meta = {"source": "STI2D-OS V2 installer, " + payload.get("build", ""), "name": "MZ Play",
            "files": list(files), "link": kit["link"], "head": kit["head"], "block": kit["block"],
            "tail": kit["tail"], "overhead": kit["overhead"], "games": games}
    (OUT / "play.json").write_text(json.dumps(meta, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"{OUT}: {len(games)} jeux, {sum(p.stat().st_size for p in OUT.iterdir()) // 1024} Ko")


if __name__ == "__main__":
    main()
