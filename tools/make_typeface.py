#!/usr/bin/env python3
"""Writes game/typeface_data.cpp: the outlines of the letters of the menus, so that the game needs no font file or library.

Needs fonttools and brotli. The fonts are Barlow Semi Condensed 500 and 600, Copyright 2017 The Barlow Project Authors, under the
SIL Open Font License 1.1, as packed in https://registry.npmjs.org/@fontsource/barlow-semi-condensed/-/barlow-semi-condensed-6.0.3.tgz

    python3 tools/make_typeface.py FOLDER_WITH_WOFF2_FILES > game/typeface_data.cpp
"""
import pathlib
import sys

from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.ttLib import TTFont

FIRST, LAST = 32, 126


def outline(glyphs, name):
    """(x, y, kind) with kind 0: begin here, 1: a line to here, 2: the next point is the end of a curve towards here."""
    pen = DecomposingRecordingPen(glyphs)
    glyphs[name].draw(pen)
    points, start = [], None
    for verb, at in pen.value:
        if verb == "moveTo":
            start = at[0]
            points.append((*at[0], 0))
        elif verb == "lineTo":
            points.append((*at[0], 1))
        elif verb == "qCurveTo":
            if at[-1] is None:  # A contour without a point on it.
                controls = list(at[:-1])
                first = ((controls[-1][0] + controls[0][0]) / 2, (controls[-1][1] + controls[0][1]) / 2)
                start = first
                points.append((*first, 0))
                at = (*controls, first)
            controls, end = at[:-1], at[-1]
            for i, control in enumerate(controls):
                points.append((*control, 2))
                following = controls[i + 1] if i + 1 < len(controls) else None
                points.append((*(end if following is None else ((control[0] + following[0]) / 2, (control[1] + following[1]) / 2)), 1))
        elif verb == "closePath":
            points.append((*start, 1))
        else:
            raise SystemExit(f"{name}: {verb} is not expected")
    return [(round(x), round(y), kind) for x, y, kind in points]


def main():
    folder = pathlib.Path(sys.argv[1])
    print("// Written by tools/make_typeface.py, do not edit. Outlines of Barlow Semi Condensed 500 and 600,")
    print("// Copyright 2017 The Barlow Project Authors, SIL Open Font License 1.1: assets/licenses/BARLOW.txt.")
    print("// clang-format off")
    print('#include "game/typeface_data.h"\n\nnamespace circuit::game {')
    for weight, label in ((500, "Regular"), (600, "Strong")):
        font = TTFont(folder / f"barlow-semi-condensed-latin-{weight}-normal.woff2")
        if font["head"].unitsPerEm != 1000 or font["OS/2"].sCapHeight != 700:
            raise SystemExit("other proportions than expected")
        glyphs, names = font.getGlyphSet(), font.getBestCmap()
        points, table = [], []
        digit = max(font["hmtx"][names[ord(c)]][0] for c in "0123456789")
        for code in range(FIRST, LAST + 1):
            shape = outline(glyphs, names[code])
            advance = font["hmtx"][names[code]][0]
            if chr(code).isdigit():  # All equally wide, so that numbers do not jump.
                shape = [(x + (digit - advance) // 2, y, kind) for x, y, kind in shape]
                advance = digit
            table.append((advance, len(points), len(shape)))
            points += shape
        print(f"const std::array<GlyphOutline, kGlyphs> k{label}Glyphs{{{{")
        for i in range(0, len(table), 8):
            print("    " + " ".join(f"{{{a}, {b}, {c}}}," for a, b, c in table[i:i + 8]))
        print("}};")
        print(f"const std::array<OutlinePoint, {len(points)}> k{label}PointData{{{{")
        for i in range(0, len(points), 10):
            print("    " + " ".join(f"{{{x}, {y}, {k}}}," for x, y, k in points[i:i + 10]))
        print("}};")
        print(f"const std::span<const OutlinePoint> k{label}Points = k{label}PointData;")
    print("} // namespace circuit::game")


main()
