# GameHub (Raspberry Pi) - aparelhos Tuya / Smart Life pela nuvem oficial
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usa um projeto gratuito em platform.tuya.com ligado à conta do app. Os aparelhos
# Zigbee do gateway aparecem aqui como qualquer outro.

import hashlib
import hmac
import json
import logging
import threading
import time
import unicodedata
import uuid
from datetime import datetime
from urllib.parse import quote, urlencode

import requests

import store
import energy_history
import temperature_history

log = logging.getLogger("gamehub")

STATUS_INTERVAL = 5 * 60
STATUS_MAX_AGE = 2 * STATUS_INTERVAL
EVENT_INTERVAL = 60 * 60
EVENT_CHANGE_INTERVAL = 15 * 60
QUOTA_BACKOFF = 6 * 60 * 60
_cloud_pause = store.load_json("tuya_cloud_pause.json", {})
if not isinstance(_cloud_pause, dict): _cloud_pause = {}
_cloud_lock = threading.RLock()
_refresh_attempt = 0.0
_refresh_config = ""


REGIONS = {
    "us":   ("Américas (Oeste)", "https://openapi.tuyaus.com"),
    "ueaz": ("Américas (Leste)", "https://openapi-ueaz.tuyaus.com"),
    "eu":   ("Europa (Central)", "https://openapi.tuyaeu.com"),
    "weaz": ("Europa (Oeste)", "https://openapi-weaz.tuyaeu.com"),
    "in":   ("Índia", "https://openapi.tuyain.com"),
    "cn":   ("China", "https://openapi.tuyacn.com"),
}
# Categorias Tuya que são luz (o resto aparece como sensor/tomada)
LIGHT_CATS = {"dj", "dd", "fwd", "xdd", "dc", "fwl", "tyndj", "gyd", "sxd", "tgq", "tgkg"}
SWITCH_CODES = ("switch_led", "switch", "switch_1", "led_switch")
# Portões, fechaduras e afins: nunca viram botão na tela (só aparecem no app oficial)
SECURITY_CATS = {"ckmkzq", "rf_garage_door", "ms", "jtmspro", "mk", "videolock", "bxx", "gyms"}
_ranges = {}      # id -> (min, max) do brilho, lido da especificação do aparelho

state = {"configured": False, "ok": False, "err": "", "devices": [], "at": 0, "home": [], "events": []}
_tok = {"value": "", "exp": 0, "key": ""}
_lock = threading.Lock()
http = requests.Session()

# Somente estes controles de iluminação podem ganhar botões no GameHub.
# Os códigos aprendidos ficam neste processo; a API só entrega nomes e IDs.
REMOTE_NAMES = {"led total", "led hexagonal"}
# Identidade conferida pela listagem real da conta: o Hexagonal usa categoria 13.
# O LED total (RF) usa somente a cena existente conferida abaixo.
REMOTE_ALLOWED = {
    ("eb96e03492f70c9369hmok", "eb08e3fee91b57cefbcgnf"): ("led hexagonal", 13),
}
RF_SCENE = {"hub_id": "eb96e03492f70c9369hmok", "device_id": "ebb86ef11fb2432395sol7",
            "home_id": "98311721", "scene_id": "mw0SLl4a8KlYTsxR", "key_id": "1742674203",
            "name": "Ligar led fundo"}
REMOTE_TTL = 6 * 60 * 60
remote_state = {"configured": False, "ok": False, "err": "", "message": "", "devices": [], "at": 0}
_remote_keys = {}
_remote_lock = threading.RLock()
_remote_io_lock = threading.Lock()
_remote_config = ""
_remote_attempt = 0


def _remote_name(name):
    return " ".join(unicodedata.normalize("NFKC", str(name)).casefold().split())


def _remote_config_id(cfg):
    return hashlib.sha256("\n".join(_creds(cfg)).encode()).hexdigest()


def _rf_device():
    return next((d for d in state["devices"] if d.get("id") == RF_SCENE["device_id"]
                 and d.get("cat") == "rf_diy" and _remote_name(d.get("name", "")) == "led total"), None)


