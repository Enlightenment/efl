#!/usr/bin/env python3
"""Writes evas_test_color.ttf, a color bitmap font for the tests.

It has the CBDT/CBLC tables of color emoji fonts and a single glyph, at the
private use codepoint U+F0000: a square, red on its left half and green on its
right half, with a transparent border. Needs fontTools.
"""
import io
import struct
import zlib

from fontTools.fontBuilder import FontBuilder
from fontTools.ttLib import newTable
from fontTools.ttLib.tables.DefaultTable import DefaultTable

SIZE = 64       # pixels of the only strike, also its ppem
BORDER = 4
UPEM = 1024


def png():
    rows = bytearray()
    for y in range(SIZE):
        rows.append(0)
        for x in range(SIZE):
            inside = BORDER <= x < SIZE - BORDER and BORDER <= y < SIZE - BORDER
            if not inside:
                rows += bytes((0, 0, 0, 0))
            elif x < SIZE // 2:
                rows += bytes((255, 0, 0, 255))
            else:
                rows += bytes((0, 255, 0, 255))

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data)))

    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(bytes(rows), 9)) +
            chunk(b"IEND", b""))


def bitmap_tables():
    image = png()
    ascent = SIZE - 12
    # format 17: small metrics (height, width, bearing x, bearing y, advance)
    glyph = struct.pack(">BBbbBI", SIZE, SIZE, 0, ascent, SIZE, len(image)) + image
    cbdt = struct.pack(">HH", 3, 0) + glyph

    # one index subtable, format 1, for glyph 1 only
    subtable = struct.pack(">HHI", 1, 17, 4) + struct.pack(">II", 0, len(glyph))
    array = struct.pack(">HHI", 1, 1, 8)
    line = struct.pack(">bbBbbbbbbbbb", ascent, -12, SIZE, 1, 0, 0, 0, 0, 0, 0, 0, 0)
    size = (struct.pack(">IIII", 8 + 48, len(array) + len(subtable), 1, 0) +
            line + line +
            struct.pack(">HHBBBb", 1, 1, SIZE, SIZE, 32, 1))
    cblc = struct.pack(">HHI", 3, 0, 1) + size + array + subtable
    return cbdt, cblc


def main():
    fb = FontBuilder(UPEM, isTTF=True)
    fb.setupGlyphOrder([".notdef", "square"])
    fb.setupCharacterMap({0xF0000: "square"})
    fb.setupHorizontalMetrics({".notdef": (UPEM, 0), "square": (UPEM, 0)})
    ascent = UPEM * (SIZE - 12) // SIZE
    fb.setupHorizontalHeader(ascent=ascent, descent=ascent - UPEM)
    fb.setupNameTable({"familyName": "EvasTestColor", "styleName": "Regular"})
    fb.setupOS2(sTypoAscender=ascent, sTypoDescender=ascent - UPEM,
                usWinAscent=ascent, usWinDescent=UPEM - ascent)
    fb.setupPost()
    # a bitmap only font has no outlines, and the short maxp table
    maxp = newTable("maxp")
    maxp.tableVersion = 0x00005000
    maxp.numGlyphs = 2
    fb.font["maxp"] = maxp
    for tag, data in zip(("CBDT", "CBLC"), bitmap_tables()):
        table = DefaultTable(tag)
        table.data = data
        fb.font[tag] = table
    # reproducible output
    fb.font.recalcTimestamp = False
    fb.font["head"].created = fb.font["head"].modified = 0
    out = io.BytesIO()
    fb.font.save(out)
    with open(__file__.rsplit("/", 1)[0] + "/evas_test_color.ttf", "wb") as f:
        f.write(out.getvalue())


if __name__ == "__main__":
    main()
