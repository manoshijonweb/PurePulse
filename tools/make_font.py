# Makes PurePulse_C3/font.h: the letters for the display, as small black and white pictures.
#   python tools/make_font.py <path to LiberationSans-Bold.ttf>
# Only needed to change sizes. The font is Liberation Sans Bold, SIL Open Font License 1.1.
import sys
from PIL import Image, ImageDraw, ImageFont

ttf = sys.argv[1]
TEXT = "".join(chr(c) for c in range(32, 127))
SETS = [("SMALL", 12, TEXT), ("MEDIUM", 16, TEXT), ("LARGE", 38, "0123456789"), ("GIANT", 56, "0123456789"), ("SHOUT", 29, "OKS?")]

out = ["// The letters for the display. Made by tools/make_font.py from Liberation Sans Bold,",
       "// Copyright (c) 2012 Red Hat, Inc., SIL Open Font License 1.1 (https://openfontlicense.org).",
       "#pragma once", "#include <stdint.h>",
       "struct Glyph { uint16_t at; uint8_t w, h; int8_t left, top; uint8_t step; };      // step: how far to the next letter",
       "struct Font { const uint8_t* bits; const Glyph* glyphs; const char* letters; uint8_t height; };        // letters: null = all from space to ~", ""]
for name, size, chars in SETS:
    font = ImageFont.truetype(ttf, size)
    top = min(font.getbbox(c)[1] for c in "0HAO" if c in chars)
    bottom = max(font.getbbox(c)[3] for c in "0HAO" if c in chars)
    bits, glyphs = [], []
    for c in chars:
        big = Image.new("1", (size * 2, size * 2)); d = ImageDraw.Draw(big); d.fontmode = "1"
        d.text((size // 2, 0), c, 1, font=font)
        box = big.getbbox() or (size // 2, top, size // 2, top)
        glyph = big.crop(box); w, h = glyph.size
        glyphs.append((len(bits), w, h, box[0] - size // 2, box[1] - top, round(font.getlength(c))))
        row = [1 if glyph.getpixel((x, y)) else 0 for x in range(w) for y in range(h)]      # column by column
        for i in range(0, len(row), 8): bits.append(sum(b << k for k, b in enumerate(row[i:i + 8])))
    out.append(f"static const uint8_t {name}_BITS[] = {{" + ",".join(map(str, bits)) + "};")
    out.append(f"static const Glyph {name}_GLYPHS[] = {{" + ",".join("{%d,%d,%d,%d,%d,%d}" % g for g in glyphs) + "};")
    out.append(f"static const Font {name} = {{{name}_BITS, {name}_GLYPHS, {'nullptr' if chars == TEXT else chr(34) + chars + chr(34)}, {bottom - top}}};\n")
    print(name, "height", bottom - top, "bytes", len(bits) + 8 * len(glyphs), "step", glyphs[len(glyphs) // 2][5])
open("PurePulse_C3/font.h", "w", newline="\n").write("\n".join(out))
