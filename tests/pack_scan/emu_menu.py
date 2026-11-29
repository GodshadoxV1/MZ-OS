"""Runs MZ's own compiled code (mz.<slot>.elf) in Unicorn on a flash with an MZ Play pack:
sti_apps_scan, pack_refresh and build_list as the Jeux and Favoris tiles of the home screen
call them, with mzplay.py giving two favourites (tetris, snake). Prints what they find.

    python3 tests/pack_scan/emu_menu.py <mz.elf> <apps image> <address of the image>
(tests/test_pack_scan.py runs it; needs unicorn and pyelftools)
"""
import struct
import sys
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE, UC_HOOK_MEM_INVALID, UcError
from unicorn.arm_const import *

elf_path, image_path, image_base = sys.argv[1], sys.argv[2], int(sys.argv[3], 0)
e = ELFFile(open(elf_path, "rb"))
sym = {}
for s in e.get_section_by_name(".symtab").iter_symbols():
    if s.name:
        sym[s.name] = s["st_value"]

uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
uc.mem_map(0x90000000, 0x800000)
uc.mem_map(0x24000000, 0x100000)
uc.mem_map(0x20000000, 0x20000)
uc.mem_write(0x90000000, b"\xff" * 0x800000)
for seg in e.iter_segments():
    if seg["p_type"] != "PT_LOAD":
        continue
    data = seg.data()
    for addr in {seg["p_vaddr"], seg["p_paddr"]}:
        try:
            uc.mem_write(addr, data)
        except UcError:
            pass
image = open(image_path, "rb").read()
uc.mem_write(image_base, image)

STOP = 0x20000100
# the bootloader's trampoline (Config::TrampolineOrigin): libc functions of the userland
TRAMP, STUBS = 0x0807FC00, 0x20001000
uc.mem_map(0x08070000, 0x10000)
NAMES = ["suspend", "erase", "write", "memcmp", "memcpy", "memmove", "memset", "strchr", "strcmp", "strlcat", "strlcpy", "strlen", "strncmp"]
for i in range(len(NAMES)):
    uc.mem_write(TRAMP + 4 * i, struct.pack("<I", (STUBS + 4 * i) | 1))
    uc.mem_write(STUBS + 4 * i, b"\x70\x47\x00\xbf")  # bx lr
def cstr(a):
    out = b""
    while True:
        c = bytes(uc.mem_read(a, 64)); i = c.find(b"\0")
        if i >= 0: return out + c[:i]
        out += c; a += 64
def libc(i):
    r = [uc.reg_read(x) for x in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2)]
    n = NAMES[i]
    if n == "strcmp": a, b = cstr(r[0]), cstr(r[1]); return (a > b) - (a < b)
    if n == "strncmp": a, b = cstr(r[0])[:r[2]], cstr(r[1])[:r[2]]; return (a > b) - (a < b)
    if n == "strlen": return len(cstr(r[0]))
    if n == "memcmp": a, b = bytes(uc.mem_read(r[0], r[2])), bytes(uc.mem_read(r[1], r[2])); return (a > b) - (a < b)
    if n in ("memcpy", "memmove"): uc.mem_write(r[0], bytes(uc.mem_read(r[1], r[2]))); return r[0]
    if n == "memset": uc.mem_write(r[0], bytes([r[1] & 255]) * r[2]); return r[0]
    if n == "strchr":
        s_ = cstr(r[0]); k = s_.find(bytes([r[1] & 255])); return r[0] + k if k >= 0 else 0
    raise RuntimeError(n)
uc.mem_write(STOP, b"\xfe\xe7")  # b .
ef_read = sym["ef_read.lto_priv.0"]
calls = []
PR = "pack_refresh.lto_priv.0" if "pack_refresh.lto_priv.0" in sym else "pack_refresh"
FILE = b"\0# MZ Play : sauvegarde (ne pas modifier)\nT=0\nM=0\nC=1\nF=\"tetris,snake\"\n\0"

def hook(uc, addr, size, data):
    if STUBS <= addr < STUBS + 4 * len(NAMES):
        uc.reg_write(UC_ARM_REG_R0, libc((addr - STUBS) // 4) & 0xffffffff)
    if addr == ef_read & ~1:
        name = cstr(uc.reg_read(UC_ARM_REG_R0)).decode()
        calls.append(name)
        if name == "mzplay.py" and FILE:
            uc.mem_write(0x20002000, FILE)
            uc.mem_write(uc.reg_read(UC_ARM_REG_R1), struct.pack("<I", len(FILE)))
            uc.reg_write(UC_ARM_REG_R0, 0x20002000)
        else:
            uc.reg_write(UC_ARM_REG_R0, 0)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))
    if addr == STOP:
        uc.emu_stop()

def invalid(uc, access, addr, size, value, data):
    print(f"accès invalide {addr:#x} (pc {uc.reg_read(UC_ARM_REG_PC):#x})")
    return False

uc.hook_add(UC_HOOK_CODE, hook)
uc.hook_add(UC_HOOK_MEM_INVALID, invalid)

def call(name):
    uc.reg_write(UC_ARM_REG_SP, 0x20018000)
    uc.reg_write(UC_ARM_REG_LR, STOP | 1)
    uc.emu_start(sym[name] | 1, 0, count=50_000_000)
    return uc.reg_read(UC_ARM_REG_R0)

rd = lambda name: struct.unpack("<i", uc.mem_read(sym[name], 4))[0]
n = call("sti_apps_scan.constprop.0")
uc.mem_write(sym["apps_n.lto_priv.0"], struct.pack("<i", n))
print("apps trouvées :", n)
apps = sym["apps.lto_priv.0"]
for i in range(n):
    name_p, entry, size, start = struct.unpack("<4I", uc.mem_read(apps + 16 * i, 16))
    name = bytes(uc.mem_read(name_p, 24)).split(b"\0")[0]
    print(f"  {name!r} start={start:#x} size={size:#x}")
call(PR)
print("pack_app =", rd([k for k in sym if k.startswith("pack_app")][0]), " pack_n =", rd([k for k in sym if k.startswith("pack_n")][0]), " appels :", calls)
for name in ("sti_count_games",):
    if name in sym:
        uc.reg_write(UC_ARM_REG_R0, 0)
        uc.reg_write(UC_ARM_REG_SP, 0x20018000); uc.reg_write(UC_ARM_REG_LR, STOP | 1)
        uc.emu_start(sym[name] | 1, 0, count=50_000_000)
        print(name, "(jeux) =", uc.reg_read(UC_ARM_REG_R0))

L = sym["l.6"]
for favs in (0, 1):
    call(PR)
    uc.mem_write(L, b"\0" * 0x1c0)
    uc.mem_write(L, bytes([1, favs, 0]))
    call("build_list.constprop.0")
    n = struct.unpack("<i", uc.mem_read(L + 420, 4))[0]
    items = struct.unpack("<%di" % n, uc.mem_read(L + 4, 4 * n)) if n else ()
    print("tuile", "Favoris" if favs else "Jeux", ": n =", n, "éléments", list(items)[:25])
