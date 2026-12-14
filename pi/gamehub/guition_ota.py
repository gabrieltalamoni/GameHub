# GameHub (Raspberry Pi) - OTA da Guition pelo navegador, só com token
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Fluxo (decisão do dono, 13/12/2026): na aba Servidor do site, escolhe-se o
# .bin e envia-se ao Pi. O Pi valida o token de comando — SEMPRE neste
# caminho, mesmo com a exigência global de token desligada —, valida o
# arquivo (tamanho, imagem ESP, MD5) e repassa à Guition. Nenhuma
# confirmação na tela da placa é pedida neste caminho; a janela com código
# temporário continua existindo como alternativa.
#
# Segredo: nunca no Git, nunca em log, nunca devolvido pela API. Fontes, em
# ordem: ambiente GAMEHUB_GUITION_OTA_TOKEN; ambiente GAMEHUB_COMMAND_TOKEN
# (o mesmo da exigência global — usar o mesmo token provisionado em
# site/app/firmware); arquivo restrito DATA_DIR/guition-ota-token ou
# DATA_DIR/command-token (permissões 0600; arquivo aberto demais é recusado).
# Sem segredo configurado, o recurso fica indisponível e diz isso.
#
# Endereço da Guition: ambiente GAMEHUB_GUITION_HOST, ou "guition_host" no
# config.json privado, ou o IP aprendido quando a placa consulta /api/panel
# com o cabeçalho X-GameHub-Panel: guition (firmware novo deve enviá-lo).
#
# CONTRATO PARA O FIRMWARE (próxima etapa, ainda não implementado na placa):
#   POST http://<guition>/ota/token
#   Cabeçalhos: X-GameHub-Token: <token de comando provisionado>
#               X-Firmware-MD5: <md5 hex do .bin>
#               X-Firmware-Size: <bytes>
#               Content-Type: application/octet-stream
#   Corpo: o .bin cru (sem multipart).
#   A placa deve: recusar sem token ou token errado (401) sem abrir janela;
#   conferir tamanho/MD5 antes de gravar (Update.setMD5); gravar na partição
#   OTA inativa; responder JSON {"ok": true, "message": "..."} ao concluir a
#   gravação (antes de reiniciar) ou {"ok": false, "message": "..."} com
#   status 4xx/5xx em erro; nunca ecoar o token. Progresso na tela como hoje.
# Enquanto o firmware não tiver esse endpoint, o envio termina em erro
# honesto ("Guition recusou/não respondeu"), sem fingir sucesso.
#
# O transporte é injetável para testes com Guition simulada; nenhum teste
# contata a placa real.

import hashlib
import http.client
import ipaddress
import json
import logging
import os
import re
import secrets
import threading
import time
import uuid

import store

log = logging.getLogger("gamehub")

DEFAULT_MAX_BYTES = 8 * 1024 * 1024
HARD_MAX_BYTES = 16 * 1024 * 1024
MIN_BYTES = 1024
ESP_IMAGE_MAGIC = 0xE9
GUITION_PATH = "/ota/token"
_HOST_RE = re.compile(r"^[A-Za-z0-9._-]+(:\d{1,5})?$")


class OtaError(Exception):
    def __init__(self, status, message):
        super().__init__(message)
        self.status = status
        self.message = message


def _secret_from_env_or_file():
    for name in ("GAMEHUB_GUITION_OTA_TOKEN", "GAMEHUB_COMMAND_TOKEN"):
        value = os.environ.get(name, "").strip()
        if value:
            return value, "ambiente"
    for name in ("guition-ota-token", "command-token"):
        path = os.path.join(store.DATA_DIR, name)
        try:
            mode = os.stat(path).st_mode
        except OSError:
            continue
        if mode & 0o077:
            return "", "arquivo com permissões abertas demais (use 0600)"
        try:
            with open(path, encoding="utf-8") as f:
                value = f.read().strip()
        except OSError:
            continue
        if value:
            return value, "arquivo restrito"
    return "", ""


