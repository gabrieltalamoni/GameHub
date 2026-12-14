"""Token opcional nas rotas que comandam dispositivos.

Desligado por padrão para não travar placa/app/site atuais. Os clientes já
enviam X-GameHub-Token quando provisionados (site: localStorage
'gamehub_token' pela aba Servidor; Windows: Ajustes/QSettings ou ambiente
GAMEHUB_COMMAND_TOKEN; Guition: PanelSecrets.h fora do Git, compilado no
binário). Ativação só no fim da ordem do CONTINUIDADE.md: com todos os
clientes confirmados, defina GAMEHUB_COMMAND_TOKEN no ambiente do serviço.
Leituras nunca pedem token; /api/pc/hello é isento.
"""
import os, secrets
from flask import jsonify, request

COMMAND_PREFIXES = ("/api/lights", "/api/tv", "/api/pc", "/api/consoles",
                    "/api/shutdown", "/api/display", "/api/system/reboot", "/api/system/hdmi",
                    "/api/camera/config", "/api/network/config", "/api/config",
                    "/api/football", "/api/energy",
                    "/api/system/guition-ota")
EXEMPT = ("/api/pc/hello",)  # app do Windows; autenticar exige atualizar o app antes

def enabled():
    return bool(os.environ.get("GAMEHUB_COMMAND_TOKEN"))

def check():
    if not enabled() or request.method != "POST": return None
    if request.path in EXEMPT or not request.path.startswith(COMMAND_PREFIXES): return None
    given = request.headers.get("X-GameHub-Token", "")
    if secrets.compare_digest(given, os.environ["GAMEHUB_COMMAND_TOKEN"]): return None
    return jsonify(ok=False, message="Token de comando ausente ou inválido."), 401
