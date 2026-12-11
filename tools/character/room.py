#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Bake her little room: the one picture behind her, and what the firmware needs to light it.

    python tools/character/room.py --picture <room_evening.png> [--tree <tree.png>] [--out sdk/themes/xiaotai_theme_character/assets/room.dat]

The picture is painted as an evening, with the desk lamp and the string of lights on. It is cut and
scaled to the page (1024 x 600) and kept as one byte a pixel and a palette of 256 colours: 0.6 MB that
stay in flash, behind the firmware's image with her pack, and are read a row at a time as they are
drawn. Nothing of it is held in memory but the palette and a few small tables.

The light is never painted again: the firmware works out each light (dark, the lamp, the lamp and the
string, late at night, the morning) from this one picture, by its colours (a palette is recoloured,
not the pixels) and by a few shapes this file gives:

  - the lamp's glow, a round spot about the lamp, as two rows of weights whose product it is;
  - the window, whose outside turns to the morning sky, as two such rows;
  - the string of lights along the top of the shelf: a small rectangle of weights, how much of each
    pixel is a bulb's light, which stays lit as painted while the string is on;
  - the row of the desk's top edge: what lies below it is in front of her.

File (little-endian): a 64-byte head, then the palette (256 x RGB), the lamp's weights across and
down, the window's across and down (a byte each, 255 = all), the bulbs' rectangle of weights and the
pixels, row after row. The head:

   0  "XTRM", version (u16), head size (u16)
   8  width, height, desk_y (u16)
  14  lamp_x, lamp_y (u16)
  18  bulbs: x, y, width, height (u16); the string lights up from bulbs_left to bulbs_right (u16)
  30  the window's outside: x, y, width, height of its rectangle (u16; 0: the room has none)
  38  bytes of the extras after the pixels (u32), CRC-32 of them (u32)
  46  (reserved, zero) up to 56
  56  bytes after the head up to the extras (u32), CRC-32 of them (u32)

The extras (a firmware that does not know them reads the room as before): what the days bring to the room.

  - a head of eight u16: the moon in the window (x, y, radius); the corner from which the lit windows of
    the houses outside are (x, y: right of and below it the warm bright colours of the outside are
    their lights at night, not the sky); how many things follow; two of padding;
  - the outside, as seen through the glass: one bit a pixel of the rectangle above (bit x % 8 of byte
    x / 8 of its row), the panes between the frame and the curtains, less the plant on the sill, padded
    to four bytes. The firmware gives it the colours of the hour and the season, a moon at night, snow
    on a winter night;
  - the things that stand in the room on some days: kind, x, y, width, height and a pad (u16 each), the
    pixels as RGB565, then their opacity (a byte each), padded to four bytes. Kind 1 is a 福 on the
    window's glass (the Spring Festival), 2 a little Christmas tree on the bookshelf (from --tree;
    without it there is none). Kind 3 is no picture but where the houses outside are (opacity only,
    no pixels): the firmware gives them the plain colours of a house by day, not the trees' green or
    gold, which the painted evening (all one purple) cannot tell apart.