def _checked_rf_scene(cfg):
    """Confere todas as ações e bloqueia cenas alteradas antes do envio."""
    scenes = _call(cfg, "GET", "/v1.1/homes/" + RF_SCENE["home_id"] + "/scenes")
    if not isinstance(scenes, list):
        raise RuntimeError("A Tuya retornou cenas em formato inesperado.")
    matches = [s for s in scenes if isinstance(s, dict) and s.get("scene_id") == RF_SCENE["scene_id"]]
    expected = [{"action_executor": "irIssueVii", "entity_id": RF_SCENE["device_id"],
                 "executor_property": {"keyId": RF_SCENE["key_id"]}}]
    if len(matches) != 1:
        raise RuntimeError("A cena de LED autorizada não foi encontrada.")
    scene = matches[0]
    if (scene.get("enabled") is not True or scene.get("status") != "1"
            or _remote_name(scene.get("name", "")) != _remote_name(RF_SCENE["name"])
            or scene.get("actions") != expected):
        raise RuntimeError("A cena Ligar led fundo mudou ou está desativada. O GameHub bloqueou o envio.")
    return "/v1.0/homes/" + RF_SCENE["home_id"] + "/scenes/" + RF_SCENE["scene_id"] + "/trigger"


def _remote_public(cfg):
    """Cópia pública, sem códigos, com indisponibilidade calculada sem rede."""
    cid, secret, _ = _creds(cfg)
    configured = bool(cid and secret)
    fresh = (_remote_config == _remote_config_id(cfg) and remote_state["ok"]
             and time.time() - remote_state["at"] < REMOTE_TTL)
    devices = []
    for remote in remote_state["devices"] if configured and _remote_config == _remote_config_id(cfg) else []:
        hub = next((d for d in state["devices"] if d["id"] == remote["hub_id"]), None)
        online = bool(fresh and state["ok"] and time.time() - state["at"] < STATUS_MAX_AGE
                      and hub and hub.get("cat") == "wnykq" and hub.get("online"))
        if remote["id"] == RF_SCENE["device_id"]:
            device = _rf_device()
            online = bool(online and device and device.get("online"))
        devices.append({**remote, "online": online, "keys": [dict(k) for k in remote["keys"]]})
    err = remote_state["err"] if configured else ""
    if configured and not fresh and not err:
        err = "Atualize os controles para carregar os botões de LED."
    return {**remote_state, "configured": configured, "ok": bool(configured and fresh),
            "err": err, "devices": devices}


def remotes_status(cfg):
    with _remote_lock:
        return _remote_public(cfg)


def _remote_path(hub_id, remote_id=""):
    path = "/v2.0/infrareds/" + quote(hub_id, safe="") + "/remotes"
    return path + "/" + quote(remote_id, safe="") if remote_id else path


