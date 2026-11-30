#!/usr/bin/env python3
"""The "Chess" animated wallpaper of MZ, from a video (firmware/v2/assets/chess.mp4).

The video is portrait (576x1024): two hands, still, on black, and a pawn between them. Its
band with the hands and the pawn is kept at the screen's width, with its proportions
(320 x 97), in the middle of the screen. The hands are stored once, without the pawn. The
pawn is stored once too, upright (the video's first frame), at twice the screen's resolution:
the calculator turns it on itself, without end (firmware/v2/src/gfx_adapt.c, draw_chess), so
the animation costs a few kilobytes instead of a copy of every frame.

The hands' rows are stored as spans of non-black pixels: [number of spans] then for each span
[x (2 bytes)] [length (1 byte)] [colour indices]. The pawn is a plain grid of colour indices
(0: nothing). One palette of 255 colours (index 0 is black) for both.

The "Mains MZ" wallpaper is the same hands with the MZ logo (firmware/v2/assets/mz-logo.png,
glowing white on black) turning in the pawn's place, as big as the room between the hands
allows.

Output: firmware/v2/src/chess_wallpaper.inc (and, with --preview DIR, GIFs of the 320x240
results as the calculator draws them: chess.gif, mz-hands.gif).

  python3 userland/tools/make_chess_wallpaper.py [video] [--logo PNG] [--preview DIR]
"""
import argparse
import math
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

PROJECT = Path(__file__).resolve().parents[2]
OUT = PROJECT / "firmware" / "v2" / "src" / "chess_wallpaper.inc"
SCREEN_W, SCREEN_H = 320, 240
BAND_Y0, BAND_Y1 = 428, 602   # the band of the video with the hands and the pawn
BLACK = 14                    # darker than this (luminance) is the black background
STEPS = 128                   # angles of a turn
TURN_MS = 8000                # one turn of the pawn (slow)


def video_frames(video, tmp, fps=15):
    subprocess.run(["ffmpeg", "-v", "error", "-i", str(video), "-vf", f"fps={fps}", f"{tmp}/%04d.png"], check=True)
    return [Image.open(f).convert("RGB") for f in sorted(Path(tmp).glob("*.png"))]


def band(im, width):
    b = im.crop((0, BAND_Y0, im.width, BAND_Y1))
    return b.resize((width, round(b.height * width / b.width)), Image.LANCZOS)


