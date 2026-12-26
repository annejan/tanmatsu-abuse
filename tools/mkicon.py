#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Draws the app's icons (metadata/icon16.png, icon32.png, icon64.png): a cone
# of light in a dark shaft, two eyes in it and a cross-hair. Own art, nothing
# from the game. Run from the repository root.
from PIL import Image, ImageDraw

S = 16  # drawn at 64 units, S times as large, then made small

img = Image.new("RGBA", (64 * S, 64 * S), (0, 0, 0, 0))
mask = Image.new("L", img.size, 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, 64 * S - 1, 64 * S - 1), 10 * S, fill=255)

room = Image.new("RGBA", img.size, (16, 17, 22, 255))
d = ImageDraw.Draw(room)
for y in range(0, 64, 16):  # wall plates
    for x in range(-8 if y % 32 else 0, 64, 16):
        d.rectangle((x * S, y * S, (x + 15) * S, (y + 15) * S), fill=(27, 29, 37, 255))
light = Image.new("RGBA", img.size, (0, 0, 0, 0))
e = ImageDraw.Draw(light)
e.polygon([(32 * S, -6 * S), (-4 * S, 64 * S), (68 * S, 64 * S)], fill=(205, 60, 36, 120))
e.polygon([(32 * S, -6 * S), (12 * S, 64 * S), (52 * S, 64 * S)], fill=(255, 128, 60, 110))
room.alpha_composite(light)
d = ImageDraw.Draw(room)
d.rectangle((0, 56 * S, 64 * S, 64 * S), fill=(60, 62, 74, 255))
d.rectangle((0, 56 * S, 64 * S, 58 * S), fill=(130, 134, 150, 255))
# the thing on the floor
d.polygon([(x * S, y * S) for x, y in ((12, 56), (18, 40), (32, 33), (46, 40), (52, 56))], fill=(9, 9, 13, 255))
for x in (22, 36):
    d.polygon([(x * S, 44 * S), ((x + 6) * S, 47 * S), (x * S, 49 * S)] if x < 32 else
              [((x + 6) * S, 44 * S), (x * S, 47 * S), ((x + 6) * S, 49 * S)], fill=(255, 226, 90, 255))
# the cross-hair
w = (240, 244, 255, 255)
d.ellipse((21 * S, 8 * S, 43 * S, 30 * S), outline=w, width=int(2.6 * S))
for box in ((31, 3, 33, 13), (31, 25, 33, 35), (16, 18, 26, 20), (38, 18, 48, 20)):
    d.rectangle([v * S for v in box], fill=w)
img.paste(room, (0, 0), mask)

for size in (16, 32, 64):
    img.resize((size, size), Image.LANCZOS).save(f"metadata/icon{size}.png")
