"""The apps' text function (eadk_display_draw_string) goes through a table of the userland.

EADK's trampoline.cpp calls entry 0 of the table at _userland_trampoline_address. Linking apps
with the bootloader's table (Config::TrampolineOrigin) made every app that draws text call the
bootloader's entry 0, Suspend: the calculator reset (Matrices, NumChess). These tests check that
the installers link apps with the userland's table, and that its entry 0 is drawString in the
DFU files that are installed.

    python3 -m unittest tests/test_trampoline.py
"""
import json
import shutil
import struct
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "userland" / "tools"))
FIRMWARE = ROOT / "userland" / "firmware" / "n0120"


def dfu_word(dfu, address):
    data = dfu.read_bytes()
    start, size = struct.unpack_from("<II", data, 285)
    assert start <= address < start + size
    return struct.unpack_from("<I", data, 293 + address - start)[0]


@unittest.skipUnless(shutil.which("arm-none-eabi-nm"), "arm-none-eabi-nm is needed")
class Trampoline(unittest.TestCase):
    def test_table_entry_0_is_draw_string(self):
        import link_apps
        kit = json.loads((ROOT / "web" / "installer" / "n0120" / "kit.json").read_text())
        for slot in "AB":
            elf = FIRMWARE / f"mz.{slot}.elf"
            table = link_apps.trampoline(str(elf))
            self.assertEqual(kit["slots"][slot]["trampoline"], table, "kit.json is out of date: make web-kit")
            names = subprocess.run(["arm-none-eabi-nm", str(elf)], capture_output=True, text=True, check=True).stdout
            draw = [int(line.split()[0], 16) for line in names.splitlines()
                    if line.endswith(" _ZN3Ion7Display10drawStringEPKc7KDPointb7KDColorS4_")]
            self.assertEqual(len(draw), 1)
            self.assertEqual(dfu_word(FIRMWARE / f"mz.{slot}.dfu", table), draw[0] | 1,
                             f"slot {slot}: entry 0 of the table is not Ion::Display::drawString")

    def test_not_the_bootloader_table(self):
        import link_apps
        for slot, base in (("A", 0x90010000), ("B", 0x90410000)):
            self.assertEqual(link_apps.trampoline(str(FIRMWARE / f"mz.{slot}.elf")), base + 0x38)


if __name__ == "__main__":
    unittest.main()
