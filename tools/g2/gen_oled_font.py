#!/usr/bin/env python3
"""Generate 4-bit grey OLED fonts for the G2 hardware test (SSD1322, 16 grey levels).

Fonts: DejaVu Sans Mono (Bitstream Vera licence, free to embed).
Usage: gen_oled_font.py <output.h>            ASCII small font (hardware test program)
       gen_oled_font.py --unicode <output.h> <terminus-bold.otb> <DSEG7Classic-Bold.ttf> <Roboto-Bold.ttf>
           G2 firmware: two styles of the same character set (ASCII, German, Russian/Ukrainian,
           symbols, two drawn icons U+E000 bell and U+E001 "zz"):
           smooth - DejaVu Sans Mono with 4-bit anti-aliasing (7x13 text, 25x34 and 15x24 digits);
           pixel  - Terminus Font bold without anti-aliasing (6x13 text, 16x32 and 12x24 digits), crisp like a
                    monochrome OLED (user choice 2026-11-30). Terminus Font: SIL Open Font License 1.1,
                    licence in firmware/pico2w_g2/drivers/fonts/OFL-Terminus.txt; the bitmap file
                    comes from terminus-font.sourceforge.net or the Debian package fonts-terminus-otb.

Clock faces (G2 0.4.5, user choice 2026-11-30): digits 28x46 for the large clock layout in three
styles - seven-segment (DSEG7 Classic Bold, SIL OFL 1.1), pixel and smooth (Roboto Bold, Apache 2.0);
licences in firmware/pico2w_g2/drivers/fonts/.
"""
import sys
from PIL import Image, ImageDraw, ImageFont

MONO = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"


