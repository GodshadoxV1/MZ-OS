#!/usr/bin/env python3
"""MZ userland installer (command line; server.py gives it a web page).

Writes the MZ userland to the calculator's INACTIVE slot over DFU and
pre-installs the chosen .nwa apps in that slot's external apps area. The
official software in the active slot is never touched: a press on Reset (on
the back) always brings the calculator back to it.

  python3 sti2dos_install.py --status
  python3 sti2dos_install.py --apps ../../library/ai/Matrices-v4.nwa ../../library/games/Snake.nwa
  python3 sti2dos_install.py --no-apps          (the system only)

Requirements: dfu-util, arm-none-eabi-gcc (for the apps), Python 3 with pyusb
(Epsilon's tools/device/dfu.py). The calculator must show "La calculatrice
est connectée" (plugged in, official software running).
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import wallpaper
from pathlib import Path

HERE = Path(__file__).resolve().parent
USERLAND = HERE.parent
EPSILON = USERLAND / "epsilon-src" / "epsilon"
DFU_PY = USERLAND / "epsilon-src" / "tools" / "device" / "dfu.py"
FIRMWARE = USERLAND / "firmware"  # <model>/mz.<slot>.dfu|.elf (userland/build.sh)
sys.path.insert(0, str(USERLAND / "tools"))
import link_apps  # noqa: E402

PYTHON = sys.executable

# PyUSB needs libusb. On Windows it is usually not installed: the pip package
# "libusb-package" ships the DLL, its folder is added to PATH for dfu.py.
try:
    import libusb_package  # noqa: E402
    _lib = libusb_package.get_library_path()
    if _lib:
        os.environ["PATH"] = str(Path(_lib).parent) + os.pathsep + os.environ.get("PATH", "")
except Exception:
    pass

LAST_USB_ERROR = None
LAST_USB_DETAIL = None


def explain_usb_error(out):
    """A sentence for the page from dfu.py's output when no calculator was read."""
    if "No backend available" in out or "NoBackendError" in out:
        return ("libusb est introuvable sur ce PC : la calculatrice ne peut pas être détectée. "
                "Installe-le avec : py -3 -m pip install libusb-package  puis relance « Ouvrir le site MZ.bat ».")
    if "No module named 'usb'" in out:
        return "PyUSB est introuvable. Installe-le avec : py -3 -m pip install pyusb libusb-package"
    if "Multiple DFU devices" in out:
        return "Plusieurs calculatrices sont branchées : n’en laisse qu’une."
    if "Access denied" in out or "LIBUSB_ERROR_ACCESS" in out or "Errno 13" in out:
        return ("Accès USB refusé : ferme my.numworks.com et les autres onglets ou logiciels connectés "
                "à la calculatrice, puis rebranche-la.")
    if "Operation not supported" in out or "LIBUSB_ERROR_NOT_SUPPORTED" in out or "Entity not found" in out:
        return ("Windows n’a pas associé le pilote WinUSB à la calculatrice. Débranche-la, rebranche-la "
                "sur un autre port USB, ou installe le pilote NumWorks (my.numworks.com).")
    if "Unknown model" in out or "Unhandled state" in out:
        return "La calculatrice répond mais n’est pas sur le logiciel officiel : appuie sur Reset puis réessaie."
    if "timed out" in out.lower():
        return "La calculatrice ne répond pas par USB : débranche-la et rebranche-la."
    if "No DFU device found" in out:
        return ("Aucune calculatrice vue par USB. Elle doit afficher « La calculatrice est connectée » : "
                "si elle est sur l’accueil MZ, débranche et rebranche le câble, ou appuie sur Reset au dos. "
                "Essaie un autre câble (certains ne font que charger) et un autre port USB.")
    return None


DFU_UTIL = shutil.which("dfu-util") or "dfu-util"
SLOT = {"A": 0x90000000, "B": 0x90400000}
# The Epsilon versions MZ installs on. MZ's code is the same for every 26.x (the kernel/userland
# ABI is fixed by the bootloader, not the version); the installer stamps MZ with the official
# version it finds (wallpaper.stamp_version), which is all the kernel checks.
SUPPORTED_VERSIONS = ("26.3.0", "26.4.0", "26.4.1")
KERNEL_HEADER = 8          # Config::SignedPayloadLength: the kernel header follows
USERLAND_OFFSET = 0x10000  # after the 64 KiB kernel (EMBED_EXTRA_DATA=0 builds)


def run(cmd, timeout=600, cwd=EPSILON):
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=timeout)
    return p.returncode, (p.stdout or "") + (p.stderr or "")


