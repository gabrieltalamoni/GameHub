"""Token opcional nas rotas que comandam dispositivos.

Desligado por padrão para não travar placa/app/site atuais. Ativação:
defina GAMEHUB_COMMAND_TOKEN no ambiente do serviço e configure o mesmo
token nos clientes (site: localStorage 'gamehub_token'; placa/app: etapa
futura com OTA/aplicativo). Leituras nunca pedem token.
"""
import os, secrets
from flask import jsonify, request

COMMAND_PREFIXES = ("/api/lights", "/api/tv", "/api/pc", "/api/consoles",
                    "/api/shutdown", "/api/display", "/api/system/reboot",
                    "/api/camera/config", "/api/network/config", "/api/config")
EXEMPT = ("/api/pc/hello",)  # app do Windows; autenticar exige atualizar o app antes

def enabled():
    return bool(os.environ.get("GAMEHUB_COMMAND_TOKEN"))

def check():
    if not enabled() or request.method != "POST": return None
    if request.path in EXEMPT or not request.path.startswith(COMMAND_PREFIXES): return None
    given = request.headers.get("X-GameHub-Token", "")
    if secrets.compare_digest(given, os.environ["GAMEHUB_COMMAND_TOKEN"]): return None
    return jsonify(ok=False, message="Token de comando ausente ou inválido."), 401
