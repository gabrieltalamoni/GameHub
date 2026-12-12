#!/usr/bin/env python3
"""Regressão visual da Guition 2.6 no simulador de host.

Renderiza todos os cenários do simulador (preview_2_6.py) numa pasta
temporária — sem tocar nas referências — e compara cada PNG com a prévia
versionada em firmware/tests/preview-2.6/. Se alguma tela mudar, o comando
falha listando a cena, quantos pixels mudaram e a caixa da diferença.

A faixa inferior da etiqueta "SIMULAÇÃO" (y >= 775) fica fora da comparação:
a fonte da etiqueta varia conforme o sistema (arial.ttf no Windows, fonte
padrão do Pillow no Linux) e não faz parte da interface.

Uso:
  python firmware/tests/regressao_visual.py              # só confere
  python firmware/tests/regressao_visual.py --atualizar  # regrava as referências

Atualize as referências apenas quando a mudança visual for intencional e
revise o diff das imagens antes de registrar. Sem rede e sem equipamento:
só o simulador com o cartão gerado em firmware/tests/build/2.6.
"""
import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

sys.path.insert(0, str(Path(__file__).resolve().parent))
import preview_2_6 as pv

REFERENCIAS = pv.OUT
ETIQUETA_Y = 775  # a etiqueta SIMULAÇÃO é desenhada abaixo desta linha


def renderizar(destino: Path) -> int:
    """Mesma sequência do preview_2_6.main(), mas gravando em `destino`."""
    card = pv.build_package()
    exe = pv.compile_host()
    destino.mkdir(parents=True, exist_ok=True)
    falhas = pv.loader_tests(exe, card)
    for scene in pv.SCENES:
        r = subprocess.run([str(exe), str(destino), str(card) + "/", scene],
                           capture_output=True, text=True, encoding="utf-8")
        falhas += r.returncode != 0
        if r.returncode != 0:
            print(f"  FALHOU simulador · {scene}: {r.stdout.strip()} {r.stderr.strip()}")
        pv.label_png(destino / f"{scene}.bmp", destino / f"{scene}.png", scene + " · cartão válido")
    r = subprocess.run([str(exe), str(destino), "-", "home"],
                       capture_output=True, text=True, encoding="utf-8")
    falhas += r.returncode != 0
    pv.label_png(destino / "home.bmp", destino / "home-sem-cartao.png", "home · sem cartão (sala interna)")
    r = subprocess.run([str(exe), str(destino), str(card) + "/", "home"],
                       capture_output=True, text=True, encoding="utf-8")
    falhas += r.returncode != 0
    pv.label_png(destino / "home.bmp", destino / "home.png", "home · cartão válido")
    shutil.copy(pv.BUILD / "png" / "room_base.png", destino / "arte-sala-base.png")
    shutil.copy(pv.BUILD / "png" / "previa-luzes-acesas.png", destino / "arte-sala-camadas-100.png")
    return falhas


def comparar(referencia: Path, gerada: Path):
    """(pixels diferentes, caixa da diferença) fora da faixa da etiqueta."""
    ref = Image.open(referencia).convert("RGB")
    nova = Image.open(gerada).convert("RGB")
    if ref.size != nova.size:
        return None, f"tamanho {ref.size} -> {nova.size}"
    altura = min(ETIQUETA_Y, ref.height)
    ref = ref.crop((0, 0, ref.width, altura))
    nova = nova.crop((0, 0, nova.width, altura))
    diff = ImageChops.difference(ref, nova)
    caixa = diff.getbbox()
    if caixa is None:
        return 0, None
    pixels = sum(1 for p in diff.getdata() if p != (0, 0, 0))
    return pixels, caixa


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atualizar", action="store_true",
                        help="regrava as prévias de referência com o resultado atual")
    args = parser.parse_args()

    with tempfile.TemporaryDirectory(prefix="gamehub-regressao-") as tmp:
        destino = Path(tmp)
        falhas = renderizar(destino)
        if falhas:
            print(f"FALHAS DO SIMULADOR: {falhas}")
            return 1
        geradas = sorted(p.name for p in destino.glob("*.png"))
        mudaram = []
        for nome in geradas:
            referencia = REFERENCIAS / nome
            if not referencia.exists():
                mudaram.append((nome, "sem referência versionada"))
                continue
            pixels, caixa = comparar(referencia, destino / nome)
            if pixels is None:
                mudaram.append((nome, caixa))
            elif pixels:
                mudaram.append((nome, f"{pixels} pixels diferentes, caixa {caixa}"))
        faltando = sorted(p.name for p in REFERENCIAS.glob("*.png") if p.name not in geradas)
        for nome in faltando:
            mudaram.append((nome, "referência sem cena correspondente no simulador"))

        if args.atualizar:
            for nome in geradas:
                shutil.copy(destino / nome, REFERENCIAS / nome)
            print(f"Referências regravadas: {len(geradas)} imagens em {REFERENCIAS}")
            for nome, motivo in mudaram:
                print(f"  atualizada · {nome}: {motivo}")
            return 0
        if mudaram:
            print("REGRESSÃO VISUAL: telas diferentes das referências:")
            for nome, motivo in mudaram:
                print(f"  MUDOU · {nome}: {motivo}")
            print("Se a mudança for intencional, revise as imagens e rode com --atualizar.")
            return 1
        print(f"REGRESSÃO VISUAL OK: {len(geradas)} imagens idênticas às referências "
              f"(fora a faixa da etiqueta).")
        return 0


if __name__ == "__main__":
    sys.exit(main())
