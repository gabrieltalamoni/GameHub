"""Reinício manual do Pi: confirmação de uso único e comando fixo."""
import os
import secrets
import subprocess
import sys
import threading
import time

HELPER = "/usr/local/sbin/gamehub-reboot"
_lock = threading.Lock()
_token = secrets.token_urlsafe(24)
_pending = False
_error = ""

def status():
    with _lock:
        return {"can_reboot": sys.platform=="linux" and os.access(HELPER,os.X_OK) and not _pending,
                "token": _token, "pending": _pending, "error": _error}

def _execute():
    global _pending,_error
    try:
        subprocess.run(["/usr/bin/sudo","-n",HELPER],check=True,timeout=15,capture_output=True)
    except Exception:
        with _lock:
            _pending=False
            _error="Não foi possível reiniciar o Pi. Confira a permissão de manutenção."

def request_reboot(data, busy=False):
    global _pending,_token,_error
    if not isinstance(data,dict) or data.get("confirmed") is not True:
        raise ValueError("Confirme o reinício no painel.")
    token=data.get("token")
    with _lock:
        if not isinstance(token,str) or not secrets.compare_digest(token,_token):
            raise ValueError("Confirmação expirada. Atualize o painel e tente de novo.")
        if _pending or busy:
            raise RuntimeError("Aguarde a operação em andamento antes de reiniciar o Pi.")
        if sys.platform!="linux" or not os.access(HELPER,os.X_OK):
            raise RuntimeError("O reinício do Pi ainda não está configurado.")
        _pending=True;_token=secrets.token_urlsafe(24);_error=""
        timer=threading.Timer(2,_execute);timer.daemon=True;timer.start()
    return "Reinício solicitado. Aguarde o painel reconectar ao Pi."
