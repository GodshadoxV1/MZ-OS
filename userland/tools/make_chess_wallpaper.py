#!/usr/bin/env python3
"""The "Chess" animated wallpaper of MZ, from a video (firmware/v2/assets/chess.mp4).

The video is portrait (576x1024): two hands, still, on black, and a pawn turning between
them. Its band with the hands and the pawn is kept at the screen's width, with its
proportions (320 x 97), in the middle of the screen. The hands are stored once; the
pawn's box, for each frame (15 per second, as long as the video). Everything shares one
palette of 255 colours (index 0 is black, not stored).

A row is stored as spans of non-black pixels: [number of spans] then for each span
[x (2 bytes)] [length (1 byte)] [colour indices]. Each row's offset is in a table.

Output: firmware/v2/src/chess_wallpaper.inc (and, with --preview DIR, a GIF of the
320x240 result).

  python3 userland/tools/make_chess_wallpaper.py [video] [--preview DIR]
"""
import argparse
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

PROJECT = Path(__file__).resolve().parents[2]
OUT = PROJECT / "firmware" / "v2" / "src" / "chess_wallpaper.inc"
SCREEN_W, SCREEN_H = 320, 240
BAND_Y0, BAND_Y1 = 428, 602   # the band of the video with the hands and the pawn
FPS = 15
BLACK = 14                    # darker than this (luminance) is the black background


def frames(video, tmp):
    subprocess.run(["ffmpeg", "-v", "error", "-i", str(video), "-vf", f"fps={FPS}", f"{tmp}/%04d.png"], check=True)
    out = []
    for f in sorted(Path(tmp).glob("*.png")):
        im = Image.open(f).convert("RGB")
        band = im.crop((0, BAND_Y0, im.width, BAND_Y1))
        h = round(band.height * SCREEN_W / band.width)
        out.append(band.resize((SCREEN_W, h), Image.LANCZOS))
    return out