def refresh_remotes(cfg, force=False):
    """Renova o catálogo no máximo a cada seis horas; falha bloqueia códigos antigos."""
    global _remote_config, _remote_attempt, _remote_keys
    # A rede nunca segura o bloqueio usado pelo GET /api/lights.
    with _remote_io_lock:
        with _remote_lock:
            cid, secret, _ = _creds(cfg)
            signature = _remote_config_id(cfg)
            if not force and signature == _remote_config and time.time() - _remote_attempt < REMOTE_TTL:
                return _remote_public(cfg)
            _remote_config, _remote_attempt = signature, time.time()
            _remote_keys = {}
            remote_state.update(configured=bool(cid and secret), ok=False, err="", message="", devices=[], at=0)
            if not cid or not secret:
                return _remote_public(cfg)
        try:
            if not state["ok"] or time.time() - state["at"] >= STATUS_MAX_AGE:
                raise RuntimeError("A lista de aparelhos Tuya está indisponível. Atualize os controles.")
            hubs = [d for d in state["devices"] if d.get("cat") == "wnykq"]
            devices, catalog = [], {}
            for hub in hubs:
                if not hub.get("online"):
                    continue
                remotes = _call(cfg, "GET", _remote_path(hub["id"]))
                if not isinstance(remotes, list):
                    raise RuntimeError("A Tuya retornou uma lista de controles em formato inesperado.")
                for remote in remotes:
                    name = str(remote.get("remote_name") or "").strip()
                    try:
                        category = int(remote.get("category_id"))
                    except (ValueError, TypeError):
                        continue
                    remote_id = str(remote.get("remote_id") or "")
                    allowed = REMOTE_ALLOWED.get((hub["id"], remote_id))
                    if not allowed or (_remote_name(name), category) != allowed:
                        continue
                    path = _remote_path(hub["id"], remote_id)
                    keys, private = [], {}
                    learned = _call(cfg, "GET", path + "/learning-codes")
                    if not isinstance(learned, list):
                        raise RuntimeError("A Tuya retornou botões aprendidos em formato inesperado.")
                    for key in learned:
                        if key.get("id") is None or not isinstance(key.get("code"), str) or not key["code"]:
                            continue
                        key_id = "learn:" + str(key["id"])
                        private[key_id] = (path + "/learning-codes", {"code": key["code"]})
                        keys.append({"id": key_id, "name": str(key.get("key_name") or key.get("key") or "Botão aprendido")})
                    if category == 10:
                        library = _call(cfg, "GET", path + "/keys")
                        if not isinstance(library, dict) or not isinstance(library.get("key_list"), list):
                            raise RuntimeError("A Tuya retornou botões de biblioteca em formato inesperado.")
                        for key in library["key_list"]:
                            if key.get("key_id") is None or not isinstance(key.get("key"), str) or not key["key"]:
                                continue
                            try:
                                raw_id = int(key["key_id"])
                            except (ValueError, TypeError):
                                continue
                            key_id = "key:" + str(raw_id) + ":" + key["key"]
                            private[key_id] = (path + "/raw/command", {"category_id": category, "key": key["key"], "key_id": raw_id})
                            keys.append({"id": key_id, "name": str(key.get("key_name") or key["key"])})
                    devices.append({"hub_id": hub["id"], "id": remote_id, "name": name, "online": True, "keys": keys})
                    catalog[(hub["id"], remote_id)] = private
            notes = []
            rf_hub = next((h for h in hubs if h["id"] == RF_SCENE["hub_id"] and h.get("online")), None)
            rf_device = _rf_device()
            if rf_hub and rf_device and rf_device.get("online"):
                try:
                    trigger = _checked_rf_scene(cfg)
                    key_id = "scene:" + RF_SCENE["scene_id"]
                    devices.append({"hub_id": rf_hub["id"], "id": rf_device["id"], "name": rf_device["name"],
                                    "online": True, "keys": [{"id": key_id, "name": RF_SCENE["name"]}]})
                    catalog[(rf_hub["id"], rf_device["id"])] = {key_id: (trigger, None)}
                    notes.append("Led total usa a cena existente Ligar led fundo; somente esse botão está disponível.")
                except Exception as exc:
                    notes.append("Led total: " + str(exc))
            missing = REMOTE_NAMES - {_remote_name(d["name"]) for d in devices}
            message = ""
            if not hubs or not any(h.get("online") for h in hubs):
                message = "O Controle Universal está fora do ar ou não foi encontrado."
            elif missing:
                message = "A Tuya não listou: " + ", ".join(sorted(missing)) + ". Controles RF podem não estar disponíveis nesta API."
            message = " ".join([message, *notes]).strip()
            with _remote_lock:
                _remote_keys = catalog
                remote_state.update(ok=True, devices=devices, at=int(time.time()), message=message)
        except Exception as exc:
            # Nenhum botão de um catálogo parcial pode continuar enviando comandos.
            with _remote_lock:
                _remote_keys = {}
                remote_state.update(ok=False, devices=[], err=str(exc))
            log.warning("Tuya controles: %s", exc)
        return remotes_status(cfg)


