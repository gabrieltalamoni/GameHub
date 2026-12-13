#!/usr/bin/env python3
"""Prévias SIMULADAS e testes de host da Guition 2.6.

1. Gera a arte da sala e o pacote do cartão (gerar_sala_26 + preparar_assets)
   em firmware/tests/build/2.6 (fora do Git).
2. Compila preview-2.6.cpp com o código real dos headers do firmware.
3. Testa o carregador: cartão válido, ausente, byte trocado, caminho inválido,
   duplicata, versão errada e camada truncada.
4. Renderiza os cenários e salva PNGs marcados "SIMULAÇÃO" em
   firmware/tests/preview-2.6/.
Uso: python firmware/tests/preview_2_6.py
"""
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
TESTS = ROOT / "firmware" / "tests"
TOOLS = ROOT / "firmware" / "tools"
BUILD = TESTS / "build" / "2.6"
OUT = TESTS / "preview-2.6"
def _arduinojson_src():
    """Pasta src/ do ArduinoJson: ARDUINOJSON_SRC (CI) ou instalação local.

    Na CI o workflow baixa o ArduinoJson 7.4.3 oficial, confere o SHA-256 e
    aponta ARDUINOJSON_SRC para a pasta src/ extraída. Localmente vale a
    biblioteca instalada pelo Arduino IDE/arduino-cli nos caminhos usuais.
    """
    candidatos = []
    env = os.environ.get("ARDUINOJSON_SRC")
    if env:
        candidatos.append(Path(env))
    candidatos += [
        Path.home() / "Documents" / "Arduino" / "libraries" / "ArduinoJson" / "src",
        Path.home() / "Arduino" / "libraries" / "ArduinoJson" / "src",
    ]
    for c in candidatos:
        if (c / "ArduinoJson.h").is_file():
            return c
    raise SystemExit(
        "ArduinoJson.h não encontrado. Defina ARDUINOJSON_SRC para a pasta "
        "src/ do ArduinoJson 7.4.3 ou instale a biblioteca pelo Arduino IDE.")


JSON_LIB = _arduinojson_src()
SCENES = ["home", "home-apagada", "home-acesa", "home-eventos", "descanso-eventos", "home-offline", "home-indisponivel", "home-confirmar",
          "casa", "equipamentos", "cameras", "configuracoes", "descanso", "descanso-noite",
          "descanso-fusao", "descanso-aberto", "descanso-offline",
          "personalizado", "personalizado-editar", "iluminacao-7", "home-offline-selo", "configuracoes-diagnostico",
          "configuracoes-arte", "cabecalho-aberto", "cabecalho-cache",
          "persona-home", "persona-toque", "persona-intensidade", "persona-luzes", "persona-detalhe",
          "persona-casa", "persona-cameras", "persona-jogos", "persona-futebol", "persona-configuracoes",
          "persona-descanso", "persona-offline", "persona-luz-lenta",
          "persona-luz-aguardando", "persona-luz-falha", "persona-luz-cache",
          "persona-neutro-home", "persona-neutro-luzes", "persona-neutro-configuracoes"]


def run(cmd, **kw):
    return subprocess.run([str(c) for c in cmd], check=True, **kw)


def build_package():
    if BUILD.exists():
        shutil.rmtree(BUILD)
    BUILD.mkdir(parents=True)
    run([sys.executable, TOOLS / "gerar_sala_26.py", "--out", BUILD / "png"])
    card = BUILD / "cartao"
    (card / "gamehub" / "assets").mkdir(parents=True)
    run([sys.executable, TOOLS / "preparar_assets.py", "--spec", BUILD / "png" / "assets-2.6.json",
         "--source-dir", BUILD / "png", "--out-dir", card / "gamehub" / "assets" / "2.6"])
    return card


def compile_host():
    model = (ROOT / "firmware/Painel/Model.h").read_text(encoding="utf-8")
    model = "\n".join(l for l in model.splitlines()
                      if not l.startswith("#include <Arduino.h>") and not l.startswith('#include "board_hal.h"'))
    (BUILD / "ModelForHost.h").write_text(model, encoding="utf-8")
    exe = BUILD / "preview-2.6.exe"
    for compiler in (["python", "-m", "ziglang", "c++"], ["g++"], ["clang++"]):
        try:
            subprocess.run(compiler + ["--version"], capture_output=True, check=True)
        except Exception:
            continue
        run(compiler + ["-std=c++17", "-O2", "-Wall", "-Wno-unused-function", "-Wno-unused-variable",
                        "-I", BUILD, "-I", ROOT / "firmware" / "Painel", "-I", JSON_LIB,
                        "-o", exe, TESTS / "preview-2.6.cpp"])
        return exe
    raise SystemExit("Nenhum compilador C++ de host disponível")