def dfu_query(flag):
    global LAST_USB_ERROR, LAST_USB_DETAIL
    try:
        code, out = run([PYTHON, str(DFU_PY), flag], timeout=30)
    except subprocess.TimeoutExpired:
        LAST_USB_ERROR = explain_usb_error("timed out")
        LAST_USB_DETAIL = "dfu.py n’a pas répondu en 30 s."
        return None
    except OSError as error:
        LAST_USB_ERROR = f"Impossible de lancer Python pour l’USB : {error}"
        LAST_USB_DETAIL = str(error)
        return None
    lines = [l.strip() for l in out.strip().splitlines() if l.strip()]
    if code != 0 or not lines or "Error" in out:
        LAST_USB_ERROR = explain_usb_error(out)
        LAST_USB_DETAIL = (lines[-1] if lines else f"dfu.py a renvoyé le code {code}.")
        return None
    LAST_USB_ERROR = LAST_USB_DETAIL = None
    return lines[-1]


def official_version(active_slot, info):
    """The software version in the kernel header of the running (official) slot."""
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "kh.bin")
        address = SLOT[active_slot] + KERNEL_HEADER
        try:
            code, log = run([DFU_UTIL, "-a", "0", "-s", f"{hex(address)}:24", "-U", out], timeout=60)
        except (OSError, subprocess.TimeoutExpired) as error:
            info["officialVersionError"] = f"Lecture USB impossible : {error}"
            return None
        if code != 0 or not os.path.exists(out):
            info["officialVersionError"] = log.strip() or f"dfu-util a renvoyé le code {code}."
            return None
        data = Path(out).read_bytes()
    magic = (0xDEC00DF0).to_bytes(4, "little")
    if len(data) != 24 or data[:4] != magic or data[20:24] != magic:
        info["officialVersionError"] = f"En-tête Epsilon non reconnu ({len(data)} octets reçus)."
        return None
    version = data[4:12].split(b"\0")[0]
    if not re.fullmatch(rb"[0-9]+\.[0-9]+\.[0-9]+", version):
        info["officialVersionError"] = "La calculatrice a renvoyé un numéro de version invalide."
        return None
    return version.decode("ascii")


def firmware_info(dfu, slot):
    """Read the version and app area from the userland header in the slot's DFU."""
    with dfu.open("rb") as file:
        prefix = file.read(293 + 48)
    if (len(prefix) != 341 or prefix[:6] != b"DfuSe\x01" or prefix[10] != 1
            or prefix[11:17] != b"Target"):
        return {}
    elements, address, length = struct.unpack_from("<III", prefix, 281)
    if elements < 1 or address != SLOT[slot] + USERLAND_OFFSET or length < 48:
        return {}
    header = prefix[293:]
    magic = (0xDEC0EDFE).to_bytes(4, "little")
    version = header[4:12].split(b"\0")[0]
    start, end = struct.unpack_from("<II", header, 20)
    if (header[:4] != magic or header[44:48] != magic
            or not re.fullmatch(rb"[0-9]+\.[0-9]+\.[0-9]+", version)
            or not address + length <= start < end <= SLOT[slot] + 0x400000):
        return {}
    return {"firmwareVersion": version.decode("ascii"),
            "appCapacity": max(0, end - start - link_apps.SECTOR)}


def status():
    model = dfu_query("--model")
    if model is None:
        return {"connected": False, "usbError": LAST_USB_ERROR, "usbDetail": LAST_USB_DETAIL}
    inactive = dfu_query("--inactive_slot")
    active = {"A": "B", "B": "A"}.get(inactive)
    info = {"connected": True, "model": model, "inactiveSlot": inactive, "activeSlot": active,
            "versionCheckRevision": 2, "manualAppsAllowed": True,
            "supportedVersions": list(SUPPORTED_VERSIONS)}
    if active:
        info["officialVersion"] = official_version(active, info)
    files = firmware_files(model, inactive) if inactive else None
    if files:
        info.update(firmware_info(files[0], inactive))
    info["manualVersionAllowed"] = (
        model == "n0120"
        and active is not None
        and bool(info.get("firmwareVersion"))
        and not info.get("officialVersion")
    )
    return info


def firmware_files(model, slot):
    dfu = FIRMWARE / model / f"mz.{slot}.dfu"
    elf = FIRMWARE / model / f"mz.{slot}.elf"
    return (dfu, elf) if dfu.exists() and elf.exists() else None


def install(apps, log=print, step=print, confirmed_version=None, background=None, mode=None):
    """mode: the home screen's wallpaper (wallpaper.MODES), None for the DFU's own (Mains MZ)."""
    with tempfile.TemporaryDirectory() as work:
        return _install(apps, log, step, confirmed_version, background, Path(work), mode)


