#!/usr/bin/env python3
"""Gera os recursos internos (flash) da Guition 2.6: fontes A4 e ícones A8.

Saídas:
  firmware/Painel/assets/GH26Fonts.h  — atlas A4 da Roboto (SIL OFL 1.1)
  firmware/Painel/assets/GH26Icons.h  — ícones vetoriais rasterizados em A8

Os ícones são desenhados aqui (não copiados de pacotes de terceiros) com
supersampling 8x e redução LANCZOS. As fontes vêm da Roboto variável instalada
no Windows; o caminho pode ser passado com --font. Uso:
  python firmware/tools/gerar_recursos_26.py
"""
import argparse
import math
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / "firmware" / "Painel" / "assets"
DEFAULT_FONT = Path.home() / "AppData/Local/Microsoft/Windows/Fonts/Roboto-VariableFont_wdth,wght.ttf"

# Conjunto de texto: ASCII, Latin-1 (acentos do português) e pontuação usada na UI.
TEXT_CHARS = [chr(c) for c in range(0x20, 0x7F)] + [chr(c) for c in range(0xA0, 0x100)] + \
    list("•…–—→←↑↓€")
CLOCK_CHARS = list("0123456789:-")

# nome, peso, tamanho em px, conjunto
FONTS = [
    ("r16", 400, 16, TEXT_CHARS),
    ("r18", 400, 18, TEXT_CHARS),
    ("r20", 400, 20, TEXT_CHARS),
    ("r28", 400, 28, TEXT_CHARS),
    ("r40", 400, 40, TEXT_CHARS),
    ("m18", 500, 18, TEXT_CHARS),
    ("m22", 500, 22, TEXT_CHARS),
    ("b22", 700, 22, TEXT_CHARS),
    ("b28", 700, 28, TEXT_CHARS),
    ("b30", 700, 30, TEXT_CHARS),
    ("b46", 700, 46, TEXT_CHARS),
    ("clock", 600, 190, CLOCK_CHARS),
]


def notdef_signature(font):
    mask, _ = font.getmask2("￿", mode="L", anchor="ls")
    return mask.size, Image.Image()._new(mask).tobytes()


