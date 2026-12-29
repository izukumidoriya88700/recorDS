#!/usr/bin/env python3
"""Generate source/app_font_data.h from a libnds default_font.bin.

The generated font is a copy of the default libnds console font (ASCII part)
with extra 8x8 icon glyphs written at unused control codepoints, so the app
can print icons on the console UI.

Usage: python3 tools/make_font.py <default_font.bin> <output_header>

Icon codepoints must avoid the codes intercepted by libnds consolePrintChar
(0x00, 0x08, 0x09, 0x0A, 0x0D) and 0x1B (escape sequences).
"""
import sys

BLOCK = 32      # bytes per glyph
FONT_CHARS = 128
FONT_BYTES = FONT_CHARS * BLOCK

BANNED = {0x00, 0x08, 0x09, 0x0A, 0x0D, 0x1B}

# 8x8 bitmaps: '#' = foreground pixel, '.' = background.
ICONS = {
    0x01: [  # big dot (record)
        "..####..",
        ".######.",
        "########",
        "########",
        "########",
        "########",
        ".######.",
        "..####..",
    ],
    0x02: [  # small dot
        "........",
        "........",
        "........",
        "...##...",
        "...##...",
        "........",
        "........",
        "........",
    ],
    0x03: [  # stop square
        "........",
        "........",
        "..####..",
        "..####..",
        "..####..",
        "..####..",
        "........",
        "........",
    ],
    0x04: [  # pause bars
        "........",
        ".##..##.",
        ".##..##.",
        ".##..##.",
        ".##..##.",
        ".##..##.",
        ".##..##.",
        "........",
    ],
    0x05: [  # play triangle
        "........",
        ".##.....",
        ".####...",
        ".######.",
        ".######.",
        ".####...",
        ".##.....",
        "........",
    ],
    0x06: [  # gear
        ".#....#.",
        ".######.",
        "########",
        "###..###",
        "###..###",
        "########",
        ".######.",
        ".#....#.",
    ],
    0x07: [  # music note
        "....####",
        "....#...",
        "....#...",
        "....#...",
        "....#...",
        ".##.#...",
        "####....",
        ".##.....",
    ],
    0x60: [  # full block (spectrum analyzer bars, completely solid so
             # adjacent bars stick together). Replaces the backtick,
             # which the app never prints.
        "########",
        "########",
        "########",
        "########",
        "########",
        "########",
        "########",
        "########",
    ],
    0x0E: [  # medium dot (blink alternate)
        "........",
        "...##...",
        "..####..",
        ".######.",
        ".######.",
        "..####..",
        "...##...",
        "........",
    ],
    0x0F: [  # back arrow
        "........",
        "...#....",
        "...##...",
        ".######.",
        ".######.",
        "...##...",
        "...#....",
        "........",
    ],
    0x10: [  # close cross
        "........",
        ".#....#.",
        "..#..#..",
        "...##...",
        "...##...",
        "..#..#..",
        ".#....#.",
        "........",
    ],
    0x11: [  # check mark
        "........",
        "........",
        "......##",
        ".....##.",
        "#...##..",
        "##.##...",
        ".###....",
        "..#.....",
    ],
    0x12: [  # up arrow (shift)
        "........",
        "...##...",
        "..####..",
        ".######.",
        "...##...",
        "...##...",
        "...##...",
        "........",
    ],
    0x13: [  # pencil
        "......##",
        ".....###",
        "....###.",
        "...###..",
        "..###...",
        ".###....",
        "###.....",
        "#.......",
    ],
    0x14: [  # speech bubble
        "........",
        ".######.",
        "##....##",
        "#..##..#",
        "#......#",
        "##....##",
        ".######.",
        "...##...",
    ],
    0x15: [  # speaker
        "........",
        "...#....",
        "..##..#.",
        ".###.#.#",
        ".###.#.#",
        "..##..#.",
        "...#....",
        "........",
    ],
    0x16: [  # next arrow
        "........",
        "....#...",
        "...##...",
        ".######.",
        ".######.",
        "...##...",
        "....#...",
        "........",
    ],
    0x17: [  # rounded corner top-left
        "...##...",
        "..#.....",
        ".#......",
        ".#......",
        "#.......",
        "#.......",
        "#.......",
        "#.......",
    ],
    0x18: [  # rounded corner top-right
        "...##...",
        ".....#..",
        "......#.",
        "......#.",
        ".......#",
        ".......#",
        ".......#",
        ".......#",
    ],
    0x19: [  # rounded corner bottom-left
        "#.......",
        "#.......",
        "#.......",
        "#.......",
        ".#......",
        ".#......",
        "..#.....",
        "...##...",
    ],
    0x1A: [  # rounded corner bottom-right
        ".......#",
        ".......#",
        ".......#",
        ".......#",
        "......#.",
        "......#.",
        ".....#..",
        "...##...",
    ],
    0x1C: [  # horizontal border line (top edge)
        "########",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    ],
    0x1D: [  # horizontal border line (bottom edge)
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "########",
    ],
    0x0B: [  # glass fill, top band: highlight line then fade (levels 1/4/2)
        "11111111",
        "44444444",
        "22222222",
        "22222222",
        "22222222",
        "22222222",
        "22222222",
        "22222222",
    ],
    0x0C: [  # glass fill, bottom band: body then dark bottom edge (2/3)
        "22222222",
        "22222222",
        "22222222",
        "22222222",
        "22222222",
        "22222222",
        "33333333",
        "33333333",
    ],
    0x7F: [  # glass fill, plain body (level 2)
        "22222222",
        "22222222",
        "22222222",
        "22222222",
        "22222222",
        "22222222",
        "22222222",
        "22222222",
    ],
    0x1E: [  # vertical border line (left edge)
        "#.......",
        "#.......",
        "#.......",
        "#.......",
        "#.......",
        "#.......",
        "#.......",
        "#.......",
    ],
}


