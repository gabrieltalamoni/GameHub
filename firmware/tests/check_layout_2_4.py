"""Confere que PanelHomeV2.h usa exatamente as coordenadas de layout-2.4.json.

Verificação estática: não executa o firmware nem substitui a compilação ou a
captura física. Garante que os 14 cartões, os 7 atalhos e o cabeçalho estão nas
posições da referência, dentro de 1280x800 e sem sobreposição entre alvos.
Gráficos e sliders são conferidos como deslocamento dentro do próprio cartão.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LAYOUT = Path(__file__).with_name("layout-2.4.json")
SOURCE = ROOT / "firmware" / "Painel" / "PanelHomeV2.h"

# Âncoras do cabeçalho que não são retângulos desenhados como tal.
ANCHORS = {
    "header.logo": "18+i*7,27,7,28",
    "header.pi": "878,40",
    "header.clock": "1183,40",
    "header.settings": "1200,9,62,58",
}


def main():
    layout = json.loads(LAYOUT.read_text(encoding="utf-8"))
    source = SOURCE.read_text(encoding="utf-8")
    width, height = layout["canvas"]["width"], layout["canvas"]["height"]
    problems = []
    targets = []

    for name, rect in layout["header"].items():
        key = f"header.{name}"
        if key in ANCHORS:
            if ANCHORS[key] not in source:
                problems.append(f"{key}: âncora {ANCHORS[key]} ausente")
        else:
            targets.append((key, rect))
    for tile in layout["tiles"]:
        targets.append((tile["id"], tile["rect"]))
    for button in layout["bottom"]:
        targets.append((button["id"], button["rect"]))

    for name, (x, y, w, h) in targets:
        if not (0 <= x and 0 <= y and x + w <= width and y + h <= height):
            problems.append(f"{name}: fora de {width}x{height}")
        if f"{x},{y},{w},{h}" not in source:
            problems.append(f"{name}: retângulo {x},{y},{w},{h} ausente no header")

    for tile in layout["tiles"]:
        tx, ty, _, _ = tile["rect"]
        for field in ("graph", "slider"):
            if field not in tile:
                continue
            gx, gy, gw, gh = tile[field]
            offset = f"x+{gx - tx},y+{gy - ty}"
            if offset not in source:
                problems.append(f"{tile['id']}.{field}: deslocamento {offset} ausente")
            if not (tx <= gx and ty <= gy and gx + gw <= tx + tile["rect"][2] and gy + gh <= ty + tile["rect"][3]):
                problems.append(f"{tile['id']}.{field}: fora do cartão")

    for i, (name_a, a) in enumerate(targets):
        for name_b, b in targets[i + 1:]:
            if a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]:
                problems.append(f"{name_a} sobrepõe {name_b}")

    if layout["canvas"]["ui_inset"] != 0:
        problems.append("ui_inset da referência não é zero")
    if "static constexpr int G2_TOP=76;" not in source:
        problems.append("G2_TOP não é 76")
    # LovyanGFX converte int32_t como RGB565 e uint32_t como RGB888: um literal
    # de cor sem sufixo u é truncado e sai com cor errada no painel.
    for match in re.finditer(r"0x[0-9A-Fa-f]{6}(?![0-9A-Fa-fuU])", source):
        line = source[:match.start()].count("\n") + 1
        problems.append(f"linha {line}: cor {match.group(0)} sem sufixo u (seria truncada para RGB565)")
    if problems:
        print("FALHOU")
        for problem in problems:
            print(" -", problem)
        return 1
    print(f"OK: {len(targets)} retângulos e {len(ANCHORS)} âncoras de layout-2.4.json presentes "
          f"em PanelHomeV2.h, dentro de {width}x{height} e sem sobreposição.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