def valid_host(host):
    """IP privado ou nome local, com porta opcional. Nada de URL completa."""
    host = str(host or "").strip()
    if not host or not _HOST_RE.match(host):
        return ""
    name, _, port = host.partition(":")
    if port and not 1 <= int(port) <= 65535:
        return ""
    try:
        address = ipaddress.ip_address(name)
        return host if address.is_private or address.is_loopback else ""
    except ValueError:
        return host if name.endswith(".local") or "." not in name else ""


def _default_transport(host, token, data, meta, progress):
    """Envia o .bin cru à Guition em blocos, reportando progresso."""
    name, _, port = host.partition(":")
    conn = http.client.HTTPConnection(name, int(port) if port else 80, timeout=120)
    try:
        conn.putrequest("POST", GUITION_PATH)
        conn.putheader("X-GameHub-Token", token)
        conn.putheader("X-Firmware-MD5", meta["md5"])
        conn.putheader("X-Firmware-Size", str(len(data)))
        conn.putheader("Content-Type", "application/octet-stream")
        conn.putheader("Content-Length", str(len(data)))
        conn.endheaders()
        sent = 0
        for start in range(0, len(data), 65536):
            chunk = data[start:start + 65536]
            conn.send(chunk)
            sent += len(chunk)
            progress(sent)
        response = conn.getresponse()
        body = response.read(65536).decode("utf-8", "replace")
        message = ""
        try:
            parsed = json.loads(body)
            if isinstance(parsed, dict):
                message = str(parsed.get("message") or "")[:300]
                if parsed.get("ok") is False:
                    raise OtaError(502, message or "A Guition recusou a atualização.")
        except json.JSONDecodeError:
            message = body.strip()[:300]
        if response.status >= 400:
            raise OtaError(502, message or
                           f"A Guition respondeu {response.status} à atualização.")
        return {"ok": True, "message": message or "Firmware enviado à Guition."}
    except OtaError:
        raise
    except OSError as e:
        raise OtaError(502, "A Guition não respondeu ao envio OTA "
                            "(firmware ainda sem o endpoint protegido?).") from e
    finally:
        conn.close()