def _install(apps, log, step, confirmed_version, background, work, mode=None):
    step("Recherche de la calculatrice")
    st = status()
    if not st["connected"]:
        raise RuntimeError("Calculatrice introuvable. Branche-la en USB sur le logiciel officiel "
                           "(écran « La calculatrice est connectée »), ferme my.numworks.com, réessaie.")
    model, slot = st["model"], st["inactiveSlot"]
    log(f"Modèle {model}, slot officiel {st['activeSlot']} ({st.get('officialVersion') or '?'}), "
        f"slot libre {slot}")
    if model not in link_apps.MODELS:
        raise RuntimeError(f"Modèle {model} non pris en charge.")
    if slot not in SLOT:
        raise RuntimeError("Slot inactif inconnu : installation annulée.")
    files = firmware_files(model, slot)
    if not files:
        raise RuntimeError(f"Pas de MZ compilé pour {model} slot {slot} "
                           f"(userland/firmware/{model}/). Lance userland/build.sh {model}.")
    dfu, elf = files
    official, ours = st.get("officialVersion"), st.get("firmwareVersion")
    if not ours:
        raise RuntimeError("Version du fichier MZ illisible. Aucun fichier transféré.")
    if not official and confirmed_version and st.get("manualVersionAllowed"):
        if confirmed_version not in SUPPORTED_VERSIONS:
            raise RuntimeError(f"MZ gère Epsilon {', '.join(SUPPORTED_VERSIONS)} ; la version relevée "
                               f"({confirmed_version}) n'en fait pas partie. Aucun fichier transféré.")
        official = confirmed_version
        log(f"Version Epsilon relevée dans les paramètres : {official}.")
    elif not official:
        if st.get("officialVersionError"):
            log(st["officialVersionError"])
        raise RuntimeError("Version Epsilon illisible sur la calculatrice. Aucun fichier transféré.")
    if official not in SUPPORTED_VERSIONS:
        raise RuntimeError(f"La calculatrice a Epsilon {official}, ce MZ gère "
                           f"{', '.join(SUPPORTED_VERSIONS)} : le noyau officiel refuserait les autres. "
                           f"Recompile avec APP_VERSION={official} userland/build.sh {model}.")
    # MZ declares the calculator's own version, whatever it was built as: the kernel only
    # boots a userland whose version matches, and MZ's code is the same for every 26.x.
    dfu_bytes = wallpaper.stamp_version(dfu.read_bytes(), official)
    if official != ours:
        log(f"MZ (compilé pour {ours}) est ajusté pour Epsilon {official}.")
    if background is not None or mode is not None:
        step("Préparation du fond d’écran")
        if mode is None:
            mode = wallpaper.MODES["image"] if background is not None else wallpaper.MODES["mzhands"]
        dfu_bytes = wallpaper.customize(dfu_bytes, background, mode)
    if dfu_bytes != dfu.read_bytes():
        personalized = work / dfu.name
        personalized.write_bytes(dfu_bytes)
        dfu = personalized
    if apps:
        step(f"Préparation de {len(apps)} app(s)")
        with tempfile.TemporaryDirectory() as tmp:
            image_path = os.path.join(tmp, "apps.bin")
            image, start, placed = link_apps.link(model, str(elf), apps, image_path, log=log)
            step("Copie des apps sur la calculatrice")
            code, out = run([DFU_UTIL, "-a", "0", "-s", hex(start), "-D", image_path])
            if code != 0:
                log(out)
                raise RuntimeError("Échec de l'écriture des apps.")
            step("Vérification des apps")
            back = os.path.join(tmp, "readback.bin")
            code, out = run([DFU_UTIL, "-a", "0", "-s", f"{hex(start)}:{len(image)}", "-U", back])
            if code != 0 or Path(back).read_bytes() != bytes(image):
                log(out)
                raise RuntimeError("Les apps relues ne correspondent pas à ce qui a été écrit.")
            log("Apps vérifiées : identiques.")
    step(f"Installation de MZ (slot {slot})")
    if dfu_query("--model") != model or dfu_query("--inactive_slot") != slot:
        raise RuntimeError("La calculatrice ou le slot inactif a changé, installation annulée.")
    address = SLOT[slot] + USERLAND_OFFSET
    code, out = run([PYTHON, str(DFU_PY), "-s", f"{hex(address)}:leave", "-D", str(dfu)])
    log("\n".join(l for l in out.splitlines() if "%" not in l))
    if code != 0 or "Exiting DFU..." not in out or "Error" in out:
        raise RuntimeError("Échec de l'écriture de MZ.")
    step("Transfert terminé. Vérifie l’écran de la calculatrice.")
    return st


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--status", action="store_true")
    ap.add_argument("--apps", nargs="*", default=None)
    ap.add_argument("--no-apps", action="store_true")
    a = ap.parse_args()
    if a.status:
        print(status())
        return 0
    apps = [] if a.no_apps else (a.apps or [])
    try:
        install(apps)
    except RuntimeError as e:
        print("ERREUR:", e)
        return 1
    print("Terminé.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
