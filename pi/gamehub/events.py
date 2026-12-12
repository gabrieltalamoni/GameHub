"""Canal de eventos: avisa quando a versão do estado muda.

Dois transportes sobre a mesma versão:
- SSE em /api/events (site/navegador, conexão longa com ping);
- long-polling em /api/events/wait?since=N&timeout=S (Guition/ESP32:
  pedido curto e limitado, sem conexão infinita para detectar meia-aberta;
  responde na hora se a versão já passou de `since`, senão espera até o
  timeout — teto de 25 s — e devolve changed=false).

Compatível: /api/panel continua igual e é a fonte dos dados; o evento só
diz "busque de novo". A versão avança na busca de perfis (fetch_all) e em
POST de comando aceito (app.py); mudanças só percebidas por ciclos de
leitura (Tuya etc.) continuam cobertas pela consulta periódica de reserva
dos clientes.
"""
import json, threading, time
from flask import Blueprint, Response, jsonify, request

bp = Blueprint("events", __name__)
_cond = threading.Condition()
_version = 0
MAX_WAIT = 25.0

def bump():
    global _version
    with _cond:
        _version += 1
        _cond.notify_all()

def version():
    with _cond:
        return _version

def wait_for_change(since, timeout):
    """Espera a versão passar de `since`; devolve (versão, mudou)."""
    deadline = time.monotonic() + max(0.0, min(float(timeout), MAX_WAIT))
    with _cond:
        while _version <= since:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
            _cond.wait(remaining)
        return _version, _version > since

@bp.get("/api/events/wait")
def wait():
    try:
        since = int(request.args.get("since", "-1"))
        timeout = float(request.args.get("timeout", "20"))
    except ValueError:
        return jsonify(ok=False, message="since/timeout inválidos."), 400
    v, changed = wait_for_change(since, timeout)
    return jsonify(version=v, changed=changed, t=int(time.time()))

@bp.get("/api/events")
def stream():
    def gen():
        seen = -1
        yield "retry: 5000\n\n"
        while True:
            v, _ = wait_for_change(seen, 25)
            if v != seen:
                seen = v
                yield f"event: state\ndata: {json.dumps({'version': v, 't': int(time.time())})}\n\n"
            else:
                yield ": ping\n\n"
    return Response(gen(), mimetype="text/event-stream",
                    headers={"Cache-Control": "no-store", "X-Accel-Buffering": "no"})