def remote_command(cfg, selection):
    """Envia somente um botão previamente catalogado dos dois LEDs permitidos."""
    with _remote_io_lock:
        with _remote_lock:
            public = _remote_public(cfg)
            if not isinstance(selection, dict):
                return {"ok": False, "message": "Controle ou botão inválido."}
            hub_id, remote_id, key_id = (selection.get(k) for k in ("hub_id", "id", "key"))
            if not all(isinstance(value, str) and value for value in (hub_id, remote_id, key_id)):
                return {"ok": False, "message": "Controle ou botão inválido."}
            remote = next((d for d in public["devices"] if d["hub_id"] == hub_id and d["id"] == remote_id), None)
            allowed = REMOTE_ALLOWED.get((hub_id, remote_id))
            rf_scene = (hub_id, remote_id) == (RF_SCENE["hub_id"], RF_SCENE["device_id"])
            if rf_scene:
                allowed = ("led total", "rf_diy")
            if not remote or not allowed or _remote_name(remote["name"]) != allowed[0]:
                return {"ok": False, "message": "Este controle não está autorizado no GameHub."}
            if not public["ok"] or not remote["online"]:
                return {"ok": False, "message": public["err"] or "Controle Universal fora do ar. Atualize os controles."}
            command = _remote_keys.get((hub_id, remote_id), {}).get(key_id)
            if not command:
                return {"ok": False, "message": "Botão não encontrado. Atualize os controles."}
        try:
            path, body = command
            if rf_scene:
                # Relê imediatamente antes do envio, mesmo com o catálogo ainda válido.
                if not _rf_device() or key_id != "scene:" + RF_SCENE["scene_id"]:
                    raise RuntimeError("Este botão de LED não está autorizado no GameHub.")
                path, body = _checked_rf_scene(cfg), None
            if _call(cfg, "POST", path, body=body) is not True:
                raise RuntimeError("A Tuya não confirmou o envio do botão.")
            message = "Comando enviado para " + remote["name"] + ". Confira o LED."
            with _remote_lock:
                remote_state.update(err="")
            return {"ok": True, "message": message}
        except Exception as exc:
            with _remote_lock:
                remote_state.update(err=str(exc))
            return {"ok": False, "message": str(exc)}


def _creds(cfg):
    return cfg.get("tuya_id", "").strip(), cfg.get("tuya_secret", "").strip(), REGIONS.get(cfg.get("tuya_region") or "us", REGIONS["us"])[1]


def _sign(cid, secret, token, method, path, body=""):
    t = str(int(time.time() * 1000))
    nonce = uuid.uuid4().hex
    content = "\n".join([method, hashlib.sha256(body.encode()).hexdigest(), "", path])
    msg = cid + token + t + nonce + content
    sig = hmac.new(secret.encode(), msg.encode(), hashlib.sha256).hexdigest().upper()
    return {"client_id": cid, "sign": sig, "t": t, "nonce": nonce, "sign_method": "HMAC-SHA256",
            **({"access_token": token} if token else {}), "Content-Type": "application/json"}


def cloud_retry_at(cfg):
    with _cloud_lock:
        if _cloud_pause.get("account") == _remote_config_id(cfg):
            return _cloud_pause.get("until", 0)
    return 0


def _save_cloud_pause():
    try:
        store.save_json("tuya_cloud_pause.json", _cloud_pause, private=True)
    except Exception:
        log.warning("Não foi possível salvar a pausa de consultas Tuya; ela continua ativa nesta sessão.")


def _pause_cloud(cfg):
    with _cloud_lock:
        _cloud_pause.update(account=_remote_config_id(cfg), until=int(time.time()+QUOTA_BACKOFF))
        _save_cloud_pause()


def _resume_cloud(cfg):
    with _cloud_lock:
        if _cloud_pause.get("account") == _remote_config_id(cfg):
            _cloud_pause.clear()
            _save_cloud_pause()


def _call(cfg, method, path, query=None, body=None, _retry=True):
    if time.time() < cloud_retry_at(cfg):
        raise RuntimeError("Cota Tuya esgotada. Consultas pausadas por até seis horas; após liberar a cota, use Atualizar.")
    cid, secret, base = _creds(cfg)
    if query:
        path = path + "?" + urlencode(sorted(query.items()))
    key = cid + secret + base
    if path.startswith("/v1.0/token"):
        token = ""
    else:
        if _tok["key"] != key or time.time() > _tok["exp"]:
            r = _call(cfg, "GET", "/v1.0/token", {"grant_type": 1})
            _tok.update(value=r["access_token"], exp=time.time() + r["expire_time"] - 120, key=key)
        token = _tok["value"]
    data = json.dumps(body, separators=(",", ":")) if body is not None else ""
    r = http.request(method, base + path, data=data or None, headers=_sign(cid, secret, token, method, path, data), timeout=15)
    j = r.json()
    if not j.get("success"):
        message = str(j.get("msg") or "").casefold()
        if str(j.get("code")) in {"28841004", "28841104"} or ("quota" in message and ("exhaust" in message or "used up" in message)):
            _pause_cloud(cfg)
        if j.get("code") in (1010, 1011) and _retry:          # token vencido
            _tok["exp"] = 0
            return _call(cfg, method, path, body=body, _retry=False)
        raise RuntimeError(_explain(j))
    return j.get("result")


