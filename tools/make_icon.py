# SPDX-License-Identifier: GPL-3.0-or-later
# GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
# Generates src/GoodNewsScreenSaver.ico: a rising sun over a news card.
import math
import os
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "src", "GoodNewsScreenSaver.ico")

S = 1024  # draw large, scale down
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))

# background: rounded square with a sunrise gradient
grad = Image.new("RGBA", (S, S))
top, bottom = (28, 26, 74), (222, 110, 90)
gd = ImageDraw.Draw(grad)
for y in range(S):
    t = y / (S - 1)
    gd.line((0, y, S, y), fill=tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)) + (255,))
mask = Image.new("L", (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle((24, 24, S - 24, S - 24), radius=200, fill=255)
img.paste(grad, (0, 0), mask)
d = ImageDraw.Draw(img)

# sun with rays
cx, cy, r = S // 2, 430, 150
sun = (255, 200, 87, 255)
for i in range(12):
    a = i * math.pi / 6
    x0, y0 = cx + math.cos(a) * (r + 45), cy + math.sin(a) * (r + 45)
    x1, y1 = cx + math.cos(a) * (r + 120), cy + math.sin(a) * (r + 120)
    d.line((x0, y0, x1, y1), fill=sun, width=46)
d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=sun)

# news card in front of the sun
card = (250, 246, 238, 255)
d.rounded_rectangle((170, 560, S - 170, S - 130), radius=60, fill=card)
ink = (60, 52, 90, 255)
d.rounded_rectangle((240, 630, S - 240, 690), radius=30, fill=ink)
for i, w in enumerate((S - 480, S - 560, S - 640)):
    y = 740 + i * 52
    d.rounded_rectangle((240, y, 240 + w, y + 26), radius=13, fill=(150, 140, 170, 255))

sizes = [16, 24, 32, 48, 64, 128, 256]
imgs = [img.resize((z, z), Image.LANCZOS) for z in sizes]
imgs[-1].save(OUT, format="ICO", sizes=[(z, z) for z in sizes], append_images=imgs[:-1])
imgs[-1].save("/tmp/icon_preview.png")
