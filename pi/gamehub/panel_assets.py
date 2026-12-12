# GameHub (Raspberry Pi) - pacote de arte 2.6 da Guition, somente leitura.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A Guition baixa daqui a arte nova do microSD quando o dono pede no painel
# (Configurações). O cartão só é escrito no boot seguinte, antes do Wi-Fi,
# porque o rádio ESP-Hosted usa o mesmo controlador SDMMC.
#
# O pacote vive numa pasta conhecida dos dados do Pi:
#   $GAMEHUB_DATA/panel-assets/2.6/manifest.json
#   $GAMEHUB_DATA/panel-assets/2.6/room/room_base.rgb565  (+ 5 máscaras .a8)
# É o mesmo pacote gerado por firmware/tools/preparar_assets.py. Estas rotas
# nunca escrevem, nunca aceitam caminho do cliente e só servem a lista
# fechada de 6 arquivos, depois de conferir manifesto, tamanhos e SHA-256
# contra os arquivos em disco. Pacote ausente ou incoerente: 404/409, sem
# servir byte nenhum.

import hashlib
import json
import os

from flask import Blueprint, abort, jsonify, send_file

import store

# Lista fechada, na mesma ordem do firmware (PanelAssetUpdate.h).
EXPECTED = [
    ("room/room_base.rgb565", "RGB565_LE", 777, 452),
    ("room/room_pc_light.a8", "A8", 777, 452),
    ("room/room_console_light.a8", "A8", 777, 452),
    ("room/room_ceiling_light.a8", "A8", 777, 452),
    ("room/room_tv_glow.a8", "A8", 777, 452),
    ("room/room_monitor_glow.a8", "A8", 777, 452),
]
MANIFEST_MAX = 32768

bp = Blueprint("panel_assets", __name__)


def package_dir():
    return os.path.join(store.DATA_DIR, "panel-assets", "2.6")


def _expected_size(fmt, width, height):
    return width * height * (1 if fmt == "A8" else 2)


def _sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_package(root=None):
    """Valida o pacote em disco. Devolve (manifesto_dict, erro, http_status).

    Em sucesso, erro é None e o manifesto ganha "package_id" (SHA-256 do
    manifesto canônico) para a placa registrar o que baixou. Qualquer
    incoerência recusa o pacote inteiro: a placa nunca recebe arte parcial.
    """
    root = root or package_dir()
    manifest_path = os.path.join(root, "manifest.json")
    if not os.path.isfile(manifest_path):
        return None, "pacote de arte não encontrado no Pi", 404
    if os.path.getsize(manifest_path) > MANIFEST_MAX:
        return None, "manifesto grande demais", 409
    try:
        with open(manifest_path, encoding="utf-8") as f:
            manifest = json.load(f)
    except (OSError, ValueError):
        return None, "manifesto ilegível", 409
    if not isinstance(manifest, dict) or manifest.get("schema_version") != 1 \
            or manifest.get("firmware_target") != "2.6" \
            or not isinstance(manifest.get("assets"), list):
        return None, "manifesto incompatível", 409

    entries = {}
    for entry in manifest["assets"]:
        if not isinstance(entry, dict):
            return None, "manifesto incompatível", 409
        path = entry.get("path")
        if path in entries:
            return None, "recurso duplicado no manifesto", 409
        entries[path] = entry
    if set(entries) != {path for path, _, _, _ in EXPECTED}:
        return None, "pacote incompleto ou com arquivo fora da lista", 409

    for path, fmt, width, height in EXPECTED:
        entry = entries[path]
        size = _expected_size(fmt, width, height)
        if entry.get("format") != fmt or entry.get("width") != width \
                or entry.get("height") != height or entry.get("size_bytes") != size:
            return None, f"formato ou tamanho diferente do esperado: {path}", 409
        full = os.path.join(root, *path.split("/"))
        if not os.path.isfile(full) or os.path.getsize(full) != size:
            return None, f"arquivo ausente ou truncado no Pi: {path}", 409
        if entry.get("sha256") != _sha256_file(full):
            return None, f"SHA-256 diferente no Pi: {path}", 409

    canonical = json.dumps(manifest, sort_keys=True, separators=(",", ":")).encode()
    manifest = dict(manifest)
    manifest["package_id"] = hashlib.sha256(canonical).hexdigest()
    return manifest, None, 200


@bp.get("/api/panel-assets/2.6/manifest.json")
def panel_assets_manifest():
    manifest, error, status = load_package()
    if error:
        return jsonify({"ok": False, "message": error}), status
    response = jsonify(manifest)
    response.headers["Cache-Control"] = "no-store"
    return response


@bp.get("/api/panel-assets/2.6/files/<int:index>")
def panel_assets_file(index):
    # Só índice da lista fechada: nenhum caminho vem do cliente.
    if index < 0 or index >= len(EXPECTED):
        abort(404)
    manifest, error, status = load_package()
    if error:
        return jsonify({"ok": False, "message": error}), status
    path = EXPECTED[index][0]
    full = os.path.join(package_dir(), *path.split("/"))
    response = send_file(full, mimetype="application/octet-stream", max_age=0)
    response.headers["Cache-Control"] = "no-store"
    response.headers["X-GameHub-Sha256"] = next(
        e["sha256"] for e in manifest["assets"] if e["path"] == path)
    return response