def moving_box(images):
    box = None
    for a, b in zip(images, images[1:]):
        d = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 30 else 0).getbbox()
        if d:
            box = d if box is None else (min(box[0], d[0]), min(box[1], d[1]), max(box[2], d[2]), max(box[3], d[3]))
    x0, y0, x1, y1 = box
    return (max(0, x0 - 2), max(0, y0 - 2), min(images[0].width, x1 + 2), min(images[0].height, y1 + 2))


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def encode_row(indices, width):
    """Spans of non-zero indices of one row."""
    spans, x = [], 0
    while x < width:
        if indices[x] == 0:
            x += 1
            continue
        start = x
        while x < width and indices[x] != 0 and x - start < 255:
            x += 1
        spans.append((start, indices[start:x]))
    out = bytearray([len(spans)])
    for start, run in spans:
        out += start.to_bytes(2, "little") + bytes([len(run)]) + bytes(run)
    assert len(spans) < 256
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("video", nargs="?", default=str(PROJECT / "firmware" / "v2" / "assets" / "chess.mp4"))
    ap.add_argument("--preview")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        images = frames(a.video, tmp)
    band_w, band_h = images[0].size
    box = moving_box(images)
    px, py, pw, ph = box[0], box[1], box[2] - box[0], box[3] - box[1]
    background = images[0].copy()
    background.paste((0, 0, 0), box)  # the pawn's box is drawn by each frame
    pawns = [im.crop(box) for im in images]

    # one palette for the whole animation: index 0 is black
    sheet = Image.new("RGB", (band_w, band_h + ph * len(pawns)))
    sheet.paste(background, (0, 0))
    for i, p in enumerate(pawns):
        sheet.paste(p, (0, band_h + i * ph))
    mask = sheet.convert("L").point(lambda v: 255 if v > BLACK else 0)
    lit = Image.new("RGB", sheet.size)
    lit.paste(sheet, (0, 0), mask)
    q = lit.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = q.getpalette()[:255 * 3]
    # index i of q -> i + 1; black pixels -> 0
    qi = bytearray(q.tobytes())
    mi = mask.tobytes()
    idx = bytes(0 if mi[k] == 0 else qi[k] + 1 for k in range(len(qi)))
    palette = [0] + [rgb565(pal[3 * i], pal[3 * i + 1], pal[3 * i + 2]) for i in range(255)]

    def rows(y0, x0, w, h):
        return [encode_row(idx[(y0 + y) * band_w + x0:(y0 + y) * band_w + x0 + w], w) for y in range(h)]

    data = bytearray()
    bg_rows = []
    for r in rows(0, 0, band_w, band_h):
        bg_rows.append(len(data))
        data += r
    frame_starts, frame_rows = [], []
    for f in range(len(pawns)):
        frame_starts.append(len(data))
        for r in rows(band_h + f * ph, 0, pw, ph):
            frame_rows.append(len(data) - frame_starts[-1])
            data += r
    assert max(frame_rows) < 65536

    band_y = (SCREEN_H - band_h) // 2
    lines = [
        "/* MZ's \"Chess\" animated wallpaper: made by userland/tools/make_chess_wallpaper.py",
        " * from firmware/v2/assets/chess.mp4. Do not edit. */",
        f"#define CHESS_W {band_w}",
        f"#define CHESS_H {band_h}",
        f"#define CHESS_Y {band_y}",
        f"#define CHESS_PX {px}",
        f"#define CHESS_PY {py}",
        f"#define CHESS_PW {pw}",
        f"#define CHESS_PH {ph}",
        f"#define CHESS_FRAMES {len(pawns)}",
        f"#define CHESS_FRAME_MS {round(1000 / FPS)}",
        "static const uint16_t chess_palette[256] = {" + ",".join(f"0x{c:04x}" for c in palette) + "};",
        "static const uint32_t chess_bg_rows[CHESS_H] = {" + ",".join(map(str, bg_rows)) + "};",
        "static const uint32_t chess_frames[CHESS_FRAMES] = {" + ",".join(map(str, frame_starts)) + "};",
        "static const uint16_t chess_frame_rows[CHESS_FRAMES * CHESS_PH] = {",
    ]
    for i in range(0, len(frame_rows), 32):
        lines.append(",".join(map(str, frame_rows[i:i + 32])) + ",")
    lines.append("};")
    lines.append(f"static const uint8_t chess_data[{len(data)}] = {{")
    for i in range(0, len(data), 40):
        lines.append(",".join(str(b) for b in data[i:i + 40]) + ",")
    lines.append("};")
    OUT.write_text("\n".join(lines) + "\n")
    size = len(data) + 512 + 4 * band_h + 4 * len(pawns) + 2 * len(frame_rows)
    print(f"{OUT.relative_to(PROJECT)}: {len(pawns)} images à {FPS}/s, bande {band_w}x{band_h} à y={band_y}, "
          f"pion {pw}x{ph} à ({px},{py}), {size // 1024} Ko")

    if a.preview:
        out = Path(a.preview)
        out.mkdir(parents=True, exist_ok=True)
        shots = []
        colors = [((c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3) for c in palette]
        def draw(rows_offsets, base, x0, y0, w, h, img):
            for y in range(h):
                o = base + rows_offsets[y]
                n = data[o]; o += 1
                for _ in range(n):
                    x = data[o] | data[o + 1] << 8; k = data[o + 2]; o += 3
                    for j in range(k):
                        img.putpixel((x0 + x + j, y0 + y), colors[data[o + j]])
                    o += k
        for f in range(0, len(pawns), 3):
            img = Image.new("RGB", (SCREEN_W, SCREEN_H))
            draw(bg_rows, 0, 0, band_y, band_w, band_h, img)
            draw(frame_rows[f * ph:(f + 1) * ph], frame_starts[f], px, band_y + py, pw, ph, img)
            shots.append(img)
        shots[0].save(out / "chess.gif", save_all=True, append_images=shots[1:], duration=round(3000 / FPS), loop=0)
        shots[0].save(out / "chess.png")


if __name__ == "__main__":
    main()
