#!/usr/bin/env python3
"""Generate 2-bit anti-aliased proportional bitmap fonts (ASCII 32..126)
using Windows GDI (GetGlyphOutlineW GGO_GRAY4_BITMAP) into app/seq/seq_font.h."""
import ctypes
from ctypes import wintypes
import os

gdi32 = ctypes.windll.gdi32
user32 = ctypes.windll.user32

GGO_GRAY4_BITMAP = 5
CLEARTYPE_QUALITY = 5
ANTIALIASED_QUALITY = 4

class FIXED(ctypes.Structure):
    _fields_ = [("fract", wintypes.WORD), ("value", ctypes.c_short)]

class MAT2(ctypes.Structure):
    _fields_ = [("eM11", FIXED), ("eM12", FIXED), ("eM21", FIXED), ("eM22", FIXED)]

class GLYPHMETRICS(ctypes.Structure):
    _fields_ = [
        ("gmBlackBoxX", wintypes.UINT),
        ("gmBlackBoxY", wintypes.UINT),
        ("gmptGlyphOrigin", wintypes.POINT),
        ("gmCellIncX", ctypes.c_short),
        ("gmCellIncY", ctypes.c_short),
    ]

class TEXTMETRICW(ctypes.Structure):
    _fields_ = [
        ("tmHeight", wintypes.LONG),
        ("tmAscent", wintypes.LONG),
        ("tmDescent", wintypes.LONG),
        ("tmInternalLeading", wintypes.LONG),
        ("tmExternalLeading", wintypes.LONG),
        ("tmAveCharWidth", wintypes.LONG),
        ("tmMaxCharWidth", wintypes.LONG),
        ("tmWeight", wintypes.LONG),
        ("tmOverhang", wintypes.LONG),
        ("tmDigitizedAspectX", wintypes.LONG),
        ("tmDigitizedAspectY", wintypes.LONG),
        ("tmFirstChar", wintypes.WCHAR),
        ("tmLastChar", wintypes.WCHAR),
        ("tmDefaultChar", wintypes.WCHAR),
        ("tmBreakChar", wintypes.WCHAR),
        ("tmItalic", wintypes.BYTE),
        ("tmUnderlined", wintypes.BYTE),
        ("tmStruckOut", wintypes.BYTE),
        ("tmPitchAndFamily", wintypes.BYTE),
        ("tmCharSet", wintypes.BYTE),
    ]

def render_font(face_name: str, px_height: int, weight: int, charset=None):
    hdc = gdi32.CreateCompatibleDC(0)
    hfont = gdi32.CreateFontW(
        -px_height, 0, 0, 0, weight, 0, 0, 0, 0, 0, 0, ANTIALIASED_QUALITY, 0, face_name
    )
    old = gdi32.SelectObject(hdc, hfont)
    tm = TEXTMETRICW()
    gdi32.GetTextMetricsW(hdc, ctypes.byref(tm))

    mat = MAT2()
    mat.eM11.value = 1
    mat.eM22.value = 1

    glyphs = []
    blob = bytearray()

    for code in range(32, 127):
        if charset is not None and chr(code) not in charset:
            glyphs.append((len(blob), 0, 0, 0, 0, 4))
            continue
        gm = GLYPHMETRICS()
        size = gdi32.GetGlyphOutlineW(hdc, code, GGO_GRAY4_BITMAP, ctypes.byref(gm), 0, None, ctypes.byref(mat))
        offset = len(blob)
        if size == 0 or size == 0xFFFFFFFF:
            glyphs.append((offset, 0, 0, 0, 0, max(2, gm.gmCellIncX)))
            continue
        buf = (ctypes.c_ubyte * size)()
        gdi32.GetGlyphOutlineW(hdc, code, GGO_GRAY4_BITMAP, ctypes.byref(gm), size, buf, ctypes.byref(mat))
        w = gm.gmBlackBoxX
        h = gm.gmBlackBoxY
        stride = (w + 3) & ~3
        xoff = gm.gmptGlyphOrigin.x
        yoff = tm.tmAscent - gm.gmptGlyphOrigin.y
        adv = gm.gmCellIncX

        # Pack 2-bit alpha (4 pixels per byte, LSB first). GGO_GRAY4_BITMAP yields 0..16.
        acc = 0
        bitpos = 0
        for r in range(h):
            for c in range(w):
                g = buf[r * stride + c]
                # Map 0..16 to 0..3 with soft legible gamma
                if g <= 2:
                    a = 0
                elif g <= 7:
                    a = 1
                elif g <= 12:
                    a = 2
                else:
                    a = 3
                acc |= (a << bitpos)
                bitpos += 2
                if bitpos == 8:
                    blob.append(acc)
                    acc = 0
                    bitpos = 0
        if bitpos > 0:
            blob.append(acc)
        glyphs.append((offset, w, h, xoff, yoff, adv))

    gdi32.SelectObject(hdc, old)
    gdi32.DeleteObject(hfont)
    gdi32.DeleteDC(hdc)

    # Trim unused GDI internal leading above glyphs so vertical alignment is tight on 240x240 TFT.
    min_y = min((g[4] for g in glyphs if g[2] > 0), default=0)
    trim = max(0, min_y - 1)
    if trim > 0:
        glyphs = [(o, w, h, xo, max(0, yo - trim), adv) for (o, w, h, xo, yo, adv) in glyphs]
        height = max(1, tm.tmHeight - trim)
        ascent = max(1, tm.tmAscent - trim)
    else:
        height = tm.tmHeight
        ascent = tm.tmAscent
    return height, ascent, glyphs, bytes(blob)