"""

import argparse
import struct
import zlib
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

W, H = 1024, 600
# The picture as it was generated (1536 x 1024): the mug on the desk is painted over with the bare desk beside
# it (there will be her own cup, in front of her), then the bottom is cut so that the room fills the page.
MUG_HOLE, MUG_SHIFT = (12, 786, 212, 940), 210
CROP = (0, 0, 1536, 900)
DESK_SOURCE_Y = 805                         # the desk's top edge in the picture as generated
LAMP, LAMP_R = (930, 470), 150              # on the page
WINDOW = (250, 470, 12)                     # its outside: left of x, above y, its edge softened by this much
SHELF = (780, 250, 300)                     # where the string hangs: right of x, between these rows
VERSION, HEAD = 1, 64
# The glass of the window on the page, drawn by hand on the picture: the inner edges of the two curtains, top to
# bottom; the bars of the frame between the panes; the plant on the sill (its leaves found by their colour, inside
# PLANT), and its pot.
CURTAIN_LEFT = [(56, 69), (52, 100), (48, 130), (44, 160), (40, 190), (28, 230), (23, 250), (15, 270), (11, 290),
                (11, 322), (15, 360), (20, 410)]
CURTAIN_RIGHT = [(146, 69), (147, 100), (150, 130), (159, 160), (163, 190), (173, 230), (176, 250), (187, 270),
                 (187, 290), (186, 322), (186, 360), (181, 400), (181, 410)]
BARS = [(103, 60, 115, 420), (0, 211, 255, 224)]
PLANT, POT = (12, 332, 126, 440), (32, 385, 86, 440)
MOON = (78, 112, 10)                        # where the moon stands in the window, and its radius
CITY = (128, 322)                           # the houses' lit windows: right of and below this (above it, in
                                            # the corner, is the sunset sky over their roofs)
FU = (145, 262, 46)                         # the 福 on the glass: its middle, its height (a square on its corner);
                                            # the lower right pane, clear of the page's left arrow and the roofs
TREE = (873, 283, 42)                       # the tree on the bookshelf, between the plant and the picture: the middle
                                            # of its foot, its width
FONT = Path(__file__).resolve().parents[2] / "components/xiaotai_lvgl/fonts/source/NotoSansSC[wght].ttf"
KIND_FU, KIND_TREE, KIND_TOWN = 1, 2, 3
# The houses outside, drawn by hand on the page: the upper storey's roof, the chimney, down the curtain, round the
# bushes at their foot, the lower roof's slanted end and its top, the upper eave's tip (the bushes and the trees to
# their left stay trees). Its edge follows the painted roofs: a roof's edge left outside takes the trees' colours of
# the season (a gold rim in autumn, a pale one in spring).
HOUSES = [(152, 311), (165, 303), (178, 296), (189, 293), (189, 410), (168, 410), (165, 380), (150, 372), (133, 372),
          (131, 346), (128, 344), (128, 340), (142, 331), (156, 331), (156, 315), (152, 314)]


def without_mug(room):
    """The mug and its shadow, filled from the desk and wall just beside them: the same rows (the grain of the wood
    runs across), each corrected so that it meets the picture on both sides (the light falls off towards the edge)."""
    a = np.asarray(room, np.float32).copy()
    x0, y0, x1, y1 = MUG_HOLE
    patch = a[y0:y1, x0 + MUG_SHIFT:x1 + MUG_SHIFT].copy()
    left = a[y0:y1, x0 - 6:x0].mean(axis=1) - a[y0:y1, x0 + MUG_SHIFT - 6:x0 + MUG_SHIFT].mean(axis=1)
    right = a[y0:y1, x1:x1 + 6].mean(axis=1) - a[y0:y1, x1 + MUG_SHIFT:x1 + MUG_SHIFT + 6].mean(axis=1)
    t = np.linspace(0.0, 1.0, x1 - x0, dtype=np.float32)[None, :, None]
    a[y0:y1, x0:x1] = patch + left[:, None, :] * (1 - t) + right[:, None, :] * t
    return Image.fromarray(a.clip(0, 255).astype(np.uint8))


def picture(path):
    room = without_mug(Image.open(path).convert("RGB"))
    return room.crop(CROP).resize((W, H), Image.LANCZOS)


def blurred_step(n, edge, blur):
    """1 before `edge`, 0 after it, the step softened as a Gaussian blur of `blur` softens it."""
    line = np.zeros((1, n), np.uint8)
    line[0, :edge] = 255
    soft = Image.fromarray(np.repeat(line, 3, axis=0)).filter(ImageFilter.GaussianBlur(blur))
    return np.asarray(soft, np.uint8)[1]


def bulbs(rgb):
    """How much of each pixel along the shelf's top is a bulb's light (0..1), as the mock-ups had it."""
    room = rgb.astype(np.float32) / 255.0
    lum = room.mean(axis=2)
    yy, xx = np.mgrid[0:H, 0:W]
    lit = np.clip((lum - 0.80) * 8, 0, 1) * np.clip((room[..., 0] - room[..., 2]) * 6, 0, 1)
    lit *= (xx >= SHELF[0]) & (yy >= SHELF[1]) & (yy <= SHELF[2])
    halo = np.asarray(Image.fromarray((lit * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(3)), np.float32)
    return np.maximum(lit, halo / 255.0 * 0.8)


def outside(room):
    """Which pixels of the page are the world outside, seen through the glass (a bool array)."""
    from PIL import ImageDraw
    mask = Image.new("L", (W, H), 0)
    draw = ImageDraw.Draw(mask)
    draw.polygon(CURTAIN_LEFT + CURTAIN_RIGHT[::-1], fill=255)
    for bar in BARS:
        draw.rectangle(bar, fill=0)
    draw.rectangle(POT, fill=0)
    glass = np.asarray(mask) > 127
    hsv = np.asarray(room.convert("HSV"), np.float32) / 255.0
    hue, sat, val = hsv[..., 0] * 360.0, hsv[..., 1], hsv[..., 2]
    ys, xs = np.mgrid[0:H, 0:W]
    x0, y0, x1, y1 = PLANT
    near = (xs >= x0) & (xs <= x1) & (ys >= y0) & (ys <= y1)
    leaves = near & (((hue >= 45) & (hue <= 110) & (sat > 0.25)) | ((val > 0.78) & (sat < 0.3)) |
                     ((hue < 45) & (sat > 0.35) & (val < 0.7)))
    leaves = np.asarray(Image.fromarray((leaves * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(5))) > 127
    # Only the leaves that hang together with the plant, grown from those beside its pot (a dark red roof far off,
    # inside PLANT, is not one of them).
    grown = leaves & (ys >= POT[1] - 10)
    while True:
        more = (np.asarray(Image.fromarray((grown * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3))) > 127) & leaves
        if (more == grown).all():
            break
        grown = more
    return glass & ~grown


def fu():
    """A 福 of red paper, on its corner: a square of FU's height along its diagonal, gold lines and the word in gold.
    Drawn four times larger and made small, premultiplied RGBA (0..1)."""
    from PIL import ImageDraw, ImageFont
    k, size = 4, FU[2]
    big = size * k
    picture = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    draw = ImageDraw.Draw(picture)
    half = big / 2

    def diamond(inset):
        return [(half, inset), (big - inset, half), (half, big - inset), (inset, half)]
    draw.polygon(diamond(0), fill=(150, 28, 32, 255))
    draw.polygon(diamond(1.6 * k), fill=(204, 46, 44, 255))
    draw.polygon(diamond(3.6 * k), outline=(236, 192, 96, 255), width=k)
    font = ImageFont.truetype(str(FONT), round(size * 0.5 * k))
    font.set_variation_by_axes([760.0])
    draw.text((half, half + 0.5 * k), "福", font=font, fill=(246, 206, 112, 255), anchor="mm")
    small = picture.convert("RGBa").resize((size, size), Image.LANCZOS)
    return np.asarray(small, np.float32) / 255.0


def tree(path):
    """The little tree: cut out of its green screen, made TREE's width, premultiplied RGBA (0..1)."""
    rgb = np.asarray(Image.open(path).convert("RGB"), np.float32)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    alpha = np.clip(1.0 - (g - np.maximum(r, b) - 12.0) / 58.0, 0.0, 1.0)
    rgb[..., 1] = np.minimum(g, np.maximum(r, b))
    cut = Image.fromarray(np.dstack([rgb * alpha[..., None], alpha * 255.0]).clip(0, 255).astype(np.uint8), "RGBa")
    cut = cut.crop(cut.getbbox())
    w = TREE[2]
    h = round(cut.height * w / cut.width)
    return np.asarray(cut.resize((w, h), Image.LANCZOS), np.float32) / 255.0


