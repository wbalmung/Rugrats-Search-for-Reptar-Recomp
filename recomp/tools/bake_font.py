"""Draw the Latin letters (ASCII + Latin-1) of a font once and write them as a C header, for the Linux installer's window
(linux/installer_ui.h). Run by make_linux.py; the header goes to the build folder and is never committed.
Windows only (GDI draws the letters). Used with Noto Sans (SIL Open Font License 1.1).

Every font is drawn twice: at its own size (used at 100% display scaling, dot for dot) and at double size (the rest)."""
import ctypes as C
import os
from ctypes import wintypes as W

# name, style, em in pixels: launcher.py's 9, 10, 10 bold, 11 bold, 12 bold, 16 bold and 21 bold (points at 96 dpi)
FONTS = [("F_SMALL", "Regular", 12), ("F_BODY", "Regular", 13), ("F_BOLD", "SemiBold", 13), ("F_TAB", "SemiBold", 14),
         ("F_HEAD", "SemiBold", 16), ("F_PLAY", "SemiBold", 21), ("F_TITLE", "SemiBold", 28)]
CHARS = [*range(32, 127), *range(160, 256), 0x2022]   # font_index() in installer_ui.h
SIZES = [(n, s, em * k) for k in (1, 2) for n, s, em in FONTS]


class GLYPHMETRICS(C.Structure):
    _fields_ = [("w", W.UINT), ("h", W.UINT), ("x", W.LONG), ("y", W.LONG), ("adv", C.c_short), ("advy", C.c_short)]


class MAT2(C.Structure):
    _fields_ = [(n, C.c_int32) for n in ("m11", "m12", "m21", "m22")]   # FIXED: 16.16


def bake(font_dir, out):
    g, u = C.WinDLL("gdi32"), C.WinDLL("user32")
    g.CreateCompatibleDC.restype = g.CreateFontW.restype = g.SelectObject.restype = C.c_void_p
    g.SelectObject.argtypes = [C.c_void_p, C.c_void_p]
    g.GetGlyphOutlineW.argtypes = [C.c_void_p, W.UINT, W.UINT, C.c_void_p, W.DWORD, C.c_void_p, C.c_void_p]
    g.GetTextFaceW.argtypes = [C.c_void_p, C.c_int, W.LPWSTR]
    g.CreateFontW.argtypes = [C.c_int] * 5 + [W.DWORD] * 8 + [W.LPCWSTR]
    del u
    dc, mat = g.CreateCompatibleDC(None), MAT2(1 << 16, 0, 0, 1 << 16)
    glyphs, data = [], bytearray()
    for _, style, em in SIZES:
        path = os.path.join(font_dir, f"NotoSans-{style}.ttf")
        if not g.AddFontResourceExW(path, 0x10, None):   # FR_PRIVATE: this process only
            raise SystemExit("can't load " + path)
        face = "Noto Sans" if style == "Regular" else "Noto Sans " + style
        g.SelectObject(dc, g.CreateFontW(-em, 0, 0, 0, 400 if style == "Regular" else 600, 0, 0, 0, 1, 0, 0, 4, 0, face))
        name = C.create_unicode_buffer(64)
        g.GetTextFaceW(dc, 64, name)
        if not name.value.startswith("Noto Sans"):   # GDI silently picks another font when the name is unknown
            raise SystemExit(f"{face}: got {name.value} instead")
        for ch in CHARS:
            m = GLYPHMETRICS()
            n = g.GetGlyphOutlineW(dc, ch, 6, C.byref(m), 0, None, C.byref(mat))   # GGO_GRAY8_BITMAP: 0..64
            if n == 0xFFFFFFFF or n < 0:
                raise SystemExit(f"{face}: no glyph for {ch}")
            buf = C.create_string_buffer(max(n, 1))
            if n:
                g.GetGlyphOutlineW(dc, ch, 6, C.byref(m), n, buf, C.byref(mat))
            else:
                m.w = m.h = 0
            glyphs.append((m.w, m.h, m.x, m.y, m.adv, len(data)))
            pitch = (m.w + 3) & ~3
            for y in range(m.h):
                data += bytes(min(255, v * 255 // 64) for v in buf.raw[y * pitch:y * pitch + m.w])
    with open(out, "w", encoding="ascii", newline="\n") as f:
        f.write("/* Made by tools/bake_font.py from Noto Sans, (c) Google, SIL Open Font License 1.1 (licenses/). */\n")
        f.write("enum { %s, F_N };\n" % ", ".join(n for n, _, _ in FONTS))
        f.write("static const unsigned char font_em[F_N] = { %s };\n" % ", ".join(str(em) for _, _, em in FONTS))
        f.write("static const struct { unsigned char w, h; short x, y, adv; unsigned off; } font_glyph[%d][%d] = {\n" % (len(SIZES), len(CHARS)))
        for i in range(len(SIZES)):
            f.write("{" + ",".join("{%d,%d,%d,%d,%d,%d}" % x for x in glyphs[i * len(CHARS):(i + 1) * len(CHARS)]) + "},\n")
        f.write("};\nstatic const unsigned char font_px[] = {\n")
        for i in range(0, len(data), 64):
            f.write(",".join(map(str, data[i:i + 64])) + ",\n")
        f.write("};\n")
