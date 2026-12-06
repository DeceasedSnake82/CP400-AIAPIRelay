#!/usr/bin/env python3
"""Render TrueType/OpenType fonts into 4-bit antialiased bitmap fonts for the calculator.

    python3 tools/gen_font.py            # writes calc/font_pack.h (compressed, see pack_fonts.py)

Needs Pillow. Glyphs: printable ASCII 0x20-0x7E, then the extra symbols listed in
bridge/charmap.py (byte 0x80 + index). A glyph missing from the main font is taken
from the fallback font.

Fonts used: Inter (SIL Open Font License 1.1, https://rsms.me/inter/) and DejaVu Sans
(Bitstream Vera / DejaVu license) as fallback. Only rendered bitmaps end up in the app.
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "bridge"))
import charmap  # noqa: E402

FONT_DIRS = ["/usr/share/fonts/opentype/inter", "/usr/share/fonts/truetype/inter",
             "/usr/share/fonts/truetype/dejavu", "/Library/Fonts", "C:/Windows/Fonts",
             os.path.join(HERE, "fonts")]


def find(name):
    for d in FONT_DIRS:
        p = os.path.join(d, name)
        if os.path.exists(p):
            return p
    raise SystemExit(f"font {name} not found in {FONT_DIRS}")


FALLBACK = "DejaVuSans.ttf"

# (C name, font file, pixel size, gamma)  gamma < 1 makes thin strokes darker on the LCD
FONTS = [
    ("font_body", "Inter-Regular.otf", 15, 0.80),
    ("font_bold", "Inter-SemiBold.otf", 15, 0.85),
    ("font_key", "Inter-Medium.otf", 18, 0.85),
    ("font_small", "Inter-Medium.otf", 12, 0.75),
    ("font_title", "Inter-Bold.otf", 22, 0.9),
]

CHARS = [chr(c) for c in range(0x20, 0x7F)] + list(charmap.EXTRA)


def has_glyph(font, ch):
    """PIL has no cmap query, so compare against the .notdef rendering."""
    def render(c):
        im = Image.new("L", (64, 64), 0)
        ImageDraw.Draw(im).text((8, 40), c, font=font, fill=255, anchor="ls")
        return im.tobytes()
    if ch == " ":
        return True
    return render(ch) != render("\ue000")


def render_glyph(font, ch, ascent, descent, gamma):
    adv = int(round(font.getlength(ch)))
    h = ascent + descent
    W = adv + 16
    im = Image.new("L", (W, h + 8), 0)
    ImageDraw.Draw(im).text((4, ascent + 4), ch, font=font, fill=255, anchor="ls")
    px = im.load()
    # crop to ink
    xs = [x for x in range(W) for y in range(h + 8) if px[x, y] > 8]
    ys = [y for y in range(h + 8) for x in range(W) if px[x, y] > 8]
    if not xs:
        return adv, 0, 0, 0, 0, []
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    rows = []
    for y in range(y0, y1 + 1):
        row = []
        for x in range(x0, x1 + 1):
            a = px[x, y] / 255.0
            a = a ** gamma if a > 0 else 0
            row.append(min(15, int(round(a * 15))))
        rows.append(row)
    # x offset relative to pen position, y offset relative to top of line box
    return adv, x0 - 4, y0 - 4, x1 - x0 + 1, y1 - y0 + 1, rows


def build(cname, fname, size, gamma):
    main = ImageFont.truetype(find(fname), size)
    fb = ImageFont.truetype(find(FALLBACK), size)
    asc, desc = main.getmetrics()
    data = bytearray()
    glyphs = []
    for ch in CHARS:
        f = main if has_glyph(main, ch) else fb
        adv, xo, yo, w, h, rows = render_glyph(f, ch, asc, desc, gamma)
        off = len(data)
        # pack 2 pixels per byte, high nibble first, rows padded to whole bytes
        for row in rows:
            for i in range(0, w, 2):
                hi = row[i]
                lo = row[i + 1] if i + 1 < w else 0
                data.append((hi << 4) | lo)
        glyphs.append((off, adv, xo, yo, w, h))
    return cname, asc, desc, glyphs, data


def main():
    from pack_fonts import write_pack
    fonts = []
    for spec in FONTS:
        cname, asc, desc, glyphs, data = build(*spec)
        fonts.append((cname, asc + desc, asc, glyphs, data))
        print(f"{cname}: {len(data)} bytes, line {asc + desc}px", file=sys.stderr)
    write_pack(fonts)


if __name__ == "__main__":
    main()
