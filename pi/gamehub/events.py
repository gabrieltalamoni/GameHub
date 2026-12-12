"""Canal de eventos SSE: avisa quando a versão do estado muda.

Compatível: /api/panel continua igual; a Guition atual não usa isto.
Clientes futuros (site/placa após validação e OTA) assinam /api/events e
buscam o estado só quando receberem um evento, em vez de consultar sempre.
"""
import json, threading, time
from flask import Blueprint, Response

bp = Blueprint("events", __name__)
_lock = threading.Lock(); _version = 0; _changed = threading.Event()

def bump():
    global _version
    with _lock: _version += 1
    _changed.set()

def version():
    with _lock: return _version

@bp.get("/api/events")
def stream():
    def gen():
        seen = -1
        yield "retry: 5000\n\n"
        while True:
            v = version()
            if v != seen:
                seen = v
                yield f"event: state\ndata: {json.dumps({'version': v, 't': int(time.time())})}\n\n"
            _changed.wait(25); _changed.clear()
            yield ": ping\n\n"
    return Response(gen(), mimetype="text/event-stream",
                    headers={"Cache-Control": "no-store", "X-Accel-Buffering": "no"})