def moving_box(images):
    box = None
    for a, b in zip(images, images[1:]):
        d = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 30 else 0).getbbox()
        if d:
            box = d if box is None else (min(box[0], d[0]), min(box[1], d[1]), max(box[2], d[2]), max(box[3], d[3]))
    return box


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def encode_row(indices):
    spans, x, width = [], 0, len(indices)
    while x < width:
        if indices[x] == 0:
            x += 1
            continue
        start = x
        while x < width and indices[x] != 0 and x - start < 255:
            x += 1
        spans.append((start, indices[start:x]))
    assert len(spans) < 256
    out = bytearray([len(spans)])
    for start, run in spans:
        out += start.to_bytes(2, "little") + bytes([len(run)]) + bytes(run)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("video", nargs="?", default=str(PROJECT / "firmware" / "v2" / "assets" / "chess.mp4"))
    ap.add_argument("--logo", default=str(PROJECT / "firmware" / "v2" / "assets" / "mz-logo.png"))
    ap.add_argument("--preview")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        frames = video_frames(a.video, tmp)
    small = [band(f, SCREEN_W) for f in frames]
    band_w, band_h = small[0].size
    x0, y0, x1, y1 = moving_box(small)  # where the pawn moves (screen scale)

    # the hands, without the pawn
    hands = small[0].copy()
    hands.paste((0, 0, 0), (x0 - 2, y0 - 2, x1 + 2, y1 + 2))
    # the upright pawn of the first frame, at twice the screen's scale
    big = band(frames[0], 2 * SCREEN_W)
    lum = big.convert("L").point(lambda v: 255 if v > BLACK else 0)
    pawn_box = lum.crop((2 * x0 - 4, 2 * y0 - 4, 2 * x1 + 4, 2 * y1 + 4)).getbbox()
    px0, py0 = 2 * x0 - 4 + pawn_box[0], 2 * y0 - 4 + pawn_box[1]
    pawn = big.crop((px0, py0, 2 * x0 - 4 + pawn_box[2], 2 * y0 - 4 + pawn_box[3]))
    sw, sh = pawn.size
    # it turns around its middle: where it is on the screen (band coordinates)
    cx, cy = round((px0 + sw / 2) / 2), round((py0 + sh / 2) / 2)
    radius = math.ceil(math.hypot(sw, sh) / 4) + 1

    # the room around (cx, cy): up to the hands, inside the band
    lit_hands = hands.convert("L").load()
    room = min(cy, band_h - 1 - cy)
    for y in range(band_h):
        for x in range(band_w):
            if lit_hands[x, y] > BLACK:
                room = min(room, int(math.hypot(x - cx, y - cy)) - 2)
    # the MZ logo with its glow, at twice the screen's scale, its diagonal within the room
    logo = Image.open(a.logo).convert("RGB")
    logo = logo.crop(logo.convert("L").point(lambda v: 255 if v > BLACK else 0).getbbox())
    k = 4 * (room - 1) / math.hypot(*logo.size)
    logo = logo.resize((max(1, int(logo.width * k)), max(1, int(logo.height * k))), Image.LANCZOS)
    lw, lh = logo.size
    logo_radius = math.ceil(math.hypot(lw, lh) / 4) + 1
    assert logo_radius <= room + 1, (logo_radius, room)

    # one palette for the hands, the pawn and the logo: index 0 is black
    sheet = Image.new("RGB", (max(band_w, sw, lw), band_h + sh + lh))
    sheet.paste(hands, (0, 0))
    sheet.paste(pawn, (0, band_h))
    sheet.paste(logo, (0, band_h + sh))
    mask = sheet.convert("L").point(lambda v: 255 if v > BLACK else 0)
    lit = Image.new("RGB", sheet.size)
    lit.paste(sheet, (0, 0), mask)
    q = lit.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = q.getpalette()[:255 * 3]
    qi, mi, sheet_w = q.tobytes(), mask.tobytes(), sheet.width
    index = lambda x, y: 0 if mi[y * sheet_w + x] == 0 else qi[y * sheet_w + x] + 1
    palette = [0] + [rgb565(pal[3 * i], pal[3 * i + 1], pal[3 * i + 2]) for i in range(255)]

    data, rows = bytearray(), []
    for y in range(band_h):
        rows.append(len(data))
        data += encode_row(bytes(index(x, y) for x in range(band_w)))
    sprite = bytes(index(x, band_h + y) for y in range(sh) for x in range(sw))
    logo_sprite = bytes(index(x, band_h + sh + y) for y in range(lh) for x in range(lw))
    sines = [round(16384 * math.sin(2 * math.pi * i / STEPS)) for i in range(STEPS)]

    band_y = (SCREEN_H - band_h) // 2
    assert 0 <= cy - radius and cy + radius <= band_h, "the turning pawn leaves the band"
    lines = [
        "/* MZ's \"Chess\" and \"Mains MZ\" animated wallpapers: made by userland/tools/make_chess_wallpaper.py",
        " * from firmware/v2/assets/chess.mp4 and mz-logo.png. Do not edit. */",
        f"#define CHESS_W {band_w}",
        f"#define CHESS_H {band_h}",
        f"#define CHESS_Y {band_y}",
        f"#define CHESS_CX {cx}          /* the pawn turns around (CHESS_CX, CHESS_CY) of the band */",
        f"#define CHESS_CY {cy}",
        f"#define CHESS_R {radius}           /* and stays within this distance of it */",
        f"#define CHESS_SW {sw}          /* the pawn, upright, at twice the screen's scale */",
        f"#define CHESS_SH {sh}",
        f"#define LOGO_SW {lw}          /* the MZ logo, at twice the screen's scale */",
        f"#define LOGO_SH {lh}",
        f"#define LOGO_R {logo_radius}",
        f"#define CHESS_STEPS {STEPS}       /* angles of a turn */",
        f"#define CHESS_STEP_MS {TURN_MS // STEPS}",
        "static const uint16_t chess_palette[256] = {" + ",".join(f"0x{c:04x}" for c in palette) + "};",
        "static const int16_t chess_sin[CHESS_STEPS] = {" + ",".join(map(str, sines)) + "};",
        "static const uint16_t chess_rows[CHESS_H] = {" + ",".join(map(str, rows)) + "};",
        f"static const uint8_t chess_hands[{len(data)}] = {{",
    ]
    for i in range(0, len(data), 40):
        lines.append(",".join(str(b) for b in data[i:i + 40]) + ",")
    lines.append("};")
    lines.append("static const uint8_t chess_pawn[CHESS_SW * CHESS_SH] = {")
    for i in range(0, len(sprite), 40):
        lines.append(",".join(str(b) for b in sprite[i:i + 40]) + ",")
    lines.append("};")
    lines.append("static const uint8_t chess_logo[LOGO_SW * LOGO_SH] = {")
    for i in range(0, len(logo_sprite), 40):
        lines.append(",".join(str(b) for b in logo_sprite[i:i + 40]) + ",")
    lines.append("};")
    OUT.write_text("\n".join(lines) + "\n")
    size = 512 + 2 * STEPS + 2 * band_h + len(data) + len(sprite) + len(logo_sprite)
    print(f"{OUT.relative_to(PROJECT)}: mains {band_w}x{band_h} à y={band_y} ({len(data)} octets), "
          f"pion {sw}x{sh} rayon {radius}, logo {lw}x{lh} rayon {logo_radius} (place {room}) autour de ({cx},{cy}), "
          f"{size} octets au total")

    if a.preview:
        # the same drawing as draw_chess() in C, for the GIFs
        colors = [((c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3) for c in palette]
        out = Path(a.preview)
        out.mkdir(parents=True, exist_ok=True)
        for name, spr, w, h, r in (("chess", sprite, sw, sh, radius), ("mz-hands", logo_sprite, lw, lh, logo_radius)):
            shots = []
            for step in range(0, STEPS, 2):
                img = Image.new("RGB", (SCREEN_W, SCREEN_H))
                px = img.load()
                for y in range(band_h):
                    o = rows[y]
                    n = data[o]; o += 1
                    for _ in range(n):
                        x, k = data[o] | data[o + 1] << 8, data[o + 2]; o += 3
                        for j in range(k):
                            px[x + j, band_y + y] = colors[data[o + j]]
                        o += k
                sn, cs = sines[step], sines[(step + STEPS // 4) % STEPS]
                for dy in range(-r, r + 1):
                    for dx in range(-r, r + 1):
                        sx = ((cs * dx + sn * dy) >> 13) + w // 2
                        sy = ((-sn * dx + cs * dy) >> 13) + h // 2
                        if 0 <= sx < w and 0 <= sy < h and spr[sy * w + sx]:
                            px[cx + dx, band_y + cy + dy] = colors[spr[sy * w + sx]]
                shots.append(img)
            shots[0].save(out / f"{name}.gif", save_all=True, append_images=shots[1:], duration=2 * TURN_MS // STEPS, loop=0)
            shots[0].save(out / f"{name}.png")


if __name__ == "__main__":
    main()