def variant(card, name, change):
    dst = BUILD / ("cartao-" + name)
    shutil.copytree(card, dst)
    change(dst / "gamehub" / "assets" / "2.6")
    return dst


def edit_manifest(fn):
    def apply(base):
        m = json.loads((base / "manifest.json").read_text(encoding="utf-8"))
        fn(m)
        (base / "manifest.json").write_text(json.dumps(m), encoding="utf-8")
    return apply


def flip_byte(base):
    p = base / "room" / "room_base.rgb565"
    data = bytearray(p.read_bytes())
    data[1000] ^= 0x55
    p.write_bytes(data)


def truncate_mask(base):
    p = base / "room" / "room_tv_glow.a8"
    p.write_bytes(p.read_bytes()[:-10])


def loader_tests(exe, card):
    cases = [
        ("válido", str(card) + "/", 0, "Arte 2.6 carregada"),
        ("sem cartão", "-", 1, "Sem cartão"),
        ("byte trocado", str(variant(card, "sha", flip_byte)) + "/", 1, "SHA-256 diferente"),
        ("caminho inválido", str(variant(card, "path", edit_manifest(
            lambda m: m["assets"].append(dict(m["assets"][0], path="../segredo.rgb565"))))) + "/", 1, "Caminho inválido"),
        ("duplicata", str(variant(card, "dup", edit_manifest(
            lambda m: m["assets"].append(dict(m["assets"][1]))))) + "/", 1, "duplicado"),
        ("versão", str(variant(card, "ver", edit_manifest(lambda m: m.update(firmware_target="2.5"))))
         + "/", 1, "incompatível"),
        ("camada truncada", str(variant(card, "trunc", truncate_mask)) + "/", 0, "1 camada(s) ausente(s)"),
    ]
    failed = 0
    for name, root, code, expect in cases:
        r = subprocess.run([str(exe), str(OUT), root, "loader"], capture_output=True, text=True, encoding="utf-8")
        ok = r.returncode == code and expect in r.stdout
        failed += not ok
        print(f"  {'PASSOU' if ok else 'FALHOU'} carregador · {name}: {r.stdout.strip()}")
    return failed


def label_png(bmp, png, title):
    im = Image.open(bmp).convert("RGB")
    d = ImageDraw.Draw(im)
    try:
        font = ImageFont.truetype("arial.ttf", 14)
    except OSError:
        font = ImageFont.load_default()
    tag = f"SIMULAÇÃO · {title}"
    w = d.textlength(tag, font=font) + 16
    d.rectangle((1280 - w - 6, 782, 1274, 799), fill=(200, 30, 30))
    d.text((1280 - w + 2, 783), tag, fill=(255, 255, 255), font=font)
    im.save(png)
    bmp.unlink()


def main():
    card = build_package()
    exe = compile_host()
    OUT.mkdir(exist_ok=True)
    failed = loader_tests(exe, card)
    for scene in SCENES:
        r = subprocess.run([str(exe), str(OUT), str(card) + "/", scene], capture_output=True, text=True, encoding="utf-8")
        print(f"  {'PASSOU' if r.returncode == 0 else 'FALHOU'} {scene}: {r.stdout.strip().splitlines()[-1] if r.stdout.strip() else ''} {r.stderr.strip()}")
        failed += r.returncode != 0
        label_png(OUT / f"{scene}.bmp", OUT / f"{scene}.png", scene + " · cartão válido")
    r = subprocess.run([str(exe), str(OUT), "-", "home"], capture_output=True, text=True, encoding="utf-8")
    print(f"  {'PASSOU' if r.returncode == 0 else 'FALHOU'} home sem cartão: {r.stdout.strip().splitlines()[-1]}")
    failed += r.returncode != 0
    label_png(OUT / "home.bmp", OUT / "home-sem-cartao.png", "home · sem cartão (sala interna)")
    r = subprocess.run([str(exe), str(OUT), str(card) + "/", "home"], capture_output=True, text=True, encoding="utf-8")
    label_png(OUT / "home.bmp", OUT / "home.png", "home · cartão válido")
    shutil.copy(BUILD / "png" / "room_base.png", OUT / "arte-sala-base.png")
    shutil.copy(BUILD / "png" / "previa-luzes-acesas.png", OUT / "arte-sala-camadas-100.png")
    print("FALHAS:", failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
