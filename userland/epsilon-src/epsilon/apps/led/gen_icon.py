#!/usr/bin/env python3
"""Draws the LED app icon in the style of the official icons (55 x 56,
rounded square, flat colours): a light-emitting diode with its two legs
and rays, yellow on grey (light theme) and lilac on navy (dark theme).

Usage: gen_icon.py <light.png> <dark.png>   (needs Pillow)"""
import math
import sys

from PIL import Image, ImageDraw

W, H, SS = 55, 56, 8


def icon(bg, main, light, leg):
    img = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    s = lambda v: int(v * SS)
    d.rounded_rectangle([0, 0, s(W), s(H)], radius=s(11), fill=bg)
    cx = 27.5
    # rays
    for k in range(7):
        a = math.radians(-180 + k * 30)
        r0, r1 = 17, 23
        p0 = (cx + r0 * math.cos(a), 22 + r0 * math.sin(a))
        p1 = (cx + r1 * math.cos(a), 22 + r1 * math.sin(a))
        d.line([(s(p0[0]), s(p0[1])), (s(p1[0]), s(p1[1]))], fill=main, width=s(2.6))
        for p in (p0, p1):
            d.ellipse([s(p[0] - 1.3), s(p[1] - 1.3), s(p[0] + 1.3), s(p[1] + 1.3)], fill=main)
    # legs
    d.rectangle([s(21.5), s(36), s(24.5), s(50)], fill=leg)
    d.rectangle([s(30.5), s(36), s(33.5), s(46)], fill=leg)
    # the diode: dome + rim
    d.rounded_rectangle([s(16), s(14), s(39), s(37)], radius=s(11.5), fill=main)
    d.rectangle([s(16), s(25), s(39), s(37)], fill=main)
    d.rounded_rectangle([s(13), s(34), s(42), s(39)], radius=s(1.5), fill=main)
    d.ellipse([s(20), s(17), s(26), s(26)], fill=light)
    return img.resize((W, H), Image.LANCZOS)


icon((65, 65, 71, 255), (255, 183, 52, 255), (255, 233, 180, 255),
     (176, 176, 186, 255)).save(sys.argv[1])
icon((42, 29, 91, 255), (146, 150, 246, 255), (214, 216, 255, 255),
     (120, 108, 180, 255)).save(sys.argv[2])