def _explain(j):
    code, msg = j.get("code"), j.get("msg", "")
    return {
        1004: "Access Secret errado: copie de novo em Overview",
        1106: "Sem permissão: ligue a conta do app ao projeto e autorize as APIs",
        28841101: "Este recurso não está liberado no projeto Tuya (ou o teste grátis venceu)",
        2009: "Access ID não encontrado: confira o ID ou troque o data center",
        28841004: "Cota de teste Tuya esgotada; consultas automáticas pausadas por seis horas",
        28841104: "Cota de API Tuya esgotada; consultas automáticas pausadas por seis horas",
    }.get(code, f"Tuya: {msg or code}")


_scales = {}      # id -> {código: casas decimais}, da especificação do aparelho


def _status_scales(cfg, dev_id):
    if dev_id not in _scales:
        _scales[dev_id] = {"cur_power": 1, "cur_voltage": 1, "add_ele": 3}
        try:
            spec = _call(cfg, "GET", f"/v1.0/iot-03/devices/{dev_id}/specification")
            for f in spec.get("status", []):
                v = json.loads(f.get("values") or "{}")
                if "scale" in v:
                    _scales[dev_id][f["code"]] = v["scale"]
        except Exception as e:
            log.warning("Tuya especificação: %s", e)
    return _scales[dev_id]


def _bri_range(cfg, dev_id, code):
    if dev_id not in _ranges:
        _ranges[dev_id] = (10, 1000) if code.endswith("_v2") else (25, 255)
        try:
            spec = _call(cfg, "GET", f"/v1.0/iot-03/devices/{dev_id}/specification")
            for f in spec.get("functions", []):
                if f["code"] == code:
                    v = json.loads(f["values"])
                    _ranges[dev_id] = (v["min"], v["max"])
        except Exception as e:
            log.warning("Tuya especificação: %s", e)
    return _ranges[dev_id]


def _device(cfg, d):
    st = {s["code"]: s["value"] for s in d.get("status") or []}
    cat = d.get("category", "")
    sw = next((c for c in SWITCH_CODES if isinstance(st.get(c), bool)), None)
    bri = next((c for c in ("bright_value_v2", "bright_value", "bright_value_1") if c in st), None)
    if cat in SECURITY_CATS:
        sw = bri = None
    gangs = [c for c in ("switch_1", "switch_2", "switch_3", "switch_4", "switch_5", "switch_6")
             if isinstance(st.get(c), bool)] if cat not in SECURITY_CATS else []
    out = {"id": d["id"], "name": (d.get("name") or d.get("product_name", "?")).strip(), "online": d.get("online", False),
           "cat": cat, "light": cat in LIGHT_CATS,
           "switch": sw, "on": st.get(sw) if sw else None, "bri_code": bri, "bri": None, "sensors": {}}
    if len(gangs) > 1:          # interruptor de vários botões: cada um separado, com nome editável
        names = (cfg.get("gang_names") or {}).get(d["id"], {})
        out["gangs"] = [{"code": c, "on": st[c], "name": names.get(c) or f"Botão {i + 1}"} for i, c in enumerate(gangs)]
        out["on"] = any(g["on"] for g in out["gangs"])
    if bri:
        lo, hi = _bri_range(cfg, d["id"], bri)
        out["bri"] = max(1, min(100, round((st[bri] - lo) * 100 / (hi - lo))))
    if "va_temperature" in st or "temp_current" in st:
        out["temp_code"] = "va_temperature" if "va_temperature" in st else "temp_current"
        v = st[out["temp_code"]]
        out["temp_div"] = 10 if isinstance(v, (int, float)) and abs(v) > 60 else 1
        out["sensors"]["temp"] = v / out["temp_div"]
    if "va_humidity" in st or "humidity_value" in st:
        out["sensors"]["hum"] = st.get("va_humidity", st.get("humidity_value"))
    if "doorcontact_state" in st:
        out["sensors"]["door"] = "Aberto" if st["doorcontact_state"] else "Fechado"
    if "pir" in st:
        out["sensors"]["motion"] = st["pir"] == "pir"
    for c in ("battery_percentage", "va_battery"):
        if c in st:
            out["sensors"]["bat"] = st[c]
    if "cur_power" in st:       # tomada que mede consumo
        sc = _status_scales(cfg, d["id"])
        out["meter"] = {"w": st["cur_power"] / 10 ** sc.get("cur_power", 1),
                        "v": st.get("cur_voltage", 0) / 10 ** sc.get("cur_voltage", 1),
                        "ma": st.get("cur_current", 0)}
    if sw:
        out["kind"] = "switch"
    elif any(k in out["sensors"] for k in ("temp", "hum", "door", "motion")):
        out["kind"] = "sensor"
    else:
        out["kind"] = "hidden"     # gateways, controles IR, botões, portões...
    return out