def emit_font(out, prefix: str, face: str, px: int, weight: int, charset=None):
    height, ascent, glyphs, blob = render_font(face, px, weight, charset)
    out.append(f"/* {face} {px}px weight={weight}: height={height}, ascent={ascent}, {len(blob)} bytes */")
    out.append(f"static const uint8_t {prefix}_data[{len(blob)}] = {{")
    for i in range(0, len(blob), 16):
        chunk = ", ".join(f"0x{b:02x}" for b in blob[i:i+16])
        out.append(f"    {chunk},")
    out.append("};")
    if len(glyphs) != 95:
        raise ValueError("Expected printable ASCII")
    out.append(f"static const seq_glyph_t {prefix}_glyphs[95] = {{")
    for off, w, h, xo, yo, adv in glyphs:
        if not (0 <= off < 2048 and -2 <= xo < 2 and all(0 <= v < 16 for v in (w, h, yo, adv))):
            raise ValueError(f"Glyph exceeds packed metrics: {(off, w, h, xo, yo, adv)}")
        out.append(f"    {{{off}U, {w}U, {h}U, {xo}, {yo}, {adv}U}},")
    out.append("};")
    out.append(f"static const seq_font_t {prefix} = {{{height}U, {ascent}U, 126U, {prefix}_glyphs, {prefix}_data}};")
    out.append("")

def main():
    out = [
        "/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */",
        "/* Auto-generated 2-bit anti-aliased proportional fonts for SEQ-1 240x240 TFT. */",
        "#ifndef SEQ_FONT_H",
        "#define SEQ_FONT_H",
        "#include <stdint.h>",
        "",
        "typedef struct {",
        "    unsigned offset:11, w:4, h:4;",
        "    signed int xoff:2;",
        "    unsigned yoff:4, adv:4;",
        "} seq_glyph_t;",
        "",
        "typedef struct {",
        "    uint8_t            height;",
        "    uint8_t            ascent;",
        "    uint8_t            max_ch;",
        "    const seq_glyph_t *glyphs;",
        "    const uint8_t     *data;",
        "} seq_font_t;",
        "",
    ]
    # Bold is drawn from the same bitmap with a one-pixel overstrike.
    emit_font(out, "seq_font_sm", "Bahnschrift Condensed", 15, 500)
    out.append("#endif /* SEQ_FONT_H */")

    dst = os.path.join(os.path.dirname(__file__), "..", "app", "seq", "seq_font.h")
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print(f"Wrote {dst} ({os.path.getsize(dst)} bytes)")

if __name__ == "__main__":
    main()
