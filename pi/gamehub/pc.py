# GameHub (Raspberry Pi) - ligar e desligar o PC
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Ligar: "pacote mágico" de Wake-on-LAN para a placa de rede do PC.
# Desligar/suspender/reiniciar: o app GameHub do Windows pergunta ao Pi a cada
# poucos segundos se há comando para ele, e executa (o próprio Windows avisa e
# dá tempo de cancelar).

import logging
import socket
import threading
import time
import pc_metrics
import pc_displays
import json
import uuid
import math

log = logging.getLogger("gamehub")

ACTIONS = ("off", "sleep", "restart", "cancel", "test", "rgb")
state = {"seen": 0, "name": "", "ip": "", "mac": "", "pending": [], "last": "", "waking": 0,
         "rgb": {"on": True, "color": "teal", "hex": "00b4aa", "bri": 45}}
_lock = threading.Lock()
_global_shutdown = {}
_monitor_pending = {}


def online():
    return time.time() - state["seen"] < 20


def hello(info, cfg):
    """O app do Windows avisa que está vivo; leva junto o comando pendente, se houver."""
    with _lock:
        state.update(seen=time.time(), name=info.get("name", ""), ip=info.get("ip", ""), waking=0)
        state["metrics"] = pc_metrics.clean(info.get("metrics"))
        state["monitors"] = pc_displays.clean(info.get("monitors"),from_client=True)
        mac = (info.get("mac") or "").upper().replace("-", ":")
        if len(mac) == 17 and mac != cfg.get("pc_mac"):
            cfg["pc_mac"] = mac             # aprende sozinho o endereço da placa de rede
            state["mac_changed"] = True
        cmds, state["pending"] = state["pending"], []
        if _monitor_pending:
            if time.time() < _monitor_pending["expires"]:
                delivered=dict(_monitor_pending)
                client=info.get("monitors")
                stamp=client.get("at") if isinstance(client,dict) else None
                if type(stamp) in (int,float) and math.isfinite(stamp) and stamp>0:
                    delivered["expires"]=stamp+max(0,_monitor_pending["expires"]-time.time())
                cmds.append("monitor:"+json.dumps(delivered,separators=(",",":")))
            _monitor_pending.clear()
        if _global_shutdown.get("state") == "queued":
            if time.monotonic() >= _global_shutdown["expires"]:
                _global_shutdown["state"] = "expired"
            else:
                cmds += ["rgb:off", "off"]
                state["rgb"]["on"] = False
                _global_shutdown.update(state="delivered", delivered_at=time.time())
    if cmds:
        log.info("[PC] entregue ao Windows: %s", cmds)
    return cmds


def wake(mac):
    mac = (mac or "").replace(":", "").replace("-", "")
    if len(mac) != 12:
        raise ValueError("Endereço da placa de rede do PC desconhecido")
    pkt = b"\xff" * 6 + bytes.fromhex(mac) * 16
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    for _ in range(3):
        for dst in ("255.255.255.255", "192.168.3.255"):
            for port in (9, 7):
                try:
                    s.sendto(pkt, (dst, port))
                except OSError:
                    pass
        time.sleep(0.2)
    s.close()
    state["waking"] = time.time()
    log.info("[PC] Wake-on-LAN enviado para %s", mac)


def rgb_cmd(on=None, color=None, bri=None, colors=None):
    """Monta o comando de cor dos LEDs do PC (OpenRGB): 'rgb:RRGGBB' ou 'rgb:off'."""
    r = state["rgb"]
    if color is not None:
        rgb = (colors or {}).get(color) if isinstance(color, str) and not color.startswith("#") else None
        if rgb is None and isinstance(color, str) and color.startswith("#") and len(color) == 7:
            rgb = tuple(int(color[i:i + 2], 16) for i in (1, 3, 5))
        if rgb:
            r.update(color=color, hex="%02x%02x%02x" % tuple(rgb))
    if bri is not None:
        r["bri"] = max(3, min(100, int(bri)))
    if on is not None:
        r["on"] = bool(on)
    if not r["on"]:
        return "rgb:off"
    k = r["bri"] / 100
    rr, gg, bb = (int(r["hex"][i:i + 2], 16) for i in (0, 2, 4))
    return "rgb:%02x%02x%02x" % (round(rr * k), round(gg * k), round(bb * k))


def queue(cmd):
    if online():
        with _lock:
            state["pending"] = [c for c in state["pending"] if not (c.startswith("rgb:") and cmd.startswith("rgb:"))] + [cmd]


