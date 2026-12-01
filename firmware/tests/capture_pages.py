"""Captura cada aba da Guition pela rede e monta uma folha de contato.

Usa /aba?n=N para trocar a aba e /tela.bmp?s=1 para ler o framebuffer.
Não toca na tela nem grava nada no painel.
"""
import io
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

HOST = "http://192.168.3.108"
OUT = Path(__file__).resolve().parent / "paginas-2.4"
PAGES = [
    (0, "Casa"), (1, "Luzes"), (2, "LEDs"), (3, "PC"), (4, "TV"),
    (6, "Consoles"), (7, "Desligar"), (8, "Historico"), (9, "Painel"),
    (10, "Cameras"), (12, "Menu-Casa"), (13, "Menu-Equipamentos"),
]


def fetch(url, binary=False):
    result = subprocess.run(["curl", "-s", "-m", "90", url], capture_output=True, check=True)
    return result.stdout if binary else result.stdout.decode("utf-8", "replace")


def main():
    OUT.mkdir(exist_ok=True)
    shots = []
    for number, name in PAGES:
        fetch(f"{HOST}/aba?n={number}")
        time.sleep(1.2)
        raw = fetch(f"{HOST}/tela.bmp?s=1", binary=True)
        image = Image.open(io.BytesIO(raw))
        image.load()
        path = OUT / f"{number:02d}-{name}-1280x800.png"
        image.convert("RGB").save(path)
        shots.append((name, image.convert("RGB")))
        print(f"{name:18} {image.size[0]}x{image.size[1]}  {path.name}")
    fetch(f"{HOST}/aba?n=11")
    columns, rows = 3, 4
    cell = (426, 266)
    sheet = Image.new("RGB", (columns * cell[0], rows * cell[1]), (8, 9, 10))
    for index, (name, image) in enumerate(shots):
        thumb = image.resize(cell, Image.Resampling.LANCZOS)
        sheet.paste(thumb, ((index % columns) * cell[0], (index // columns) * cell[1]))
    sheet.save(OUT / "folha-de-contato.png")
    print("folha:", OUT / "folha-de-contato.png")
    return 0


if __name__ == "__main__":
    sys.exit(main())