class GuitionOta:
    def __init__(self, transport=None, secret_provider=None, max_bytes=None):
        self._transport = transport or _default_transport
        self._secret_provider = secret_provider or _secret_from_env_or_file
        if max_bytes is None:
            try:
                max_bytes = int(os.environ.get("GAMEHUB_GUITION_OTA_MAX_BYTES", ""))
            except ValueError:
                max_bytes = DEFAULT_MAX_BYTES
        self.max_bytes = max(MIN_BYTES, min(int(max_bytes), HARD_MAX_BYTES))
        self._lock = threading.Lock()
        self._job = None
        self._learned_host = ""

    # -- configuração ---------------------------------------------------------
    def set_learned_host(self, host):
        host = valid_host(host)
        if host:
            with self._lock:
                self._learned_host = host
        return bool(host)

    def host(self, cfg=None):
        for candidate in (os.environ.get("GAMEHUB_GUITION_HOST", ""),
                          (cfg or {}).get("guition_host", "")):
            host = valid_host(candidate)
            if host:
                return host, "configurado"
        with self._lock:
            learned = self._learned_host
        return (learned, "aprendido da placa") if learned else ("", "")

    def status(self, cfg=None):
        secret, secret_source = self._secret_provider()
        host, host_source = self.host(cfg)
        reasons = []
        if not secret:
            reasons.append("Segredo OTA não configurado no Pi "
                           "(ambiente ou arquivo restrito fora do Git).")
        if not host:
            reasons.append("Endereço da Guition não configurado "
                           "(guition_host no config privado).")
        with self._lock:
            job = dict(self._job) if self._job else None
        return {"available": bool(secret and host),
                "secret_configured": bool(secret),
                "secret_source": secret_source if secret else "",
                "host_configured": bool(host), "host_source": host_source,
                "max_bytes": self.max_bytes, "reasons": reasons,
                "job": job,
                "contract": {"guition_endpoint": f"POST {GUITION_PATH}",
                             "auth": "X-GameHub-Token (sempre exigido)",
                             "md5_header": "X-Firmware-MD5",
                             "body": ".bin cru (application/octet-stream)"}}

    # -- envio ------------------------------------------------------------------
    def start(self, data, filename, token_given, cfg=None,
              md5_expected="", wait=False):
        secret, _ = self._secret_provider()
        if not secret:
            raise OtaError(503, "OTA pelo navegador indisponível: segredo não "
                                "configurado no Pi.")
        if not token_given or not secrets.compare_digest(str(token_given), secret):
            raise OtaError(401, "Token ausente ou inválido para OTA.")
        host, _ = self.host(cfg)
        if not host:
            raise OtaError(503, "OTA pelo navegador indisponível: endereço da "
                                "Guition não configurado.")
        data = bytes(data or b"")
        name = os.path.basename(str(filename or "firmware.bin"))[:120]
        if not name.lower().endswith(".bin"):
            raise OtaError(400, "Envie o arquivo .bin do firmware.")
        if len(data) > self.max_bytes:
            raise OtaError(413, f"Firmware maior que o limite de "
                                f"{self.max_bytes // (1024 * 1024)} MiB.")
        if len(data) < MIN_BYTES or data[0] != ESP_IMAGE_MAGIC:
            raise OtaError(400, "Arquivo não parece imagem de firmware ESP (.bin).")
        md5 = hashlib.md5(data).hexdigest()
        if md5_expected and str(md5_expected).strip().lower() != md5:
            raise OtaError(400, "MD5 informado não confere com o arquivo.")
        with self._lock:
            if self._job and self._job["phase"] in ("enviando", "aguardando"):
                raise OtaError(409, "Já há um envio OTA em andamento.")
            job = {"id": uuid.uuid4().hex[:8], "phase": "enviando",
                   "progress": 0, "sent": 0, "size": len(data), "md5": md5,
                   "sha256": hashlib.sha256(data).hexdigest(),
                   "filename": name, "started_at": int(time.time()),
                   "finished_at": None, "message": "Enviando à Guition…",
                   "error": ""}
            self._job = job
        log.info("OTA Guition %s: %s, %d bytes, md5 %s",
                 job["id"], name, len(data), md5)
        if wait:
            self._run(job, host, secret, data)
        else:
            threading.Thread(target=self._run, args=(job, host, secret, data),
                             daemon=True).start()
        with self._lock:
            return dict(self._job)

    def _run(self, job, host, secret, data):
        def progress(sent):
            with self._lock:
                job["sent"] = sent
                job["progress"] = int(sent * 100 / len(data)) if data else 100
                if sent >= len(data):
                    job["phase"] = "aguardando"
                    job["message"] = "Aguardando a Guition gravar…"
        try:
            result = self._transport(host, secret, data,
                                     {"md5": job["md5"], "filename": job["filename"]},
                                     progress)
            with self._lock:
                job.update(phase="concluido", progress=100, sent=len(data),
                           finished_at=int(time.time()),
                           message=(result or {}).get("message")
                           or "Firmware enviado à Guition.", error="")
            log.info("OTA Guition %s: concluído", job["id"])
        except OtaError as e:
            with self._lock:
                job.update(phase="erro", finished_at=int(time.time()),
                           message="", error=e.message)
            log.warning("OTA Guition %s: %s", job["id"], e.message)
        except Exception:
            with self._lock:
                job.update(phase="erro", finished_at=int(time.time()), message="",
                           error="Falha inesperada no envio OTA.")
            log.exception("OTA Guition %s", job["id"])


service = GuitionOta()
