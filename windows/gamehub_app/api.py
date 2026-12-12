# GameHub para Windows - conversa com o servidor do Raspberry Pi
# SPDX-License-Identifier: GPL-3.0-or-later
#
# O Pi continua sendo o "cérebro" (Bluetooth, Tuya, plataformas). Este app só
# lê o estado e manda comandos pela mesma API que o site do celular usa.

import os
import socket

import requests

CANDIDATES = ["gamehub.local", "192.168.3.33"]

# Token de comando: quando o Pi passar a exigir (GAMEHUB_COMMAND_TOKEN lá),
# os POST de comando levam X-GameHub-Token. Fonte, nesta ordem: variável de
# ambiente GAMEHUB_COMMAND_TOKEN deste PC; senão o valor salvo nos Ajustes
# (QSettings 'command_token', passado pelo main.py — este módulo não depende
# de Qt). Sem token, comportamento atual idêntico. /api/pc/hello é isento no
# servidor e nem recebe o cabeçalho; leituras também não.
TOKEN_HEADER = "X-GameHub-Token"
TOKEN_EXEMPT = ("/api/pc/hello",)


def command_token(environ=None, saved=""):
    """Token vigente: ambiente vence o salvo; espaços nas pontas são aparados."""
    env = (os.environ if environ is None else environ).get("GAMEHUB_COMMAND_TOKEN", "")
    return (env or saved or "").strip()


def post_headers(path, token):
    return {TOKEN_HEADER: token} if token and path not in TOKEN_EXEMPT else None


class Api:
    def __init__(self, host="", token=""):
        self.host = host
        self.token = command_token(saved=token)
        self.http = requests.Session()

    @property
    def base(self):
        return f"http://{self.host}:8080"

    def find(self, preferred=""):
        """Acha o Pi: tenta o endereço salvo e depois os conhecidos."""
        for h in [preferred] + CANDIDATES:
            if not h:
                continue
            try:
                # Pelo nome, o Windows tenta IPv6 antes e cada pedido leva ~2 s: usa o IPv4 direto.
                h = socket.getaddrinfo(h, 8080, socket.AF_INET)[0][4][0]
            except OSError:
                pass
            try:
                if self.http.get(f"http://{h}:8080/api/display", timeout=3).ok:
                    self.host = h
                    return h
            except requests.RequestException:
                pass
        return ""

    def get(self, path, timeout=10):
        r = self.http.get(self.base + path, timeout=timeout)
        r.raise_for_status()
        return r.json()

    def post(self, path, data, timeout=60):
        r = self.http.post(self.base + path, json=data, timeout=timeout,
                           headers=post_headers(path, self.token))
        r.raise_for_status()
        return r.json()

    def img_url(self, url, w=160):
        from urllib.parse import quote
        return f"{self.base}/img?w={w}&u={quote(url, safe='')}" if url else ""

    # Atalhos para os comandos
    def scene(self, name):
        return self.post("/api/lights", {"scene": name})

    def lights(self, **kw):
        return self.post("/api/lights", kw)

    def preset(self, name):
        return self.post("/api/display", {"preset": name})