def glyphs(font_path, size, chars, cell_w, cell_h, baseline):
    font = ImageFont.truetype(font_path, size)
    out = []
    for ch in chars:
        img = Image.new("L", (cell_w, cell_h), 0)
        ImageDraw.Draw(img).text((0, baseline), ch, font=font, fill=255, anchor="ls")
        out.append([(p + 8) // 17 for p in img.tobytes()])  # 0..255 -> 0..15
    return out


def emit(name, chars, cell_w, cell_h, data):
    lines = [f"// {name}: {len(chars)} glyphs, {cell_w}x{cell_h}, one grey value 0..15 per pixel",
             f"#define {name.upper()}_W {cell_w}", f"#define {name.upper()}_H {cell_h}",
             f"static const char {name}_chars[] = {c_string(chars)};",
             f"static const uint8_t {name}_px[{len(chars)}][{cell_w * cell_h}] = {{"]
    for ch, px in zip(chars, data):
        row = ",".join(str(v) for v in px)
        lines.append(f"    {{{row}}}, // {ch!r}")
    lines.append("};")
    return "\n".join(lines)


def c_string(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


# Icons drawn by hand on the 7x13 cell (row strings, '#' = full grey); private-use code points.
ICONS = {
    0xE000: ["       ", "   #   ", "  ###  ", " ##### ", " ##### ", " ##### ", " ##### ", "#######",
             "#######", "       ", "  ###  ", "       ", "       "],                         # bell
    0xE001: ["       ", "       ", "####   ", "  #    ", " #     ", "####   ", "   ####", "    #  ",
             "   #   ", "   ####", "       ", "       ", "       "],                         # zz (snoozed)
    0xE002: ["       ", "       ", "    ###", "    # #", "    # #", "    #  ", "    #  ", "  ###  ",
             " ####  ", "  ##   ", "       ", "       ", "       "],                         # note (music)
}


# The same icons for the 6x13 pixel font.
ICONS_PIX = {
    0xE000: ["      ", "      ", "  #   ", " ###  ", " ###  ", " ###  ", " ###  ", "##### ",
             "##### ", "      ", "  #   ", "      ", "      "],
    0xE001: ["      ", "      ", "###   ", "  #   ", " #    ", "###   ", "  ### ", "   #  ",
             "  #   ", "  ### ", "      ", "      ", "      "],
    0xE002: ["      ", "      ", "   ###", "   # #", "   # #", "   #  ", "   #  ", " ###  ", "####  ",
             " ##   ", "      ", "      ", "      "],
}

CLOCK_W, CLOCK_H, CLOCK_COLON_W = 28, 46, 7
CLOCK_CHARS = "0123456789:"


def clock_face(font_path, aa):
    """Digits scaled so that '8' fills CLOCK_H. All digits share one horizontal box (the union of
    their ink, so the side bearings are dropped and a '1' keeps its place), condensed to CLOCK_W.
    aa=False: threshold at 50 %."""
    font = ImageFont.truetype(font_path, 400)
    top = font.getbbox("8", anchor="ls")[1]

    def render(ch):
        img = Image.new("L", (900, 700), 0)
        ImageDraw.Draw(img).text((100, 600), ch, font=font, fill=255, anchor="ls")
        return img
    boxes = [render(d).getbbox() for d in "0123456789"]
    left, right = min(b[0] for b in boxes), max(b[2] for b in boxes)
    out = []
    for ch in CLOCK_CHARS:
        img = render(ch)
        if ch == ":":
            bb = img.getbbox()
            box = img.crop((bb[0], 600 + top, bb[2], 600)).resize((CLOCK_COLON_W - 2, CLOCK_H), Image.LANCZOS)
            cell = Image.new("L", (CLOCK_W, CLOCK_H), 0)
            cell.paste(box, (1, 0))
        else:
            cell = img.crop((left, 600 + top, right, 600)).resize((CLOCK_W, CLOCK_H), Image.LANCZOS)
        px = list(cell.tobytes())
        out.append([(v + 8) // 17 if aa else (15 if v >= 128 else 0) for v in px])
    return out


def pixel_glyphs(otb, size, cps, cell_w, cell_h, y0):
    """Bitmap strike without anti-aliasing: every pixel full (15) or off."""
    font = ImageFont.truetype(otb, size)
    out = []
    for c in cps:
        img = Image.new("1", (cell_w, cell_h), 0)
        d = ImageDraw.Draw(img)
        d.fontmode = "1"
        d.text((0, y0), chr(c), font=font, fill=1)
        out.append([15 if img.getpixel((x, y)) else 0 for y in range(cell_h) for x in range(cell_w)])
    return out


def unicode_chars():
    cps = list(range(32, 127)) + [0xB0, 0xD7, 0xC4, 0xD6, 0xDC, 0xDF, 0xE4, 0xF6, 0xFC]
    cps += list(range(0x410, 0x450)) + [0x401, 0x451, 0x404, 0x454, 0x406, 0x456, 0x407, 0x457, 0x490, 0x491]
    cps += [0x2026, 0x2190, 0x2192, 0x266A, 0x25B6, 0x25A0, 0x25CF, 0x2014]
    return sorted(set(cps))


def emit_unicode(cps, data, name="font_small", w=7, h=13, with_cp=True):
    up = name.upper()
    lines = [f"// {name}: {len(cps)} glyphs, {w}x{h}, one grey value 0..15 per pixel, sorted by code point",
             f"#define {up}_W {w}", f"#define {up}_H {h}"]
    if with_cp:
        lines += [f"#define FONT_SMALL_COUNT {len(cps)}",
                  "static const uint16_t font_small_cp[FONT_SMALL_COUNT] = {" + ",".join("0x%04X" % c for c in cps) + "};"]
    lines.append(f"static const uint8_t {name}_px[FONT_SMALL_COUNT][{w * h}] = {{")
    for c, px in zip(cps, data):
        lines.append("    {%s}, // U+%04X" % (",".join(str(v) for v in px), c))
    lines.append("};")
    return "\n".join(lines)


def main_unicode(out, otb, dseg, roboto):
    cps = unicode_chars() + sorted(ICONS)
    text = [c for c in cps if c not in ICONS]
    it = iter(glyphs(MONO, 11, [chr(c) for c in text], 7, 13, 10))
    smooth = [[15 if ch == "#" else 0 for row in ICONS[c] for ch in row] if c in ICONS else next(it) for c in cps]
    it = iter(pixel_glyphs(otb, 12, text, 6, 13, 1))
    pixel = [[15 if ch == "#" else 0 for row in ICONS_PIX[c] for ch in row] if c in ICONS_PIX else next(it) for c in cps]
    big_chars = "0123456789:-"
    big = glyphs(MONO, 40, big_chars, 25, 34, 31)
    big_pix = pixel_glyphs(otb, 32, [ord(c) for c in big_chars], 16, 32, 0)
    mid_chars = "0123456789"                         # seconds next to the big time (G2 0.4.3)
    mid = glyphs(MONO, 24, mid_chars, 15, 24, 21)
    mid_pix = pixel_glyphs(otb, 24, [ord(c) for c in mid_chars], 12, 24, 0)
    with open(out, "w", encoding="utf-8") as f:
        f.write("// Generated by tools/g2/gen_oled_font.py --unicode. Do not edit.\n")
        f.write("// Smooth style: DejaVu Sans Mono (Bitstream Vera licence). Pixel style: generated from\n")
        f.write("// Terminus Font bold, Copyright (c) 2010-2014 Dimitar Toshkov Zhekov, SIL Open Font\n")
        f.write("// License 1.1 (drivers/fonts/OFL-Terminus.txt).\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write(emit_unicode(cps, smooth) + "\n\n")
        f.write(emit_unicode(cps, pixel, "font_small_pix", 6, 13, False) + "\n\n")
        f.write(emit("font_big", big_chars, 25, 34, big) + "\n\n")
        f.write(emit("font_big_pix", big_chars, 16, 32, big_pix) + "\n\n")
        f.write(emit("font_mid", mid_chars, 15, 24, mid) + "\n\n")
        f.write(emit("font_mid_pix", mid_chars, 12, 24, mid_pix) + "\n\n")
        f.write(f"// Clock faces {CLOCK_W}x{CLOCK_H}, ':' {CLOCK_COLON_W} wide in the same cell: DSEG7 Classic Bold\n")
        f.write("// (SIL OFL 1.1, Copyright 2017-2020 keshikan), Roboto Bold (Apache 2.0, Copyright 2015 Google).\n")
        f.write(f"#define CLOCK_FACE_COLON_W {CLOCK_COLON_W}\n")
        for name, path, aa in (("clock_seg", dseg, False), ("clock_pix", roboto, False), ("clock_smooth", roboto, True)):
            f.write(emit(name, CLOCK_CHARS, CLOCK_W, CLOCK_H, clock_face(path, aa)) + "\n\n")


def main():
    if len(sys.argv) == 6 and sys.argv[1] == "--unicode":
        main_unicode(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
        return
    small_chars = "".join(chr(c) for c in range(32, 127))
    small = glyphs(MONO, 11, small_chars, 7, 13, 10)
    big_chars = "0123456789:-"
    big = glyphs(MONO, 40, big_chars, 25, 34, 31)
    with open(sys.argv[1], "w") as f:
        f.write("// Generated by tools/g2/gen_oled_font.py from DejaVu Sans Mono. Do not edit.\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write(emit("font_small", small_chars, 7, 13, small) + "\n\n")
        f.write(emit("font_big", big_chars, 25, 34, big) + "\n")


if __name__ == "__main__":
    main()