def thing(kind, picture, x, y):
    """One thing in the window: its head, RGB565 pixels and opacity bytes, padded to four bytes."""
    h, w = picture.shape[:2]
    alpha = picture[..., 3]
    with np.errstate(divide="ignore", invalid="ignore"):
        colour = np.where(alpha[..., None] > 1e-4, picture[..., :3] / alpha[..., None], 0.0)
    q = np.rint(np.clip(colour, 0, 1) * np.array([31, 63, 31])).astype(np.uint16)
    rgb565 = (q[..., 0] << 11) | (q[..., 1] << 5) | q[..., 2]
    data = struct.pack("<6H", kind, x, y, w, h, 0) + rgb565.astype("<u2").tobytes() + \
        np.rint(np.clip(alpha, 0, 1) * 255).astype(np.uint8).tobytes()
    return data + b"\0" * (-len(data) % 4)


def town(glass):
    """Where the houses are (kind 3): its head and how much each pixel of its rectangle is a house (a byte each; the
    outline's own edge is all house, the pixel beyond it half; nothing outside the glass), padded to four bytes."""
    from PIL import ImageDraw
    mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(mask).polygon(HOUSES, fill=255)
    soft = np.asarray(mask.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(0.8)), np.uint8) * glass
    ys, xs = np.nonzero(soft)
    x0, y0, x1, y1 = int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1
    data = struct.pack("<6H", KIND_TOWN, x0, y0, x1 - x0, y1 - y0, 0) + soft[y0:y1, x0:x1].astype(np.uint8).tobytes()
    return data + b"\0" * (-len(data) % 4)


