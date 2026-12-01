"""MZ declares the calculator's Epsilon version so the kernel boots it on 26.3.0, 26.4.0 and 26.4.1.

MZ's userland is the same binary for every 26.x (the kernel/userland ABI is fixed by the
bootloader, not the version); only the 8-byte version field in the userland header
(userland_header.cpp, m_expectedSoftwareVersion) changes, and the kernel only boots a userland
whose version equals its own. The installers stamp that field with the calculator's version
(userland/installer/wallpaper.py stamp_version, and web/assets/js/installer.js stampVersion).

This checks the committed DFUs really hold that one version string, and that stamp_version
changes only it (plus the DfuSe suffix CRC) — so stamping is identical to rebuilding with that
APP_VERSION.

    python3 -m unittest tests/test_stamp_version.py
"""
import struct
import sys
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "userland" / "installer"))
import wallpaper

SUPPORTED = ("26.3.0", "26.4.0", "26.4.1")
DFUS = sorted((ROOT / "userland" / "firmware" / "n0120").glob("mz.?.dfu"))


def crc(data):
    return zlib.crc32(data) ^ 0xFFFFFFFF


class StampVersion(unittest.TestCase):
    def setUp(self):
        self.assertTrue(DFUS, "no built MZ DFU to test")

    def test_version_appears_once(self):
        # the version string the kernel checks is the only version in the file
        for dfu in DFUS:
            data = dfu.read_bytes()
            self.assertEqual(data[0x129:0x129 + 4], b"26.3", f"{dfu.name}: version not at 0x129")
            # no other "26.x.y" anywhere
            import re
            self.assertEqual(len(re.findall(rb"2[0-9]\.[0-9]+\.[0-9]+", data)), 1, dfu.name)

    def test_stamp_changes_only_version_and_crc(self):
        for dfu in DFUS:
            orig = dfu.read_bytes()
            for v in SUPPORTED:
                out = wallpaper.stamp_version(orig, v)
                self.assertEqual(len(out), len(orig))
                self.assertEqual(out[0x129:0x129 + 8], v.encode().ljust(8, b"\0"))
                self.assertEqual(struct.unpack("<I", out[-4:])[0], crc(out[:-4]), "DfuSe CRC")
                changed = [i for i in range(len(orig)) if orig[i] != out[i]]
                self.assertTrue(all(0x129 <= i < 0x131 or i >= len(orig) - 4 for i in changed),
                                f"{dfu.name} -> {v}: changed {changed[:8]}")

    def test_rejects_bad_version(self):
        orig = DFUS[0].read_bytes()
        for bad in ("26.4", "26.4.0.1", "abc", "260.40.10", ""):
            with self.assertRaises(ValueError):
                wallpaper.stamp_version(orig, bad)

    def test_rejects_wrong_header(self):
        with self.assertRaises(ValueError):
            wallpaper.stamp_version(DFUS[0].read_bytes()[:293] + b"\0\0\0\0" + DFUS[0].read_bytes()[297:], "26.4.0")


if __name__ == "__main__":
    unittest.main()