LEVELS = {".": 0, "1": 1, "2": 2, "3": 3, "4": 4, "#": 15}


def glyph_bytes(rows):
    """Encode an 8x8 bitmap into the 32-byte 4bpp tile used by libnds.

    Row r occupies bytes [r*4, r*4+4). Pixel x lives in byte x>>1,
    low nibble for even x (leftmost), high nibble for odd x.
    '#' -> color 15; '.' -> 0 (transparent/background); '1'-'4' ->
    palette entries 1-4 (used by the glass shading bank).
    """
    out = bytearray(BLOCK)
    for r, row in enumerate(rows):
        if len(row) != 8 or any(ch not in LEVELS for ch in row):
            raise ValueError("bad bitmap row: %r" % (row,))
        for x, ch in enumerate(row):
            v = LEVELS[ch]
            if v:
                out[r * 4 + (x >> 1)] |= v << ((x % 2) * 4)
    return bytes(out)


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: make_font.py <default_font.bin> <output_header>")
    src, dst = sys.argv[1], sys.argv[2]

    with open(src, "rb") as f:
        data = bytearray(f.read()[:FONT_BYTES])
    if len(data) != FONT_BYTES:
        sys.exit("font file too small")

    # The libnds default font encodes glyph pixels as nibble value 1 and is
    # normally binarized to 15 by consoleInit (convertSingleColor). The app
    # loads the font raw (convertSingleColor = false) so the glass glyphs can
    # use palette levels 1-4, so normalize every nonzero nibble to 15 here.
    for i in range(FONT_BYTES):
        lo = data[i] & 0xF
        hi = data[i] >> 4
        data[i] = (0xF if lo else 0) | ((0xF if hi else 0) << 4)

    for code, rows in sorted(ICONS.items()):
        if code in BANNED:
            sys.exit("icon codepoint 0x%02X is intercepted by consolePrintChar" % code)
        data[code * BLOCK:(code + 1) * BLOCK] = glyph_bytes(rows)

    words = []
    for i in range(0, FONT_BYTES, 2):
        words.append(data[i] | (data[i + 1] << 8))

    lines = []
    lines.append("/* Generated by tools/make_font.py - do not edit by hand. */")
    lines.append("/* Default libnds console font with recorDS icon glyphs at */")
    lines.append("/* codepoints 0x01-0x07 and 0x0E-0x1E (see source/font_icons.h). */")
    lines.append("#ifndef APP_FONT_DATA_H")
    lines.append("#define APP_FONT_DATA_H")
    lines.append("")
    lines.append("static const unsigned short app_font_gfx[%d] = {" % (FONT_BYTES // 2))
    for i in range(0, len(words), 8):
        chunk = ", ".join("0x%04X" % w for w in words[i:i + 8])
        lines.append("    " + chunk + ",")
    lines.append("};")
    lines.append("")
    lines.append("#endif")

    with open(dst, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote %s (%d glyphs, %d icons)" % (dst, FONT_CHARS, len(ICONS)))


if __name__ == "__main__":
    main()
