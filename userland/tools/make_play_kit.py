#!/usr/bin/env python3
"""Build the MZ Play pack kit of the browser installer from the STI2D-OS V2 installer.

MZ Play is STI2D-Play (the NumPlay launcher with its games, in one app) under the
name "MZ Play". Its game objects are not all built from this repository's sources
(several games' sources are missing): they come, already compiled, from the kit
embedded in the STI2D-OS V2 installer (installer/Installer-STI2D-OS-V2.html of
https://github.com/osyamiii/STI2D-OS-V2).

Changes made to that kit:
  name.o  the app's name on the calculator: "MZ Play" (was "STI2D-Play")
  base.o  the launcher's title "MZ Play" and its "STI2D" theme named "MZ"; no Credits
          card in the carousel (4 cards instead of 5, see remove_credits_card). NumPlay's
          author, source and version stay in Parametres > Manage games (GPLv3). Its
          settings and favourites go to mzplay.py: MZ keeps its own in sti2dplay.py
          (both wrote sti2dplay.py, each erasing the other's favourites).

The kit's base.o is then replaced by a launcher built from this repository's sources
(build_play_base.py): MZ Play as a terminal, starting the game MZ asks for.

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


# The carousel of STI2D-Play (launcher/src/sti2d.c) has N_CARDS = 5 cards, Credits the last:
# Matrices IA, Jeux NumWorks, Favoris, Parametres, Credits. With N_CARDS = 4 the Credits card
# can never be reached. The kit's base.o was compiled from an older launcher than the sources
# here, so N_CARDS is changed in its code: (section, offset, original bytes, new bytes).
#   movs/adds/cmp #5 -> #4;  add.w rX, rX, rX, lsl #2 (x*5) -> lsl.w rX, rX, #2 (x*4, same
#   second halfword);  the page dots start at 160 - 4*7 - 3 = 129 instead of 122.
CARD_PATCHES = [
    (".text.home_scene", 0x18c, "0523", "0423"),   # wrap(): movs r3, #5
    (".text.home_scene", 0x192, "07eb", "4fea"),   #         add.w r7, r7, r7, lsl #2
    (".text.home_scene", 0x19e, "03eb", "4fea"),   #         add.w r3, r3, r3, lsl #2
    (".text.home_scene", 0x354, "0523", "0423"),   # wrap(): movs r3, #5
    (".text.home_scene", 0x35a, "02eb", "4fea"),   #         add.w r2, r2, r2, lsl #2
    (".text.home_scene", 0x366, "03eb", "4fea"),   #         add.w r3, r3, r3, lsl #2
    (".text.home_scene", 0x3aa, "0526", "0426"),   # dots: movs r6, #5 (N_CARDS)
    (".text.home_scene", 0x3ae, "7a25", "8125"),   #       movs r5, #122 -> #129 (first dot)
    (".text.home_scene", 0x3ca, "02eb", "4fea"),   #       add.w r2, r2, r2, lsl #2
    (".text.home_scene", 0x3d0, "0533", "0433"),   #       adds r3, #5
    (".text.home_scene", 0x3d6, "02eb", "4fea"),   #       add.w r2, r2, r2, lsl #2
    (".text.home_scene", 0x400, "052c", "042c"),   #       cmp r4, #5 (loop end)
    (".text.sti_home", 0x032, "052b", "042b"),     # cfg.card < N_CARDS ? cfg.card : C_GAMES
    (".text.sti_home", 0x120, "0522", "0422"),     # cfg.card = wrap(sel): movs r2, #5
    (".text.sti_home", 0x126, "01eb", "4fea"),     #   add.w r1, r1, r1, lsl #2
    (".text.sti_home", 0x134, "03eb", "4fea"),     #   add.w r3, r3, r3, lsl #2
]


def section_offsets(elf):
    """File offset of each section of a 32-bit little-endian ELF object."""
    import struct
    shoff, = struct.unpack_from("<I", elf, 32)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", elf, 46)
    sections = [struct.unpack_from("<IIIIII", elf, shoff + i * shentsize) for i in range(shnum)]
    names = sections[shstrndx][4]
    return {elf[names + s[0]:elf.index(b"\0", names + s[0])].decode(): s[4] for s in sections}


def remove_credits_card(base):
    out = bytearray(base)
    offsets = section_offsets(base)
    for section, at, old, new in CARD_PATCHES:
        pos = offsets[section] + at
        assert out[pos:pos + 2] == bytes.fromhex(old), (section, hex(at), out[pos:pos + 2].hex())
        out[pos:pos + 2] = bytes.fromhex(new)
    # the theme preview of Parametres lists "Jeux, Favoris, Credits": the third is now "Options"
    patched, n = replace_cstring(bytes(out), b"Credits", b"Options")
    assert n == 1, n
    return patched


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
    # the pack's own save file (theme, card, favourites), apart from MZ's sti2dplay.py
    base, n_save = replace_cstring(base, b"sti2dplay.py", b"mzplay.py")
    base, n_head = rewrite_inside(base, b"# STI2D-Play : sauvegarde", b"# MZ Play : sauvegarde")
    base, n_foot = rewrite_inside(base, b"script sti2dplay.py", b"script mzplay.py")
    assert (n_title, n_theme, n_text, n_save, n_head, n_foot) == (1, 1, 1, 1, 1, 1), \
        (n_title, n_theme, n_text, n_save, n_head, n_foot)
    files["base.o"] = remove_credits_card(base)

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
    # MZ Play's launcher: built from this repository's sources (MZ Play as a terminal, the game MZ asks for)
    import build_play_base
    build_play_base.build()
    print(f"{OUT}: {len(games)} jeux, {sum(p.stat().st_size for p in OUT.iterdir()) // 1024} Ko")


if __name__ == "__main__":
    main()
