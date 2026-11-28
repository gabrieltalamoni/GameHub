"""Leitura local do AX53 e seus clientes EasyMesh; nenhuma alteração no roteador."""
import copy
import ipaddress
import logging
import math
import re
import threading
import time

import store

INTERVAL = 60
_lock = threading.RLock()
_poll_lock = threading.Lock()
_wake = threading.Event()
_state = {"at": 0, "ok": False, "busy": False, "error": "", "devices": [], "nodes": []}
_generation = 0


def host(value):
    try:
        address = ipaddress.IPv4Address(str(value).strip())
        if not any(address in ipaddress.ip_network(n) for n in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")):
            raise ValueError()
        return str(address)
    except (ValueError, TypeError):
        raise ValueError("Informe o IP local do roteador, por exemplo 192.168.3.1.") from None


def _text(value, limit=100):
    return ''.join(c for c in str(value or '') if c.isprintable())[:limit]


def _number(value):
    if isinstance(value, bool):
        return None
    try:
        result = float(value)
        return result if math.isfinite(result) and result >= 0 else None
    except (TypeError, ValueError):
        return None


def _mac(value):
    value = str(value or '').upper().replace('-', ':')
    return value if re.fullmatch(r'(?:[0-9A-F]{2}:){5}[0-9A-F]{2}', value) else ''


def settings(cfg):
    return {"host": cfg.get("network_host", "192.168.3.1"),
            "configured": bool(cfg.get("network_password")),
            "paused": cfg.get("network_paused") is True, "interval": INTERVAL}


def configure(cfg, data):
    global _generation
    if not isinstance(data, dict):
        raise ValueError("Configuração de rede inválida.")
    address = host(data.get("host", cfg.get("network_host", "192.168.3.1")))
    password = data.get("password", "")
    if not isinstance(password, str) or len(password) > 256:
        raise ValueError("Senha inválida.")
    with store.lock:
        cfg["network_host"] = address
        if password:
            cfg["network_password"] = password
        if data.get("disconnect") is True:
            cfg["network_password"] = ""
        cfg["network_paused"] = False
        store.save_config(cfg)
        with _lock:
            _generation += 1
            _state.update(at=0, ok=False, busy=False, error="", devices=[], nodes=[], firmware={})
    _wake.set()
    return settings(cfg)


def status(cfg):
    with _lock:
        result = copy.deepcopy(_state)
    result.update(settings(cfg))
    result["stale"] = not result["ok"] or time.time()-result["at"] > INTERVAL*3
    return result


def clean(snapshot, nodes, firmware):
    devices = {}
    for device in getattr(snapshot, 'devices', []) or []:
        mac = _mac(getattr(device, 'macaddr', ''))
        if not mac or getattr(device, 'active', True) is not True:
            continue
        kind = getattr(getattr(device, 'type', None), 'name', '')
        connection = 'Cabo' if kind == 'WIRED' else '2,4 GHz' if '2G' in kind else '5 GHz' if '5G' in kind else '6 GHz' if '6G' in kind else 'Wi-Fi'
        devices[mac] = {"mac": mac, "ip": _text(getattr(device, 'ipaddr', '')),
                        "name": _text(getattr(device, 'hostname', '')) or 'Aparelho sem nome',
                        "connection": connection, "ap": _text(getattr(device, 'ap_name', '')).lstrip('*'),
                        "traffic_bytes": _number(getattr(device, 'traffic_usage', None)),
                        "download_bytes_per_second": _number(getattr(device, 'down_speed', None)),
                        "upload_bytes_per_second": _number(getattr(device, 'up_speed', None)),
                        "online_seconds": _number(getattr(device, 'online_time', None))}
    mesh = []
    for node in nodes:
        mesh.append({"name": _text(getattr(node, 'name', '')), "model": _text(getattr(node, 'model', '')),
                     "ip": _text(getattr(node, 'ipaddr', '')), "mac": _mac(getattr(node, 'macaddr', '')),
                     "role": _text(getattr(node, 'role', '')), "status": _text(getattr(node, 'status', '')),
                     "clients": _number(getattr(node, 'client_num', None))})
    def percent(field):
        value = _number(getattr(snapshot, field, None))
        return round(value*100, 1) if value is not None and value <= 1 else None
    return {"devices": sorted(devices.values(), key=lambda d: d['name'].casefold()), "nodes": mesh,
            "cpu_percent": percent('cpu_usage'), "memory_percent": percent('mem_usage'),
            "wan_uptime": _number(getattr(snapshot, 'wan_ipv4_uptime', None)),
            "internet": getattr(snapshot, 'ewan_connected', None),
            "firmware": {key: _text(getattr(firmware, field, '')) for key, field in
                         [('model', 'model'), ('hardware', 'hardware_version'), ('version', 'firmware_version')]}}


def _connect(address, password):
    from tplinkrouterc6u import TplinkRouterProvider
    quiet = logging.Logger('gamehub.router.private')
    quiet.addHandler(logging.NullHandler())
    quiet.propagate = False
    return TplinkRouterProvider.get_client_safe('http://'+address, password, logger=quiet, timeout=8)


def poll(cfg, connect=None):
    if not _poll_lock.acquire(blocking=False):
        return
    client = None
    phase = 'connect'
    try:
        with store.lock:
            config = settings(cfg)
            password = cfg.get('network_password', '')
            with _lock:
                generation = _generation
        if not config['configured'] or config['paused']:
            return
        address = host(config['host'])
        with _lock:
            _state['busy'] = True
        client = (connect or _connect)(address, password)
        phase = 'read'
        firmware = client.get_firmware()
        snapshot = client.get_status()
        try:
            nodes = client.get_mesh_nodes()
        except (AttributeError, NotImplementedError):
            nodes = []
        result = clean(snapshot, nodes, firmware)
        with _lock:
            if generation == _generation:
                _state.update(result, at=time.time(), ok=True, error='')
    except Exception:
        # Não incluir a exceção: a biblioteca pode anexar dados da sessão.
        with store.lock:
            with _lock:
                if generation == _generation:
                    if phase == 'connect':
                        cfg['network_paused'] = True
                        store.save_config(cfg)
                    _state.update(ok=False, error=('Não foi possível autenticar no roteador. Confira a senha local e toque em Conectar novamente.'
                                                  if phase == 'connect' else 'Não foi possível atualizar a rede. A última leitura foi preservada.'))
    finally:
        if client is not None:
            try:
                client.logout()
            except Exception:
                pass
        with _lock:
            _state['busy'] = False
        _poll_lock.release()


def loop(get_config):
    while True:
        _wake.clear()
        try:
            poll(get_config())
        except Exception:
            pass
        _wake.wait(INTERVAL)