def command(action, cfg, colors=None, **kw):
    if action == "on":
        wake(cfg.get("pc_mac"))
        return "Sinal enviado. O PC deve ligar em alguns segundos."
    if action not in ACTIONS:
        raise ValueError("Comando desconhecido")
    if not online():
        raise RuntimeError("O PC está desligado ou sem o app GameHub aberto")
    if action == "rgb":
        queue(rgb_cmd(kw.get("on"), kw.get("color"), kw.get("bri"), colors))
        return "Cor enviada aos LEDs do PC"
    with _lock:
        state["pending"], state["last"] = state["pending"] + [action], action
    return {"off": "Desligando em 60 s (dá para cancelar)", "restart": "Reiniciando em 30 s (dá para cancelar)",
            "sleep": "Suspendendo", "cancel": "Desligamento cancelado", "test": "Teste enviado ao PC"}[action]


def status(cfg):
    return {"online": online(), "seen": int(state["seen"]), "name": state["name"], "ip": state["ip"],
            "mac": cfg.get("pc_mac", ""), "waking": bool(state["waking"] and time.time() - state["waking"] < 120),
            "last": state["last"], "rgb": state["rgb"],
            "metrics": pc_metrics.status(state.get("metrics"), online()),
            "monitors": pc_displays.status(state.get("monitors"),online())}


def monitor_command(data):
    if not isinstance(data,dict) or not isinstance(data.get("action"),str) or data["action"] not in {"apply","confirm","revert"}:
        raise ValueError("Comando de telas inválido")
    current=pc_displays.status(state.get("monitors"),online())
    if not current["ready"]:
        raise RuntimeError("O aplicativo Windows precisa estar conectado e atualizado.")
    action=data["action"]
    request={"action":action,"request_id":uuid.uuid4().hex,"expires":time.time()+20}
    if action=="apply":
        preset=next((p for p in current["presets"] if p["id"]==data.get("preset_id")),None)
        if not preset or not preset["can_apply"]:raise ValueError("Esta combinação de telas está indisponível.")
        request["preset_id"]=preset["id"]
    else:
        change=current["change"]
        if data.get("change_id")==change.get("id") and action=="confirm" and change.get("state") in {"confirm","saving","kept"}:
            return "Confirmação já recebida pelo Windows."
        if change.get("state")!="preview" or data.get("change_id")!=change.get("id"):
            raise ValueError("Esta troca já terminou ou foi revertida.")
        if action=="confirm" and time.time()>=change.get("expires_at",0):raise ValueError("O prazo para confirmar terminou.")
        request["change_id"]=change["id"]
    with _lock:
        if _monitor_pending and _monitor_pending["expires"]>time.time():
            if action in {"confirm","revert"} and _monitor_pending.get("action")==action and _monitor_pending.get("change_id")==request.get("change_id"):
                return "Confirmação já enviada."
            raise RuntimeError("Aguarde a entrega do comando anterior.")
        _monitor_pending.clear();_monitor_pending.update(request)
    return "Pedido enviado ao Windows."


def queue_global_shutdown(job_id):
    """Só entrega ao app vivo nos próximos 20 s; nunca desliga ao reconectar depois."""
    with _lock:
        if not online():
            raise RuntimeError("O app do PC está desconectado.")
        _global_shutdown.update(id=job_id, state="queued", expires=time.monotonic() + 20, delivered_at=0)


def global_shutdown_status(job_id):
    with _lock:
        if _global_shutdown.get("id") != job_id:
            return {"state": "missing"}
        if _global_shutdown.get("state") == "queued" and time.monotonic() >= _global_shutdown["expires"]:
            _global_shutdown["state"] = "expired"
        return dict(_global_shutdown)


def cancel_global_shutdown(job_id, cfg):
    with _lock:
        if _global_shutdown.get("id") != job_id:
            raise RuntimeError("Não há desligamento deste botão para cancelar.")
        phase = _global_shutdown.get("state")
        if phase == "queued":
            _global_shutdown["state"] = "canceled"
            return "Pedido de desligamento do PC cancelado antes da entrega."
        if phase in ("expired", "canceled"):
            return "Não há pedido pendente para o PC."
    command("cancel", cfg)
    with _lock:
        _global_shutdown["state"] = "cancel_requested"
    return "Pedido de cancelamento enviado ao Windows."