# Consumo do dia: a Tuya grátis não entrega o relatório diário, então o GameHub
# soma sozinho (potência lida a cada cinco minutos x tempo). Zera à meia-noite.
_energy = store.load_json("energy.json", {"day": "", "kwh": {}, "last": {}})


def _energy_step(devices):
    now, day = time.time(), energy_history.day_at(time.time())
    if _energy["day"] != day:
        if _energy["day"]:      # fecha o dia que passou antes de zerar o acumulado
            energy_history.record_totals(_energy["day"], _energy["kwh"], devices, now, force=True)
        _energy.update(day=day, kwh={}, last={})
    for d in devices:
        m = d.get("meter")
        if not m:
            continue
        last = _energy["last"].get(d["id"])
        if d["online"] and d["on"] is not False:
            if last:
                _energy["kwh"][d["id"]] = _energy["kwh"].get(d["id"], 0) + m["w"] * min(max(now - last, 0), STATUS_INTERVAL + 60) / 3600000
            _energy["last"][d["id"]] = now
        else:
            _energy["last"].pop(d["id"], None)
            m["w"] = 0
        m["kwh"] = round(_energy["kwh"].get(d["id"], 0), 3)
    energy_history.record_totals(day, _energy["kwh"], devices, now)
    try:
        store.save_json("energy.json", _energy)
    except Exception as e:
        log.warning("energia: %s", e)


def _apply_links(cfg, devices):
    """Junta interruptores vinculados: o primeiro online vira o grupo, os outros ficam escondidos."""
    by_id = {d["id"]: d for d in devices}
    for link in cfg.get("switch_links") or []:
        members = [by_id[i] for i in link.get("ids", []) if i in by_id]
        if len(members) < 2:
            continue
        main = next((m for m in members if m["online"]), members[0])
        main["group"] = link.get("name") or main["name"]
        main["name"] = main["group"]
        main["linked"] = [m["id"] for m in members if m is not main]
        if not main["online"]:
            main["online"] = any(m["online"] for m in members)
        for m in members:
            if m is not main:
                m.update(kind="hidden", linked_to=main["id"])


def rename_gangs(cfg, dev_id, names):
    d = next((x for x in state["devices"] if x["id"] == dev_id), None)
    if not d or not d.get("gangs"):
        raise ValueError("Interruptor desconhecido")
    valid = {g["code"] for g in d["gangs"]}
    clean = {c: str(n).strip()[:24] for c, n in (names or {}).items() if c in valid and str(n).strip()}
    gn = dict(cfg.get("gang_names") or {})
    for i in [dev_id] + d.get("linked", []):     # vale para o grupo inteiro
        gn[i] = clean
    with store.lock:
        cfg["gang_names"] = gn
        store.save_config(cfg)
    for i, g in enumerate(d["gangs"]):
        g["name"] = clean.get(g["code"]) or f"Botão {i + 1}"
    return "Nomes dos botões salvos"


def refresh(cfg, force=False):
    global _refresh_attempt, _refresh_config
    cid, secret, _ = _creds(cfg)
    state["configured"] = bool(cid and secret)
    if not state["configured"]:
        state.update(ok=False, err="", devices=[])
        return state
    with _lock:
        signature = _remote_config_id(cfg)
        if not force and signature == _refresh_config and time.time()-_refresh_attempt < STATUS_INTERVAL:
            return state
        _refresh_config, _refresh_attempt = signature, time.time()
        if force:
            _resume_cloud(cfg)
        try:
            devs, last = [], ""
            while True:
                r = _call(cfg, "GET", "/v1.0/iot-01/associated-users/devices",
                          {"size": 50, **({"last_row_key": last} if last else {})})
                devs += r.get("devices", [])
                last = r.get("last_row_key", "")
                if not r.get("has_more") or not last:
                    break
            devices = sorted((_device(cfg, d) for d in devs), key=lambda d: (not d["online"], not d["light"], d["name"].lower()))
            _apply_links(cfg, devices)
            _energy_step(devices)
            state.update(ok=True, err="", devices=devices, at=int(time.time()))
        except Exception as e:
            state.update(ok=False, err=str(e))
            log.warning("Tuya: %s", e)
    return state


