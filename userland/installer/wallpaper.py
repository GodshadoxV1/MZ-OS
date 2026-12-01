"""Convert a comment-only STIMG1 file into the install-time wallpaper resource."""
import base64
import re
import struct
import zlib

MARK = b"MZ:STIMG:DATA:01"
END = b"MZ:STIMG:END!:02"
RESOURCE_SIZE = 32 + 160 * 120 // 2


def decode(text):
    if not isinstance(text, str) or len(text) > 65536:
        raise ValueError("Le fichier STIMG doit faire au maximum 64 Ko.")
    lines = text.lstrip("\ufeff").splitlines()
    header = re.fullmatch(r"#STIMG1 (\d{1,3}) (\d{1,3}) (\d{1,2})", lines[0]) if lines else None
    if not header:
        raise ValueError("En-tête #STIMG1 manquant.")
    w, h, count = map(int, header.groups())
    if not (1 <= w <= 160 and 1 <= h <= 120 and 1 <= count <= 16):
        raise ValueError("Dimensions ou palette STIMG invalides.")
    if len(lines) < 3 or not re.fullmatch(r"#P [0-9A-Fa-f]{%d}" % (count * 4), lines[1]):
        raise ValueError("Palette STIMG invalide.")
    if not all(line.startswith("#D ") for line in lines[2:]):
        raise ValueError("Seules les données d’image STIMG sont acceptées.")
    raw = base64.b64decode("".join(line[3:] for line in lines[2:]), validate=True)
    pixels = bytearray()
    for b in raw:
        n, index = (b >> 4) + 1, b & 15
        if index >= count or len(pixels) + n > w * h:
            raise ValueError("Pixels STIMG invalides.")
        pixels.extend([index] * n)
    if len(pixels) != w * h:
        raise ValueError("Image STIMG incomplète.")
    palette = bytes.fromhex(lines[1][3:]).ljust(32, b"\0")
    scaled = [pixels[(y*h//120)*w + x*w//160] for y in range(120) for x in range(160)]
    return palette + bytes(a << 4 | b for a,b in zip(scaled[::2], scaled[1::2]))


MODES = {"image": 0, "logo": 1, "chess": 2, "mzhands": 3}  # the byte after END: the home screen's wallpaper


def stamp_version(image, version):
    """The DFU image with MZ's userland header stamped with `version` (the official Epsilon
    version the calculator runs). The kernel only boots a userland whose expected version
    equals its own; MZ's code is the same for every 26.x, only these 8 bytes change (the
    field right after the userland header magic 0xDEC0EDFE). The DfuSe suffix CRC is redone."""
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version) or len(version) > 7:
        raise ValueError(f"Version invalide : {version}")
    address, size = struct.unpack_from("<II", image, 285)
    at = 293  # the userland element's data (the userland header) starts here
    if image[at:at + 4] != (0xDEC0EDFE).to_bytes(4, "little"):
        raise ValueError("En-tete du userland MZ introuvable : impossible d'ajuster la version.")
    field = version.encode("ascii").ljust(8, b"\0")
    payload = image[:at + 4] + field + image[at + 12:-4]
    crc = zlib.crc32(payload) ^ 0xffffffff
    return payload + struct.pack("<I", crc)


def customize(image, resource=None, mode=0):
    """The DFU image with the installed wallpaper: resource replaces the STIMG image (or
    None to keep the included one) and mode picks the wallpaper (MODES)."""
    start = image.find(MARK)
    pos = start + len(MARK)
    end = pos + RESOURCE_SIZE
    crc = lambda data: zlib.crc32(data) ^ 0xffffffff
    mode_pos = end + len(END)
    if ((resource is not None and len(resource) != RESOURCE_SIZE) or start < 293 or image.count(MARK) != 1
            or image[end:mode_pos] != END or mode_pos >= len(image)-16 or image[mode_pos] not in MODES.values()
            or mode not in MODES.values()
            or struct.unpack("<I", image[-4:])[0] != crc(image[:-4])):
        raise ValueError("Cette image MZ ne contient pas la ressource de fond attendue.")
    pixels = resource if resource is not None else image[pos:end]
    payload = image[:pos] + pixels + END + bytes([mode]) + image[mode_pos+1:-4]
    return payload + struct.pack("<I", crc(payload))
