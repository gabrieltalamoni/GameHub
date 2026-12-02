#!/usr/bin/env python3
"""Converte PNGs limpos em RGB565 LE e A8. Gera manifesto e verifica hashes.
NÃO instala firmware, NÃO grava cartão. Requer Python >=3.10 e Pillow.
Uso: python preparar_assets.py --spec ../especificacao/assets-exemplo.json
    --source-dir ./pngs-limpos --out-dir ./assets-2.6
"""
import argparse
import hashlib
import json
import shutil
import struct
import tempfile
from pathlib import Path, PurePosixPath
from PIL import Image

MAX_PIXELS = 1280 * 800
MAX_TOTAL = 16 * 1024 * 1024
SUPPORTED = {"RGB565_LE": 2, "A8": 1}

def sha256(data):
    return hashlib.sha256(data).hexdigest()

def relative(name):
    p = PurePosixPath(name)
    if not name or p.is_absolute() or ".." in p.parts or "\\" in name or ":" in name or p.as_posix() != name:
        raise ValueError(f"Caminho inválido: {name!r}")
    return p

def convert(path, fmt, w, h):
    # Confirmar dimensões ANTES da decodificação; nenhuma interpolação silenciosa.
    with Image.open(path) as im:
        if im.format != "PNG":
            raise ValueError(f"Formato de origem não PNG: {path}")
        if im.size != (w, h):
            raise ValueError(f"{path}: dimensões {im.size} != {(w,h)}")
        if fmt == "RGB565_LE":
            rgba = im.convert("RGBA")
            if rgba.getchannel("A").getextrema() != (255,255):
                raise ValueError(f"{path}: RGB565 precisa de superfície opaca")
            data = bytearray(2*w*h)
            rgb=rgba.convert("RGB").tobytes()
            for i in range(w*h):
                r,g,b=rgb[3*i:3*i+3]
                struct.pack_into("<H", data, 2*i, ((r>>3)<<11)|((g>>2)<<5)|(b>>3))
            return bytes(data)
        if fmt == "A8":
            if im.mode == "L":
                return im.tobytes()
            if "A" in im.getbands() or "transparency" in im.info:
                return im.convert("RGBA").getchannel("A").tobytes()
            raise ValueError(f"{path}: máscara A8 requer L ou canal alfa")
        raise ValueError(f"Formato não suportado: {fmt}")

def prepare(spec, source, out):
    if out.exists():
        raise ValueError(f"Destino já existe; não sobrescrever: {out}")
    if spec.get("schema_version") != 1 or spec.get("firmware_target") != "2.6":
        raise ValueError("Esquema ou firmware incompatível")
    seen, entries, total = set(), [], 0
    out.parent.mkdir(parents=True,exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix=".gamehub-assets-",dir=out.parent))
    try:
        for a in spec["assets"]:
            dest = relative(a["path"])
            src = (source / relative(a["source"])).resolve()
            if not src.is_relative_to(source.resolve()) or not src.is_file():
                raise ValueError(f"Origem ausente/fora do diretório: {src}")
            key = dest.as_posix().casefold()
            if key in seen or key == "manifest.json":
                raise ValueError(f"Destino duplicado/reservado: {dest}")
            seen.add(key)
            w,h,fmt = a["width"],a["height"],a["format"]
            if type(w) is not int or type(h) is not int or not(0<w<=1280 and 0<h<=800) or w*h>MAX_PIXELS:
                raise ValueError(f"Dimensões inválidas: {w}×{h}")
            if fmt not in SUPPORTED or dest.suffix != {"RGB565_LE":".rgb565","A8":".a8"}[fmt]:
                raise ValueError(f"Formato ou extensão inválida: {fmt}, {dest}")
            size = w*h*SUPPORTED[fmt]
            total += size
            if total > MAX_TOTAL:
                raise ValueError("Orçamento de recursos do conversor excedido (16 MiB). Ajustar após medir.")
            data=convert(src,fmt,w,h)
            if len(data)!=size:
                raise ValueError(f"Tamanho inesperado: {dest}")
            p=tmp/dest
            p.parent.mkdir(parents=True,exist_ok=True)
            p.write_bytes(data)
            digest=sha256(data)
            if sha256(p.read_bytes())!=digest:
                raise ValueError(f"Falha de verificação: {dest}")
            entries.append({"path":dest.as_posix(),"format":fmt,"width":w,"height":h,
                            "stride_bytes":w*SUPPORTED[fmt],"size_bytes":len(data),"sha256":digest})
        if not entries:
            raise ValueError("Nenhum recurso")
        manifest={"schema_version":1,"firmware_target":"2.6","format_note":"RGB565 little-endian; A8 cobertura 0..255",
                  "total_size_bytes":total,"assets":entries}
        (tmp/"manifest.json").write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
        if out.exists():
            raise ValueError("Destino criado por outro processo; abortar")
        tmp.rename(out)
    finally:
        if tmp.exists(): shutil.rmtree(tmp)
    return manifest

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--spec",type=Path,required=True)
    p.add_argument("--source-dir",type=Path,required=True)
    p.add_argument("--out-dir",type=Path,required=True)
    args=p.parse_args()
    try:
        manifest=prepare(json.loads(args.spec.read_text(encoding="utf-8")),args.source_dir.resolve(),args.out_dir.resolve())
    except (OSError,ValueError,KeyError,TypeError) as e:
        p.error(str(e))
    print(f"Gerados {len(manifest['assets'])} recursos, {manifest['total_size_bytes']} bytes. Destino: {args.out_dir}")
    print("Nenhum cartão foi alterado. Integre e valide o loader no firmware antes de instalar.")
if __name__=="__main__":
    main()
