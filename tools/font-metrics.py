#!/usr/bin/env python3
"""The text's faces measured (#5865, docs/fonts.md): each of CFont's four looks, the player's fonts.txd glyphs and the
base font behind them, against fonts.dat's widths.

usage: font-metrics.py GAME [--fonts DIR] [--strip OUT.png] [--text TEXT]

GAME is the game's folder (models/fonts.txd, data/fonts.dat); the base fonts are DIR (default assets/fonts). For each
face it prints what src/Game/Renderer/FontGlyphs.cpp works out at run time: the cap height of the traced glyphs
(texels above the baseline, measured on fonts.txd as the tracer cuts it, at 50%), the base font's em in texels, and
the stretch that fits its advances to fonts.dat's widths (least squares over the letters and digits), with what's left
after the fit: the mean and largest difference of an advance from its fonts.dat width, in texels. The traced glyphs
keep fonts.dat's widths, so the game's layouts (menus' columns, the help box, wrapping) are PC's for every character
fonts.txd has; these numbers say how well the base font's characters fit in beside them.

--strip writes an image of each face: TEXT (default a line of Latin, Cyrillic and Polish) drawn with fonts.txd's
glyphs (thresholded at 50%, as the tracer cuts them) and the base font's, at 4 pixels a texel, to see the two side by
side. A maintenance tool: the build doesn't run it. Needs Pillow and freetype-py.
"""
import argparse
import os
import re
import struct
import sys

import freetype
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import gxt  # noqa: E402  the font's codes (CFont's foreign_table)

# FontGlyphs.cpp's FaceSpecs: name, texture (0 font2, 1 font1), baseline row, the cap height's character, upper case,
# sub-font (CFont's SUBFONT_...), base fonts (file, weight, width)
FACES = [
    ("gothic", 0, 34.0, "H", False, 0,
     [("Beckett.ttf", 0, 0), ("SAGothicCyrillic.ttf", 0, 0), ("CloisterBlack.ttf", 0, 0),
      ("PirataOne-Regular.ttf", 0, 0), ("YesevaOne-Regular.ttf", 0, 0)]),
    ("standard", 1, 29.0, "H", False, 0, [("Jost.ttf", 800, 0), ("JostCyrillic.ttf", 0, 0)]),
    ("spaceage", 0, 29.0, "H", True, 2, [("ScienceGothic.ttf", 550, 150)]),
    ("heading", 1, 31.0, "O", True, 1, [("SATitleCyrillic.ttf", 0, 0), ("Rubik.ttf", 900, 0)]),
]
# FontFileSpec's First, Last: the code points a base font is drawn for (the others: all it has)
RANGES = {"Beckett.ttf": (0, 0x7F), "SAGothicCyrillic.ttf": (0x400, 0x4FF), "SATitleCyrillic.ttf": (0x400, 0x4FF)}
FIT = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
SAMPLE = "Grove Street 1992, Łódź Грув-стрит"
SCALE = 4  # the strip's pixels a texel


def widths(path):
    """fonts.dat's [PROP] widths of its two fonts (209 each, the last the replacement space)"""
    lines = open(path, encoding="latin-1").read().splitlines()
    fonts, current, i = {}, None, 0
    while i < len(lines):
        word = lines[i].strip()
        if word.startswith("[FONT_ID]"):
            i += 1
            current = int(lines[i].split()[0])
            fonts[current] = []
        elif word.startswith("[PROP]"):
            for _ in range(26):
                i += 1
                fonts[current] += [int(v) for v in re.split(r"\s+", lines[i].strip())[:8]]
        elif word.startswith("[REPLACEMENT_SPACE_CHAR]"):
            i += 1
            fonts[current].append(int(lines[i].split()[0]))
        i += 1
    return fonts