# ---------------------------------------------------------------------------
#  Tela "Casa" da TV: sensores escolhidos no celular, com máxima/mínima do dia,
#  aberturas, movimento e uma linha do tempo, tudo do histórico da própria Tuya.
#  Temperaturas usam o SQLite local. Eventos usam cache de uma hora, ou
#  15 minutos quando o estado muda, com no máximo duas páginas por consulta.
# ---------------------------------------------------------------------------

_hist = {}     # id -> cache do histórico


def _logs(cfg, dev_id, code, start_ms, size=100, pages=2):
    """Registros do aparelho, do mais novo para o mais antigo."""
    out, last = [], ""
    for _ in range(pages):
        q = {"codes": code, "start_time": start_ms, "end_time": int(time.time() * 1000), "size": size}
        if last:
            q["last_row_key"] = last
        r = _call(cfg, "GET", f"/v2.0/cloud/thing/{dev_id}/report-logs", q)
        out += r.get("logs") or []
        last = r.get("last_row_key", "")
        if not r.get("has_more") or not last or size == 1:
            break
    return sorted(out, key=lambda l: -int(l["event_time"]))


def _changes(ev, settle=30):
    """Só as mudanças de estado de verdade: sensores repetem o mesmo valor e alguns
    oscilam (ímã desalinhado, portão balançando). Um estado que durou menos de
    `settle` segundos é ignorado."""
    def collapse(seq):
        out = []
        for t, v in seq:
            if not out or out[-1][1] != v:
                out.append((t, v))
        return out
    asc = collapse(reversed(ev))
    kept = [(t, v) for i, (t, v) in enumerate(asc) if i == len(asc) - 1 or asc[i + 1][0] - t >= settle]
    return collapse(kept)[::-1]


def _role(d):
    n = d["name"].lower()
    return "gate" if d["cat"] in SECURITY_CATS or n.startswith(("portão", "portao", "porta", "garagem")) else "window"


def _fem(name):
    return name.lower().split()[0] in ("janela", "porta", "garagem", "escada", "sala", "cozinha")


