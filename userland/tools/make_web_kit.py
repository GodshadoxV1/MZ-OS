#!/usr/bin/env python3
"""Build the kit of the browser installer (web/installer.html) for one model.

The browser installer writes MZ over WebUSB, without Python, libusb or dfu-util
on the computer, and links the chosen .nwa apps in the browser with GNU ld built
as WebAssembly (firmware/sti2d-play-source-v1/customize/ld). It needs, per model:

  web/installer/<model>/kit.json  the apps area of each slot (from mz.<slot>.elf),
                                  the userland address and version of each DFU
  web/installer/<model>/eadk.o    the EADK runtime of the apps (as link_apps.py)
  web/installer/<model>/libgcc.a  the libgcc members the library's apps use (if any)

  python3 userland/tools/make_web_kit.py [n0120]

Run it after userland/build.sh (needs arm-none-eabi-gcc, ld, ar, nm).
"""

import json
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import link_apps

HERE = Path(__file__).resolve().parent
USERLAND = HERE.parent
PROJECT = USERLAND.parent
SLOTS = {"A": 0x90000000, "B": 0x90400000}


def dfu_userland(path):
    """Address, size and version of the userland element of a DfuSe file."""
    data = path.read_bytes()
    if data[:5] != b"DfuSe" or data[11:17] != b"Target":
        raise ValueError(f"{path}: not a DfuSe file")
    address, size = struct.unpack_from("<II", data, 285)
    header = data[293:293 + 48]
    version = header[4:12].split(b"\0")[0].decode("ascii")
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise ValueError(f"{path}: no userland version")
    return address, size, version


def main():
    model = sys.argv[1] if len(sys.argv) > 1 else "n0120"
    cfg = link_apps.MODELS[model]
    firmware = USERLAND / "firmware" / model
    out = PROJECT / "web" / "installer" / model
    out.mkdir(parents=True, exist_ok=True)
    apps = sorted((PROJECT / "library").glob("*/*.nwa"))
    libgcc = subprocess.run(["arm-none-eabi-gcc", *cfg["cpu"], "-print-libgcc-file-name"],
                            check=True, capture_output=True, text=True).stdout.strip()
    with tempfile.TemporaryDirectory() as tmp:
        objs = link_apps.build_eadk(tmp, cfg["cpu"])
        subprocess.run(["arm-none-eabi-ld", "-r", "-o", str(out / "eadk.o"), *objs], check=True)
        # the libgcc members the apps pull in, kept in a small archive
        start, end, ram_start, ram_end = link_apps.area(str(firmware / "mz.A.elf"))
        script = Path(tmp, "app.ld")
        # a huge flash region: only the libgcc members used matter here, not the room
        script.write_text(link_apps.linker_script(start, 0x4000000, ram_start, ram_end - ram_start,
                                                  link_apps.trampoline(str(firmware / "mz.A.elf"))))
        members = set()
        for app in apps:
            p = subprocess.run(["arm-none-eabi-ld", "-T", str(script), "--gc-sections", "-e", "_start",
                                "--allow-multiple-definition", "--trace", str(app), str(out / "eadk.o"), libgcc, "-o", os.path.join(tmp, "a.elf")],
                               capture_output=True, text=True)
            if p.returncode:
                raise RuntimeError(f"{app.name}: {p.stderr}")
            members.update(re.findall(r"libgcc\.a\((\S+?\.o)\)", p.stdout + p.stderr))
        (out / "libgcc.a").unlink(missing_ok=True)
        if members:  # none so far: the .nwa files carry their own helpers
            subprocess.run(["arm-none-eabi-ar", "x", libgcc, *sorted(members)], cwd=tmp, check=True)
            subprocess.run(["arm-none-eabi-ar", "rcs", str(out / "libgcc.a"),
                            *[os.path.join(tmp, m) for m in sorted(members)]], check=True)
    # The Epsilon versions MZ installs on. MZ's code is the same for every 26.x (the
    # kernel/userland ABI is fixed by the bootloader, not the version): the installer only
    # changes the version MZ declares in its header (userland_header.cpp,
    # m_expectedSoftwareVersion), which the kernel checks. The DFU is built as the first one;
    # the others differ only by those 8 bytes.
    base = dfu_userland(firmware / f"mz.A.dfu")[2]
    versions = [base] + [v for v in ("26.3.0", "26.4.0", "26.4.1") if v != base]
    kit = {"model": model, "sector": link_apps.SECTOR, "versions": versions,
           "linker": link_apps.linker_template(), "libgcc": bool(members), "slots": {}}
    for slot in SLOTS:
        start, end, ram_start, ram_end = link_apps.area(str(firmware / f"mz.{slot}.elf"))
        address, size, version = dfu_userland(firmware / f"mz.{slot}.dfu")
        kit["slots"][slot] = {"dfu": f"../userland/firmware/{model}/mz.{slot}.dfu", "userland": address,
                              "size": size, "version": version, "appsStart": start, "appsEnd": end,
                              "ramStart": ram_start, "ramEnd": ram_end,
                              "trampoline": link_apps.trampoline(str(firmware / f"mz.{slot}.elf"))}
    (out / "kit.json").write_text(json.dumps(kit, indent=1) + "\n")
    print(f"{out}: {len(members)} libgcc members, version {kit['slots']['A']['version']}")


if __name__ == "__main__":
    main()
