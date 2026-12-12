#!/usr/bin/env python3
"""Gera o atlas A4 da fonte de identidade do estilo Persona da Guition.

Fonte: Noto Sans Display Condensed ExtraBold Italic (Google), SIL Open Font
License 1.1 — ver firmware/Painel/assets/LICENCA-NOTO.txt. É a condensada
itálica verdadeira aprovada pelo dono (tratamento tipográfico 3): entra só
onde é identidade (lateral, cenas, títulos, números protagonistas e
porcentagem de intensidade); o corpo continua na Roboto de
gerar_recursos_26.py, que este gerador não toca.

Saída: firmware/Painel/assets/GH26PersonaFonts.h, no mesmo formato
A4/Glyph/Font de GH26Fonts.h (reaproveita as estruturas de lá).

Cortes (px): p25 lateral/cenas, p34 títulos, p52 números grandes.
Conjunto: o mesmo da Roboto (ASCII, Latin-1, •…–—€) mais o sinal de menos
U+2212. A Noto não tem U+2212 nem as setas →←↑↓: o menos reaproveita o
glifo do hífen (com o avanço do sinal +, para alinhar com ele) e as setas
ficam de fora — o firmware troca glifo ausente por "·", como já fazia.
Dígitos têm avanço fixo (tabular) imposto aqui: relógio e porcentagem não
dançam quando o número muda.

Uso: python firmware/tools/gerar_fontes_persona.py [--font caminho.ttf]
Sem --font, procura a Noto instalada no sistema (pacote fonts-noto-extra
no Linux; no Windows, passe o caminho do .ttf).
"""
import argparse
from pathlib import Path

from PIL import Image, ImageFont

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / "firmware" / "Painel" / "assets"
CANDIDATES = [
    Path("/usr/share/fonts/truetype/noto/NotoSansDisplay-CondensedExtraBoldItalic.ttf"),
    Path.home() / "AppData/Local/Microsoft/Windows/Fonts/NotoSansDisplay-CondensedExtraBoldItalic.ttf",
]

TEXT_CHARS = [chr(c) for c in range(0x20, 0x7F)] + [chr(c) for c in range(0xA0, 0x100)] + \
    list("•…–—→←↑↓€−")
# nome, tamanho em px
FONTS = [("p25", 25), ("p34", 34), ("p52", 52)]
# Glifo ausente na Noto reaproveitando outro: menos U+2212 <- hífen.
ALIASES = {"−": "-"}


def notdef_signature(font):
    mask, _ = font.getmask2("￿", mode="L", anchor="ls")
    return mask.size, Image.Image()._new(mask).tobytes()


def build_font(path, name, size, chars):
    font = ImageFont.truetype(str(path), size)
    ascent, descent = font.getmetrics()
    missing = notdef_signature(font)
    # Avanço fixo dos dígitos (tabular): o maior avanço entre 0-9, com o
    # glifo recentrado. Na Noto eles já nascem iguais; isto trava a regra.
    digit_adv = max(font.getlength(d) for d in "0123456789")
    plus_adv = font.getlength("+")
    glyphs, blob, skipped = [], bytearray(), []
    for ch in sorted(set(chars), key=ord):
        src = ALIASES.get(ch, ch)
        mask, (ox, oy) = font.getmask2(src, mode="L", anchor="ls")
        w, h = mask.size
        px = Image.Image()._new(mask).tobytes()
        if ch != " " and (w, h) == missing[0] and px == missing[1]:
            skipped.append(ch)
            continue  # glifo inexistente na fonte: o firmware troca por "·"
        if w > 255 or h > 255:
            raise SystemExit(f"glifo grande demais em {name}: {ch!r} {w}x{h}")
        adv = font.getlength(src)
        if ch.isdigit():
            ox += int(round((digit_adv - adv) / 2))
            adv = digit_adv
        elif ch == "−":
            ox += int(round((plus_adv - adv) / 2))
            adv = plus_adv
        offset = len(blob)
        nib = [(v * 15 + 127) // 255 for v in px]
        if len(nib) % 2:
            nib.append(0)
        for i in range(0, len(nib), 2):
            blob.append((nib[i] << 4) | nib[i + 1])
        glyphs.append((ord(ch), offset, w, h, ox, oy, int(round(adv * 64))))
    out = [f"static const uint8_t {name}_a4[] GH26_FLASH = {{"]
    for i in range(0, len(blob), 32):
        out.append("  " + ",".join(str(b) for b in blob[i:i + 32]) + ",")
    out.append("};")
    out.append(f"static const Glyph {name}_glyphs[] GH26_FLASH = {{")
    for g in glyphs:
        out.append("  {%d,%d,%d,%d,%d,%d,%d}," % g)
    out.append("};")
    out.append(f"static const Font {name} = {{{size},{ascent},{descent},{len(glyphs)},{name}_glyphs,{name}_a4}};")
    # Custo em flash: bitmap A4 + tabela de glifos (Glyph tem 16 bytes).
    return "\n".join(out), len(blob), len(glyphs), skipped


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--font", type=Path, help="caminho do NotoSansDisplay-CondensedExtraBoldItalic.ttf")
    args = ap.parse_args()
    path = args.font or next((p for p in CANDIDATES if p.is_file()), None)
    if not path or not path.is_file():
        raise SystemExit("Fonte Noto Sans Display Condensed ExtraBold Italic não encontrada; passe --font.")

    parts, total = [], 0
    for name, size in FONTS:
        code, blob, count, skipped = build_font(path, name, size, TEXT_CHARS)
        parts.append(code)
        cost = blob + count * 16
        total += cost
        print(f"{name} ({size}px): {count} glifos, bitmap {blob} B + tabela {count * 16} B = {cost} B"
              + (f"; sem glifo na fonte: {''.join(skipped)}" if skipped else ""))
    header = [
        "// Gerado por firmware/tools/gerar_fontes_persona.py. Não editar à mão.",
        "// Noto Sans Display Condensed ExtraBold Italic (Google), SIL Open Font",
        "// License 1.1 — assets/LICENCA-NOTO.txt. Identidade do estilo Persona:",
        "// lateral, cenas, títulos, números protagonistas e intensidade.",
        "// A4: 2 pixels por byte, nibble alto primeiro; cada glifo começa em byte novo.",
        "// x/y relativos à origem na linha de base; avanço em 1/64 px; sem kerning.",
        "// Dígitos com avanço fixo; U+2212 reaproveita o hífen; setas ausentes na",
        "// fonte ficam de fora (o firmware mostra \"·\").",
        "#pragma once",
        "#include \"GH26Fonts.h\"",
        "namespace gh26font {",
        *parts,
        "}  // namespace gh26font",
        "",
    ]
    (ASSETS / "GH26PersonaFonts.h").write_text("\n".join(header), encoding="utf-8")
    print(f"total Persona: {total} B ({total / 1024:.1f} KiB) de flash")


if __name__ == "__main__":
    main()