def home(cfg, ids):
    now = time.time()
    day = datetime.fromtimestamp(now, temperature_history.TZ).strftime("%Y-%m-%d")
    midnight = int(datetime.strptime(day, "%Y-%m-%d").replace(tzinfo=temperature_history.TZ).timestamp())
    since24 = int((now - 86400) * 1000)
    out, events = [], []
    for dev_id in ids:
        d = next((x for x in state["devices"] if x["id"] == dev_id), None)
        if not d:
            continue
        sn, h = d["sensors"], _hist.setdefault(dev_id, {})
        sig = (sn.get("door"), sn.get("motion"))
        if "temp" in sn:
            fresh = h.get("day") == day and now - h.get("at", 0) < 600
        else:
            # Histórico de eventos: uma hora; em mudanças, no máximo a cada 15 min.
            fresh = now - h.get("at", 0) < (EVENT_INTERVAL if h.get("sig") == sig else EVENT_CHANGE_INTERVAL)
        try:
            if "temp" in sn:
                if d["online"]:
                    temperature_history.record_samples(dev_id, d["name"], [(sn["temp"], now)], "observed", now)
                rows = temperature_history.history([dev_id], [d], now=now)["sensors"]
                today = rows[0]["days"][-1] if rows else {}
                def point(key):
                    clock = datetime.fromisoformat(day+"T"+today[key+"_time"]).replace(tzinfo=temperature_history.TZ)
                    return (today[key], int(clock.timestamp()))
                h.update(day=day, at=now, min=point("min") if today.get("has_data") else None,
                         max=point("max") if today.get("has_data") else None)
            elif not fresh and "door" in sn:
                ev = _changes([(int(l["event_time"]) // 1000, str(l["value"]).lower() == "true")
                               for l in _logs(cfg, dev_id, "doorcontact_state", since24)])
                if not ev:     # nada nas últimas 24 h: pega o último registro da semana
                    ev_old = [(int(l["event_time"]) // 1000, str(l["value"]).lower() == "true")
                              for l in _logs(cfg, dev_id, "doorcontact_state", int((now - 7 * 86400) * 1000), size=1)]
                else:
                    ev_old = []
                h.update(at=now, sig=sig, ev=ev, since=(ev or ev_old or [(None, None)])[0][0],
                         last_open=next((t for t, v in ev + ev_old if v), None))
            elif not fresh and "motion" in sn:
                ev = [(int(l["event_time"]) // 1000, True)
                      for l in _logs(cfg, dev_id, "pir", since24) if l.get("value") == "pir"]
                last = ev[0][0] if ev else next((int(l["event_time"]) // 1000 for l in
                                                 _logs(cfg, dev_id, "pir", int((now - 7 * 86400) * 1000), size=50, pages=1)
                                                 if l.get("value") == "pir"), None)
                h.update(at=now, sig=sig, ev=ev, last_seen=last)
        except Exception as e:
            log.warning("Tuya histórico %s: %s", d["name"], e)

        item = {"id": dev_id, "name": d["name"], "online": d["online"], **sn}
        if "temp" in sn:
            cur = (sn["temp"], int(now))
            lo = min(h["min"], cur) if h.get("min") else cur
            hi = max(h["max"], cur) if h.get("max") else cur
            item.update(kind="temp", min=lo[0], min_at=lo[1], max=hi[0], max_at=hi[1])
        elif "door" in sn:
            role = _role(d)
            item.update(kind=role, open=sn["door"] == "Aberto", since=h.get("since"), last_open=h.get("last_open"))
            a, f = ("aberta", "fechada") if _fem(d["name"]) else ("aberto", "fechado")
            events += [{"t": t, "icon": role, "open": v, "text": f"{d['name']} {a if v else f}"} for t, v in h.get("ev", [])]
        elif d.get("meter"):
            item.update(kind="plug", on=d["on"], **d["meter"])
        elif "motion" in sn:
            item.update(kind="motion", last_seen=h.get("last_seen"),
                        today=[t for t, _ in h.get("ev", []) if t >= midnight])
            events += [{"t": t, "icon": "motion", "text": f"Movimento na {d['name'].lower()}" if _fem(d["name"])
                        else f"Movimento: {d['name']}"} for t, _ in h.get("ev", [])]
        else:
            continue
        out.append(item)
    state["home"] = out
    state["events"] = sorted(events, key=lambda e: -e["t"])[:16]
    return out


def command(cfg, dev_id, on=None, bri=None, code=None):
    d = next((x for x in state["devices"] if x["id"] == dev_id), None)
    if not d:
        return state
    if d.get("cat") in SECURITY_CATS:
        state["err"] = "Portões e fechaduras são somente leitura no GameHub."
        return state
    cmds = []
    gang = next((g for g in d.get("gangs") or [] if g["code"] == code), None) if code else None
    if code and not gang:
        state["err"] = "Botão do interruptor desconhecido"
        return state
    if on is not None and (gang or d["switch"]):
        cmds.append({"code": gang["code"] if gang else d["switch"], "value": bool(on)})
    if bri is not None and d["bri_code"]:
        lo, hi = _bri_range(cfg, dev_id, d["bri_code"])
        cmds.append({"code": d["bri_code"], "value": round(lo + max(1, min(100, int(bri))) * (hi - lo) / 100)})
    if not cmds:
        return state
    try:
        # Grupo de interruptores vinculados: tenta o principal e, se falhar, os outros.
        targets = [dev_id] + list(d.get("linked") or [])
        for i, target in enumerate(targets):
            try:
                _call(cfg, "POST", f"/v1.0/iot-03/devices/{target}/commands", body={"commands": cmds})
                break
            except Exception:
                if i == len(targets) - 1:
                    raise
        if gang and on is not None:
            gang["on"] = bool(on)
            d["on"] = any(g["on"] for g in d["gangs"])
        elif on is not None:
            d["on"] = bool(on)
        if bri is not None:
            d["bri"] = int(bri)
        state["err"] = ""
    except Exception as e:
        state["err"] = str(e)
        log.warning("Tuya comando: %s", e)
    return state