def extras(room, tree_path):
    """The window's outside, its rectangle, and the things that may stand in the room: (bytes, (x, y, w, h))."""
    glass = outside(room)
    ys, xs = np.nonzero(glass)
    ox, oy, ow, oh = int(xs.min()), int(ys.min()), int(xs.max()) - int(xs.min()) + 1, int(ys.max()) - int(ys.min()) + 1
    bits = np.packbits(glass[oy:oy + oh, ox:ox + ow], axis=1, bitorder="little")
    things = [thing(KIND_FU, fu(), FU[0] - FU[2] // 2, FU[1] - FU[2] // 2), town(glass)]
    if tree_path:
        picture = tree(tree_path)
        things.append(thing(KIND_TREE, picture, TREE[0] - picture.shape[1] // 2, TREE[1] - picture.shape[0]))
    mask = bits.tobytes()
    data = struct.pack("<8H", *MOON, *CITY, len(things), 0, 0) + mask + b"\0" * (-len(mask) % 4) + b"".join(things)
    return data, (ox, oy, ow, oh)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--picture", type=Path, required=True)
    ap.add_argument("--out", type=Path,
                    default=Path(__file__).resolve().parents[2] / "sdk/themes/xiaotai_theme_character/assets/room.dat")
    ap.add_argument("--tree", type=Path, help="the little Christmas tree for the sill (on a green screen)")
    ap.add_argument("--preview", type=Path, help="also write the room as the firmware will show it (PNG)")
    args = ap.parse_args()

    room = picture(args.picture)
    rgb = np.asarray(room, np.uint8)
    # One palette for the whole room, dithered: a painted room is soft, and the dither hides the steps.
    indexed = room.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
    palette = np.asarray(indexed.getpalette()[:768], np.uint8).reshape(256, 3)
    pixels = np.asarray(indexed, np.uint8)
    shown = palette[pixels]
    err = np.abs(shown.astype(np.int16) - rgb.astype(np.int16)).mean()

    lamp_x = np.exp(-((np.arange(W) - LAMP[0]) ** 2) / (2.0 * LAMP_R * LAMP_R))
    lamp_y = np.exp(-((np.arange(H) - LAMP[1]) ** 2) / (2.0 * LAMP_R * LAMP_R))
    window_x, window_y = blurred_step(W, WINDOW[0], WINDOW[2]), blurred_step(H, WINDOW[1], WINDOW[2])
    lights = bulbs(rgb)
    ys, xs = np.nonzero(lights > 1.0 / 255.0)
    bx0, by0, bx1, by1 = int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1
    weights = np.round(lights[by0:by1, bx0:bx1] * 255).astype(np.uint8)
    desk_y = round(DESK_SOURCE_Y * H / (CROP[3] - CROP[1]))

    body = b"".join([palette.tobytes(), np.round(lamp_x * 255).astype(np.uint8).tobytes(),
                     np.round(lamp_y * 255).astype(np.uint8).tobytes(), window_x.tobytes(), window_y.tobytes(),
                     weights.tobytes(), pixels.tobytes()])
    more, (ox, oy, ow, oh) = extras(room, args.tree)
    head = struct.pack("<4sHH3H2H6H", b"XTRM", VERSION, HEAD, W, H, desk_y, LAMP[0], LAMP[1],
                       bx0, by0, bx1 - bx0, by1 - by0, SHELF[0], W)
    head += struct.pack("<4HII", ox, oy, ow, oh, len(more), zlib.crc32(more))
    head = head.ljust(56, b"\0") + struct.pack("<II", len(body), zlib.crc32(body))
    assert len(head) == HEAD
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(head + body + more)
    if args.preview:
        Image.fromarray(shown).save(args.preview)
    print(f"{args.out.name}: {W}x{H}, desk at y={desk_y}, bulbs {bx1 - bx0}x{by1 - by0} at ({bx0},{by0}), "
          f"{len(head) + len(body) + len(more)} bytes ({len(more)} of them the window's outside {ow}x{oh} at ({ox},{oy}) "
          f"and what stands in it); palette off by {err:.1f}/255 on average")


if __name__ == "__main__":
    main()
