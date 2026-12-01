"""Detecta colisão entre conteúdo desenhado, não entre alvos de toque.

Lê o trace gerado por preview_home_v2.py (todas as chamadas de desenho com
coordenadas) e calcula a caixa real de cada texto com as métricas das fontes
LovyanGFX, incluindo escala, alinhamento e truncamento por limite.

Regra: uma forma que contém o texto por inteiro é recipiente (cartão, pílula).
Só a interseção parcial conta como colisão — é o caso do círculo do ícone
invadindo o número da temperatura.
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from preview_home_v2 import FONTS, ROOT

TRACE = ROOT / "firmware" / "tests" / "preview-2.4-trace.jsonl"
PAGES = ["Inicio", "Casa-menu", "Equipamentos-menu", "Inicio-sem-leituras", "Cameras", "Painel", "Relogio"]
# Formas menores que isto são decoração (ícone, pílula), não recipiente.
DECOR_AREA = 20000


def text_box(entry):
    x, y, font_id, scale, _color, limit, datum = entry["args"]
    font = FONTS[str(font_id)]
    text = entry["text"]
    high = entry.get("scale_y") or scale
    if limit and font.width(text, scale) > limit:
        while text and font.width(text + "...", scale) > limit:
            text = text[:-1]
        text += "..."
    width = font.width(text, scale)
    height = int(font.height * high)
    if datum in (1, 4):
        x -= width
    elif datum in (2, 5):
        x -= width // 2
    if datum >= 3:
        y -= height // 2
    return (x, y, width, height, text)


def shape_box(op, args):
    if op == "rect":
        x, y, w, h = args[:4]
        return (x, y, w, h)
    if op in ("fillround", "round"):
        x, y, w, h = args[:4]
        return (x, y, w, h)
    if op in ("circle", "fillcircle"):
        x, y, r = args[:3]
        return (x - r, y - r, 2 * r, 2 * r)
    return None


def intersects(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def contains(outer, inner):
    return (outer[0] <= inner[0] and outer[1] <= inner[1]
            and inner[0] + inner[2] <= outer[0] + outer[2]
            and inner[1] + inner[3] <= outer[1] + outer[3])


def main():
    if not TRACE.exists():
        print("trace ausente: rode preview_home_v2.py primeiro")
        return 2
    page = 0
    texts, shapes = [], []
    problems = []
    for line in TRACE.read_text(encoding="utf-8-sig").splitlines():
        if not line.startswith("{"):
            continue
        entry = json.loads(line)
        op, args = entry["op"], entry["args"]
        if op == "page":
            problems += audit(PAGES[page] if page < len(PAGES) else f"pagina{page}", texts, shapes)
            page += 1
            texts, shapes = [], []
            continue
        if op == "text":
            texts.append(text_box(entry))
        else:
            box = shape_box(op, args)
            if box and box[2] > 0 and box[3] > 0:
                shapes.append((op, box))
    problems += audit(PAGES[page] if page < len(PAGES) else f"pagina{page}", texts, shapes)
    if problems:
        print(f"FALHOU: {len(problems)} colisões de conteúdo")
        for problem in problems:
            print(" -", problem)
        return 1
    print(f"OK: nenhum texto colide com forma decorativa ou com outro texto nas {page + 1} páginas.")
    return 0


def audit(name, texts, shapes):
    problems = []
    for i, a in enumerate(texts):
        if not a[4].strip():
            continue
        for op, b in shapes:
            if b[2] * b[3] > DECOR_AREA:
                continue
            if intersects(a, b) and not contains(b, a):
                problems.append(f"{name}: texto '{a[4]}' {a[:4]} invade {op} {b}")
        for c in texts[i + 1:]:
            if not c[4].strip():
                continue
            # O negrito é aproximado por um segundo traço deslocado 1-2 px:
            # mesma string e mesma caixa é o mesmo texto, não colisão.
            if a[4] == c[4] and abs(a[0] - c[0]) <= 2 and abs(a[1] - c[1]) <= 2:
                continue
            if intersects(a, c):
                problems.append(f"{name}: texto '{a[4]}' {a[:4]} colide com '{c[4]}' {c[:4]}")
    return problems


if __name__ == "__main__":
    sys.exit(main())