def build_font(path, name, weight, size, chars):
    font = ImageFont.truetype(str(path), size)
    font.set_variation_by_axes([weight, 100])
    ascent, descent = font.getmetrics()
    missing = notdef_signature(font)
    glyphs, blob = [], bytearray()
    for ch in sorted(set(chars), key=ord):
        mask, (ox, oy) = font.getmask2(ch, mode="L", anchor="ls")
        w, h = mask.size
        px = Image.Image()._new(mask).tobytes()
        if ch != " " and (w, h) == missing[0] and px == missing[1]:
            continue  # glifo inexistente na fonte: o firmware troca por "·"
        if w > 255 or h > 255:
            raise SystemExit(f"glifo grande demais em {name}: {ch!r} {w}x{h}")
        offset = len(blob)
        nib = [(v * 15 + 127) // 255 for v in px]
        if len(nib) % 2:
            nib.append(0)
        for i in range(0, len(nib), 2):
            blob.append((nib[i] << 4) | nib[i + 1])
        adv = int(round(font.getlength(ch) * 64))
        glyphs.append((ord(ch), offset, w, h, ox, oy, adv))
    out = [f"static const uint8_t {name}_a4[] GH26_FLASH = {{"]
    for i in range(0, len(blob), 32):
        out.append("  " + ",".join(str(b) for b in blob[i:i + 32]) + ",")
    out.append("};")
    out.append(f"static const Glyph {name}_glyphs[] GH26_FLASH = {{")
    for g in glyphs:
        out.append("  {%d,%d,%d,%d,%d,%d,%d}," % g)
    out.append("};")
    out.append(f"static const Font {name} = {{{size},{ascent},{descent},{len(glyphs)},{name}_glyphs,{name}_a4}};")
    return "\n".join(out), len(blob) + len(glyphs) * 16


# ---------------------------------------------------------------- ícones

SS = 8  # supersampling


class Pen:
    """Desenho em grade 48×48 lógica, escalado ao tamanho final × SS."""

    def __init__(self, size):
        self.size = size
        self.k = size * SS / 48.0
        self.img = Image.new("L", (size * SS, size * SS), 0)
        self.d = ImageDraw.Draw(self.img)

    def p(self, x, y):
        return (x * self.k, y * self.k)

    def w(self, v):
        return max(1, int(round(v * self.k)))

    def line(self, pts, width=3.2, fill=255):
        pts = [self.p(*q) for q in pts]
        self.d.line(pts, fill=fill, width=self.w(width), joint="curve")
        r = self.w(width) / 2
        for (x, y) in pts:  # pontas arredondadas
            self.d.ellipse((x - r, y - r, x + r, y + r), fill=fill)

    def rrect(self, x0, y0, x1, y1, r, width=3.2, fill=None, outline=255):
        box = (*self.p(x0, y0), *self.p(x1, y1))
        if fill is not None:
            self.d.rounded_rectangle(box, radius=r * self.k, fill=fill)
        if width:
            self.d.rounded_rectangle(box, radius=r * self.k, outline=outline, width=self.w(width))

    def circle(self, cx, cy, r, width=3.2, fill=None, outline=255):
        box = (*self.p(cx - r, cy - r), *self.p(cx + r, cy + r))
        if fill is not None:
            self.d.ellipse(box, fill=fill)
        if width:
            self.d.ellipse(box, outline=outline, width=self.w(width))

    def arc(self, cx, cy, r, a0, a1, width=3.2):
        box = (*self.p(cx - r, cy - r), *self.p(cx + r, cy + r))
        self.d.arc(box, a0, a1, fill=255, width=self.w(width))
        for a in (a0, a1):
            t = math.radians(a)
            x, y = cx + r * math.cos(t), cy + r * math.sin(t)
            rr = width / 2
            self.d.ellipse((*self.p(x - rr, y - rr), *self.p(x + rr, y + rr)), fill=255)

    def poly(self, pts, fill=255):
        self.d.polygon([self.p(*q) for q in pts], fill=fill)

    def outline_of(self, shape, width=3.2):
        """Contorno de uma silhueta preenchida (Image L) com espessura em unidades."""
        px = self.w(width)
        size = px * 2 + 1
        inner = shape.filter(ImageFilter.MinFilter(size if size % 2 else size + 1))
        ring = ImageChops.subtract(shape, inner)
        self.img = ImageChops.lighter(self.img, ring)
        self.d = ImageDraw.Draw(self.img)

    def blank(self):
        img = Image.new("L", self.img.size, 0)
        return img, ImageDraw.Draw(img)

    def done(self):
        return self.img.resize((self.size, self.size), Image.LANCZOS)


def cloud_shape(pen, dx=0, dy=0, s=1.0):
    img, d = pen.blank()
    k = pen.k

    def e(cx, cy, r):
        cx, cy, r = dx + cx * s, dy + cy * s, r * s
        d.ellipse(((cx - r) * k, (cy - r) * k, (cx + r) * k, (cy + r) * k), fill=255)
    e(17, 27, 8)
    e(27, 21, 11)
    e(36, 28, 7)
    d.rounded_rectangle(((dx + 9 * s) * k, (dy + 25 * s) * k, (dx + 43 * s) * k, (dy + 35 * s) * k),
                        radius=5 * s * k, fill=255)
    return img


def icon(name, size):
    p = Pen(size)
    if name == "home":
        p.line([(6, 23), (24, 8), (42, 23)])
        p.line([(11, 20), (11, 41), (37, 41), (37, 20)])
        p.line([(20, 41), (20, 30), (28, 30), (28, 41)])
    elif name == "layers":
        p.line([(24, 6), (42, 15), (24, 24), (6, 15), (24, 6)])
        p.line([(6, 24), (24, 33), (42, 24)])
        p.line([(6, 33), (24, 42), (42, 33)])
    elif name == "monitor":
        p.rrect(5, 8, 43, 33, 3)
        p.line([(24, 34), (24, 40)])
        p.line([(15, 41), (33, 41)])
    elif name == "tv":
        p.rrect(4, 9, 44, 36, 3)
        p.line([(13, 37), (10, 42)])
        p.line([(35, 37), (38, 42)])
    elif name == "camera":
        p.rrect(5, 14, 43, 40, 5)
        p.line([(17, 14), (19, 9), (29, 9), (31, 14)])
        p.circle(24, 27, 7.5)
    elif name == "chart":
        for x, top in ((9, 30), (17, 20), (25, 26), (33, 11), (41, 22)):
            p.line([(x, 41), (x, top)], width=4)
    elif name == "gear":
        pts = []
        for i in range(16):
            a0 = math.radians(i * 22.5 - 6)
            a1 = math.radians(i * 22.5 + 6)
            r = 17 if i % 2 == 0 else 13
            pts += [(24 + r * math.cos(a0), 24 + r * math.sin(a0)), (24 + r * math.cos(a1), 24 + r * math.sin(a1))]
        shape, d = p.blank()
        d.polygon([p.p(*q) for q in pts], fill=255)
        p.outline_of(shape, 3)
        p.circle(24, 24, 5.5, width=3)
    elif name == "gamepad":
        shape, d = p.blank()
        k = p.k
        d.rounded_rectangle((7 * k, 14 * k, 41 * k, 31 * k), radius=8 * k, fill=255)
        d.ellipse((4 * k, 18 * k, 20 * k, 40 * k), fill=255)
        d.ellipse((28 * k, 18 * k, 44 * k, 40 * k), fill=255)
        p.outline_of(shape, 3)
        p.line([(14, 21), (14, 29)], width=2.8)
        p.line([(10, 25), (18, 25)], width=2.8)
        p.circle(33, 22, 1.8, width=0, fill=255)
        p.circle(37, 26, 1.8, width=0, fill=255)
    elif name == "ceiling":
        p.line([(7, 13), (41, 13)], width=4)
        p.line([(24, 20), (24, 33)])
        p.line([(15, 19), (9, 30)])
        p.line([(33, 19), (39, 30)])
    elif name == "thermo":
        p.rrect(19, 4, 29, 31, 5, width=3)
        p.circle(24, 36, 8, width=3)
        p.line([(24, 15), (24, 34)], width=3.4)
        p.circle(24, 36, 4.2, width=0, fill=255)
    elif name == "bolt":
        pts = [(28, 3), (9, 27), (22, 27), (19, 45), (39, 19), (26, 19), (28, 3)]
        p.line(pts, width=3)
    elif name == "calendar":
        p.rrect(6, 10, 42, 42, 4)
        p.line([(6, 19), (42, 19)])
        p.line([(15, 5), (15, 13)])
        p.line([(33, 5), (33, 13)])
        for (x, y) in ((15, 27), (24, 27), (33, 27), (15, 35), (24, 35)):
            p.circle(x, y, 2.2, width=0, fill=255)
    elif name == "run":
        p.circle(31, 8, 4.4, width=0, fill=255)
        p.line([(28, 16), (22, 28)], width=4.4)
        p.line([(27, 18), (19, 21), (15, 27)], width=3.6)
        p.line([(27, 18), (33, 24), (39, 24)], width=3.6)
        p.line([(22, 28), (30, 34), (28, 44)], width=4)
        p.line([(22, 28), (16, 37), (8, 38)], width=4)
    elif name == "wrench":
        shape, d = p.blank()
        k = p.k
        d.ellipse((24 * k, 5 * k, 43 * k, 24 * k), fill=255)
        d.line((10 * k, 38 * k, 30 * k, 18 * k), fill=255, width=int(8 * k))
        d.ellipse((6 * k, 34 * k, 14 * k, 42 * k), fill=255)
        d.ellipse((32 * k, 4 * k, 46 * k, 15 * k), fill=0)
        d.polygon([p.p(36, 4), p.p(46, 4), p.p(46, 14)], fill=0)
        p.img = ImageChops.lighter(p.img, shape)
        p.d = ImageDraw.Draw(p.img)
    elif name == "clapper":
        p.rrect(6, 20, 42, 42, 2)
        p.line([(6, 13), (40, 6), (41.5, 13), (7.5, 20), (6, 13)], width=3)
        p.line([(15, 11), (19, 17)], width=2.8)
        p.line([(25, 9), (29, 15)], width=2.8)
        p.line([(34, 7), (38, 13)], width=2.8)
    elif name == "moon":
        shape, d = p.blank()
        k = p.k
        d.ellipse((7 * k, 7 * k, 41 * k, 41 * k), fill=255)
        d.ellipse((18 * k, 1 * k, 48 * k, 31 * k), fill=0)
        p.outline_of(shape, 3)
    elif name == "power":
        p.arc(24, 26, 15, -55, 235)
        p.line([(24, 5), (24, 22)])
    elif name == "chevron":
        p.line([(18, 11), (31, 24), (18, 37)], width=4)
    elif name == "logo":
        pts = [(24 + 21 * math.cos(math.radians(a)), 24 + 21 * math.sin(math.radians(a))) for a in range(-90, 271, 60)]
        p.line(pts, width=4.2)
        p.arc(24, 24, 9.5, 30, 325, width=4.2)
        p.line([(24, 24), (33.5, 24), (33.5, 29)], width=4.2)
    elif name in ("sun", "cloud", "suncloud", "rain", "storm", "fog"):
        if name == "sun":
            p.circle(24, 24, 8)
            for i in range(8):
                a = math.radians(i * 45)
                p.line([(24 + 13 * math.cos(a), 24 + 13 * math.sin(a)), (24 + 18 * math.cos(a), 24 + 18 * math.sin(a))])
        else:
            dy = -5 if name in ("rain", "storm", "fog") else 0
            if name == "suncloud":
                p.arc(16, 17, 7, 150, 330)
                for a in (180, 225, 270, 315):
                    t = math.radians(a)
                    p.line([(16 + 11 * math.cos(t), 17 + 11 * math.sin(t)), (16 + 14.5 * math.cos(t), 17 + 14.5 * math.sin(t))], width=2.8)
                p.outline_of(cloud_shape(p, 6, 6, 0.85), 3)
            else:
                p.outline_of(cloud_shape(p, 0, dy), 3)
            if name == "rain":
                for x in (16, 24, 32):
                    p.line([(x, 36), (x - 3, 44)], width=3)
            elif name == "storm":
                p.line([(25, 32), (20, 39), (27, 39), (22, 46)], width=3)
            elif name == "fog":
                p.line([(10, 38), (38, 38)], width=3)
                p.line([(14, 44), (34, 44)], width=3)
    elif name == "window":
        p.rrect(9, 5, 39, 43, 2)
        p.line([(24, 6), (24, 42)], width=2.4)
        for y in (13, 21, 29, 37):
            p.line([(12, y), (36, y)], width=1.6)
    else:
        raise SystemExit(f"ícone desconhecido: {name}")
    return p.done()


ICONS = [
    # nome, tamanho
    ("logo", 46), ("home", 34), ("layers", 34), ("monitor", 34), ("camera", 34), ("chart", 34), ("gear", 34),
    ("gamepad", 34), ("ceiling", 34), ("tv", 34), ("monitor", 30), ("tv", 30),
    ("thermo", 40), ("bolt", 40), ("calendar", 40), ("run", 40),
    ("sun", 40), ("cloud", 40), ("suncloud", 40), ("rain", 40), ("storm", 40), ("fog", 40), ("moon", 40),
    ("wrench", 34), ("clapper", 34), ("moon", 34), ("power", 34), ("monitor", 32), ("power", 40),
    ("chevron", 20), ("window", 22), ("power", 22),
]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--font", type=Path, default=DEFAULT_FONT)
    ap.add_argument("--preview", type=Path, help="PNG com a folha de ícones e fontes (opcional)")
    args = ap.parse_args()
    if not args.font.is_file():
        raise SystemExit(f"Fonte não encontrada: {args.font}")

    parts, total = [], 0
    for name, weight, size, chars in FONTS:
        code, n = build_font(args.font, name, weight, size, chars)
        parts.append(code)
        total += n
    fonts_h = [
        "// Gerado por firmware/tools/gerar_recursos_26.py. Não editar à mão.",
        "// Roboto (Google), SIL Open Font License 1.1 — assets/LICENCA-ROBOTO.txt.",
        "// A4: 2 pixels por byte, nibble alto primeiro; cada glifo começa em byte novo.",
        "// x/y relativos à origem na linha de base; avanço em 1/64 px; sem kerning.",
        "#pragma once",
        "#include <stdint.h>",
        "#ifdef ARDUINO",
        "#include <Arduino.h>",
        "#define GH26_FLASH PROGMEM",
        "#else",
        "#define GH26_FLASH",
        "#endif",
        "namespace gh26font {",
        "struct Glyph { uint32_t codepoint, offset; uint8_t w, h; int16_t x, y; uint16_t advance64; };",
        "struct Font { uint8_t px, ascent, descent; uint16_t count; const Glyph* glyphs; const uint8_t* a4; };",
        *parts,
        "}  // namespace gh26font",
        "",
    ]
    (ASSETS / "GH26Fonts.h").write_text("\n".join(fonts_h), encoding="utf-8")

    icon_parts, seen, sheet = [], set(), []
    for name, size in ICONS:
        ident = f"{name}_{size}"
        if ident in seen:
            continue
        seen.add(ident)
        img = icon(name, size)
        sheet.append((ident, img))
        data = img.tobytes()
        icon_parts.append(f"static const uint8_t {ident}_a8[] GH26_ICON_FLASH = {{")
        for i in range(0, len(data), 40):
            icon_parts.append("  " + ",".join(str(b) for b in data[i:i + 40]) + ",")
        icon_parts.append("};")
        icon_parts.append(f"static const Icon {ident} = {{{size},{size},{ident}_a8}};")
        total += len(data)
    icons_h = [
        "// Gerado por firmware/tools/gerar_recursos_26.py. Não editar à mão.",
        "// Ícones vetoriais próprios do GameHub, A8 (cobertura 0..255).",
        "#pragma once",
        "#include <stdint.h>",
        "#ifdef ARDUINO",
        "#include <Arduino.h>",
        "#define GH26_ICON_FLASH PROGMEM",
        "#else",
        "#define GH26_ICON_FLASH",
        "#endif",
        "namespace gh26icon {",
        "struct Icon { uint16_t w, h; const uint8_t* a8; };",
        *icon_parts,
        "}  // namespace gh26icon",
        "",
    ]
    (ASSETS / "GH26Icons.h").write_text("\n".join(icons_h), encoding="utf-8")
    print(f"fontes {len(FONTS)}, ícones {len(seen)}, ~{total // 1024} KiB de dados em flash")

    if args.preview:
        cols = 8
        cell = 56
        rows = (len(sheet) + cols - 1) // cols
        im = Image.new("RGB", (cols * cell, rows * cell), (9, 11, 12))
        for i, (_, img) in enumerate(sheet):
            x, y = (i % cols) * cell, (i // cols) * cell
            lime = Image.new("RGB", img.size, (198, 255, 0))
            im.paste(lime, (x + (cell - img.width) // 2, y + (cell - img.height) // 2), img)
        im.save(args.preview)


if __name__ == "__main__":
    main()