def dxt3_alpha(data, width, height):
    alpha = bytearray(width * height)
    pos = 0
    for by in range(0, height, 4):
        for bx in range(0, width, 4):
            block = data[pos:pos + 8]
            pos += 16
            for i in range(16):
                a = (block[i // 2] >> ((i & 1) * 4)) & 0xF
                x, y = bx + (i & 3), by + (i >> 2)
                if x < width and y < height:
                    alpha[y * width + x] = a * 17
    return alpha


def textures(path):
    """fonts.txd's font2 and font1 alpha (D3D9 DXT3 or A8R8G8B8 texture natives), as [Image] by CFont's Sprite"""
    data = open(path, "rb").read()
    found = {}
    pos = 12
    while pos + 12 <= len(data):
        kind, size, _ = struct.unpack_from("<III", data, pos)
        body = pos + 12
        if kind == 0x15:
            s = body + 12
            name = data[s + 8:s + 40].split(b"\0")[0].decode()
            raster, d3d = struct.unpack_from("<II", data, s + 72)
            w, h, depth = struct.unpack_from("<HHB", data, s + 80)
            off = s + 88 + (1024 if raster & 0x2000 else 0)
            n = struct.unpack_from("<I", data, off)[0]
            pixels = data[off + 4:off + 4 + n]
            if d3d == 0x33545844:
                alpha = dxt3_alpha(pixels, w, h)
            elif depth == 32:
                alpha = bytes(pixels[3::4])
            else:
                sys.exit(f"{path}: {name}'s format isn't read here")
            if name in ("font2", "font1"):
                found[name] = Image.frombytes("L", (w, h), bytes(alpha))
        pos = body + size
    return [found["font2"], found["font1"]]


def cell_of(ch, subfont):
    """CFont::CellForCodepoint: the cell of a character fonts.txd has, or None"""
    o = ord(ch)
    code = o if o < 0x80 else gxt.TO_GXT.get(ch)
    if code is None or code < 0x20:
        return None
    c = code - 0x20
    if not subfont:
        c = 64 if c == 145 else (0 if c > 155 else c)
        return None if c in (0, 63) else c
    if subfont == 1:
        special = {26: 154, 4: 93, 7: 206, 14: 207, 1: 208}
        if c in special:
            return special[c]
        if 8 <= c <= 9:
            return c + 86
    special = {143: 205, 31: 91, 6: 10, 62: 32}
    if c in special:
        return special[c]
    for lo, hi, add in ((16, 25, 128), (33, 58, 122), (65, 90, 90), (96, 118, 85), (119, 140, 62)):
        if lo <= c <= hi:
            return c + add
    if 141 <= c <= 142:
        return 204
    return c


def cell_image(texture, cell):
    """a cell at 4 pixels a texel, cubic-upscaled and cut at 50% (the tracer's glyph, before its speck cleanup)"""
    k = texture.width / 512
    col, row = cell & 15, cell >> 4
    tall = 32 if cell >= 192 else 40
    x0, y0 = col * 32 * k, row * texture.height / 12.8
    crop = texture.crop((round(x0), round(y0), round(x0 + 32 * k), round(y0 + tall * k)))
    big = crop.resize((32 * SCALE, tall * SCALE), Image.BICUBIC)
    cut = texture.getextrema()[1] // 2  # half the glyphs' solid alpha (font1's is 13/15)
    return big.point(lambda v: 255 if v > cut else 0)


def load_font(path, weight, width):
    face = freetype.Face(path)
    if weight or width:
        axes = face.get_variation_info().axes
        coords = []
        for a in axes:
            want = weight if a.tag == "wght" else (width if a.tag == "wdth" else 0)
            coords.append(min(max(want, a.minimum), a.maximum) if want else a.default)
        face.set_var_design_coords(coords)
    return face


def units(face, ch):
    """a glyph's top and advance in font units"""
    if not face.get_char_index(ord(ch)):
        return None
    face.load_char(ch, freetype.FT_LOAD_NO_SCALE | freetype.FT_LOAD_NO_HINTING)
    return face.glyph.metrics.horiBearingY, face.glyph.metrics.horiAdvance


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("game")
    a.add_argument("--fonts", default=os.path.join(ROOT, "assets", "fonts"))
    a.add_argument("--strip")
    a.add_argument("--text", default=SAMPLE)
    args = a.parse_args()
    dat = widths(os.path.join(args.game, "data", "fonts.dat"))
    tex = textures(os.path.join(args.game, "models", "fonts.txd"))
    strips = []
    for name, texture, baseline, capchar, upper, subfont, fonts in FACES:
        cap_cell = cell_of(capchar, subfont)
        ink = cell_image(tex[texture], cap_cell).getbbox()
        cap = baseline - ink[1] / SCALE
        print(f"{name}: baseline row {baseline:g}, cap height {cap:.2f} texels (fonts.txd's {capchar!r}, cell {cap_cell})")
        loaded = []
        for file, weight, width in fonts:
            face = load_font(os.path.join(args.fonts, file), weight, width)
            top, _ = units(face, capchar.upper() if upper else capchar)
            em = cap * face.units_per_EM / top
            pairs = []
            for ch in FIT:
                cell = cell_of(ch, subfont)
                m = units(face, ch.upper() if upper else ch)
                if cell is not None and m:
                    pairs.append((m[1] / face.units_per_EM * em, dat[texture][cell]))
            stretch = sum(x * w for x, w in pairs) / sum(x * x for x, w in pairs)
            diffs = [abs(x * stretch - w) for x, w in pairs]
            print(f"  {file}: em {em:.2f} texels, stretch {stretch:.3f}; advances against fonts.dat after the fit: "
                  f"mean {sum(diffs) / len(diffs):.2f}, largest {max(diffs):.1f} texels ({len(pairs)} characters)")
            loaded.append((face, em, stretch, RANGES.get(file, (0, 0x10FFFF))))
        if args.strip:
            strips.append((name, draw(args.text, tex[texture], dat[texture], baseline, upper, subfont, loaded)))
    if args.strip:
        width = max(s.width for _, s in strips)
        out = Image.new("L", (width, sum(s.height + 8 for _, s in strips)), 40)
        y = 0
        for name, s in strips:
            out.paste(s, (0, y))
            ImageDraw.Draw(out).text((4, y + 2), name, fill=128)
            y += s.height + 8
        out.save(args.strip)
        print(f"strip: {args.strip}")


def draw(text, texture, dat, baseline, upper, subfont, fonts):
    """a line: fonts.txd's cells where they have the character (at their fonts.dat widths), the base fonts' glyphs
    elsewhere"""
    img = Image.new("L", (len(text) * 48 * SCALE, 48 * SCALE), 0)
    x = 0.0
    for ch in text:
        cell = cell_of(ch, subfont)
        if ch == " ":
            x += dat[0]
            continue
        if cell is not None:
            img.paste(255, (round(x * SCALE), 0), cell_image(texture, cell))
            x += dat[cell]
            continue
        c = ch.upper() if upper else ch
        for face, em, stretch, (first, last) in fonts:
            if first <= ord(c) <= last and face.get_char_index(ord(c)):
                face.set_char_size(int(em * stretch * SCALE * 64), int(em * SCALE * 64), 72, 72)
                face.load_char(c, freetype.FT_LOAD_RENDER | freetype.FT_LOAD_NO_HINTING)
                bm = face.glyph.bitmap
                if bm.rows:
                    glyph = Image.frombytes("L", (bm.width, bm.rows), bytes(bm.buffer), "raw", "L", bm.pitch)
                    img.paste(255, (round(x * SCALE) + face.glyph.bitmap_left,
                                    round(baseline * SCALE) - face.glyph.bitmap_top), glyph)
                x += face.glyph.advance.x / 64 / SCALE
                break
    return img.crop((0, 0, round(x * SCALE) + 8, 44 * SCALE))


if __name__ == "__main__":
    main()
