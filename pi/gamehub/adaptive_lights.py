# GameHub (Raspberry Pi) - luz adaptativa (brilho/temperatura pela hora do dia)
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Reimplementação própria, inspirada no conceito de iluminação adaptativa:
# uma curva do dia (solar, quando há latitude/longitude configuradas; ou
# horários de nascer/pôr do sol configurados, rotulados como tal) define
# brilho-alvo e temperatura-alvo das luzes do setup.
#
# Padrão seguro: DESLIGADO e em modo de observação. Mesmo ativado em
# observação, nada é enviado: o site mostra o que faria. Só com
# enabled=True e observe_only=False o laço comanda, e ainda assim:
# - nunca liga nem apaga luz (só ajusta brilho/cor de luz acesa e lida);
# - cob/teto são só brilho (branco fixo); WS2811/PartyLight recebem
#   aproximação RGB da temperatura, identificada como aproximação — nenhum
#   controlador atual aceita temperatura de cor de verdade;
# - comando manual e cenas Jogar/Filme/Noite pausam o adaptativo;
# - anti-oscilação: faixa morta, passo máximo e intervalo mínimo por luz,
#   pensando no BLE e na subtensão do Pi (laço de 5 em 5 minutos).
#
# Configuração fora do Git: DATA_DIR/adaptive-lights.json (privado).
# O envio é injetável (command_fn) para testes sem acionar dispositivos.

import json
import math
import os
import threading
import time
from datetime import datetime

import store
import temperature_history

TZ = temperature_history.TZ
SCENES_PAUSE = {"jogar": "cena Jogar", "filme": "cena Filme", "noite": "cena Noite"}

DEFAULT_CONFIG = {
    "enabled": False,
    "observe_only": True,
    "latitude": None, "longitude": None,
    "sunrise": "06:30", "sunset": "18:30",
    "transition_min": 60,
    "day_bri": 80, "night_bri": 25, "min_bri": 5, "max_bri": 100,
    "day_temp_k": 4500, "night_temp_k": 2700, "temp_enabled": True,
    "night_mode": {"enabled": True, "start": "23:00", "end": "07:00",
                   "max_bri": 20, "max_temp_k": 2700},
    "pause_minutes": 120,
    "min_interval_s": 600,
    "deadband_bri": 3,
    "max_step": 10,
    "lights": {},
}


def _clamp(value, lo, hi):
    return max(lo, min(hi, value))


def _smoothstep(x):
    x = _clamp(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


def _minutes(text):
    hh, mm = str(text).split(":")
    return int(hh) * 60 + int(mm)


def kelvin_rgb(kelvin):
    """Aproximação RGB de temperatura de cor (curva genérica, sem biblioteca).

    É aproximação visual para fita RGB, não temperatura real do LED."""
    t = _clamp(float(kelvin), 1000, 12000) / 100.0
    r = 255 if t <= 66 else 329.698727446 * (t - 60) ** -0.1332047592
    g = (99.4708025861 * math.log(t) - 161.1195681661 if t <= 66
         else 288.1221695283 * (t - 60) ** -0.0755148492)
    b = 255 if t >= 66 else (0 if t <= 19 else
                             138.5177312231 * math.log(t - 10) - 305.0447927307)
    return [int(_clamp(round(x), 0, 255)) for x in (r, g, b)]


def solar_elevation(latitude, longitude, moment):
    """Elevação solar aproximada (graus), fórmula NOAA simplificada."""
    local = datetime.fromtimestamp(moment, TZ)
    day = local.timetuple().tm_yday
    hour = local.hour + local.minute / 60.0
    gamma = 2 * math.pi / 365.0 * (day - 1 + (hour - 12) / 24.0)
    eqtime = 229.18 * (0.000075 + 0.001868 * math.cos(gamma)
                       - 0.032077 * math.sin(gamma)
                       - 0.014615 * math.cos(2 * gamma)
                       - 0.040849 * math.sin(2 * gamma))
    decl = (0.006918 - 0.399912 * math.cos(gamma) + 0.070257 * math.sin(gamma)
            - 0.006758 * math.cos(2 * gamma) + 0.000907 * math.sin(2 * gamma)
            - 0.002697 * math.cos(3 * gamma) + 0.00148 * math.sin(3 * gamma))
    offset = local.utcoffset().total_seconds() / 3600.0
    tst = (hour * 60 + eqtime + 4 * longitude - 60 * offset) % 1440
    ha = math.radians(tst / 4 - 180 if tst / 4 >= 0 else tst / 4 + 180)
    lat = math.radians(latitude)
    cos_zenith = (math.sin(lat) * math.sin(decl)
                  + math.cos(lat) * math.cos(decl) * math.cos(ha))
    zenith = math.acos(_clamp(cos_zenith, -1, 1))
    return 90 - math.degrees(zenith)


class AdaptiveLights:
    def __init__(self, path=None):
        self._path = path
        self._lock = threading.RLock()
        self._loaded = False
        self._config = json.loads(json.dumps(DEFAULT_CONFIG))
        self._pauses = {}          # id ou "*" -> {"until": ts, "reason": str}
        self._last_command = {}    # id -> ts
        self._last_decisions = []

    def _file(self):
        return self._path or os.path.join(store.DATA_DIR, "adaptive-lights.json")

    def _load(self):
        if self._loaded:
            return
        self._loaded = True
        try:
            with open(self._file(), encoding="utf-8") as f:
                doc = json.load(f)
        except (FileNotFoundError, json.JSONDecodeError, OSError):
            return
        if isinstance(doc.get("config"), dict):
            merged = json.loads(json.dumps(DEFAULT_CONFIG))
            merged.update({k: v for k, v in doc["config"].items() if k in merged})
            if isinstance(doc["config"].get("night_mode"), dict):
                merged["night_mode"].update(doc["config"]["night_mode"])
            self._config = merged
        if isinstance(doc.get("pauses"), dict):
            self._pauses = doc["pauses"]
        if isinstance(doc.get("last_command"), dict):
            self._last_command = {k: float(v) for k, v in doc["last_command"].items()
                                  if isinstance(v, (int, float))}

    def _save(self):
        path = self._file()
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
        tmp = path + ".tmp"
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(json.dumps({"version": 1, "config": self._config,
                                "pauses": self._pauses,
                                "last_command": self._last_command},
                               ensure_ascii=False))
        os.replace(tmp, path)

    # -- configuração ---------------------------------------------------------
    def config(self):
        with self._lock:
            self._load()
            return json.loads(json.dumps(self._config))

    def update_config(self, payload):
        if not isinstance(payload, dict):
            raise ValueError("Configuração inválida.")
        with self._lock:
            self._load()
            cfg = json.loads(json.dumps(self._config))

            def boolean(key):
                if key in payload:
                    if not isinstance(payload[key], bool):
                        raise ValueError(f"{key} deve ser sim ou não.")
                    cfg[key] = payload[key]

            def number(key, lo, hi, integer=True):
                if key in payload:
                    value = payload[key]
                    if isinstance(value, bool) or not isinstance(value, (int, float)):
                        raise ValueError(f"{key} deve ser número.")
                    if not lo <= value <= hi:
                        raise ValueError(f"{key} fora do intervalo ({lo}–{hi}).")
                    cfg[key] = int(value) if integer else float(value)

            def clock(key):
                if key in payload:
                    value = payload[key]
                    try:
                        hh, mm = str(value).split(":")
                        if not (0 <= int(hh) <= 23 and 0 <= int(mm) <= 59):
                            raise ValueError
                    except (ValueError, AttributeError):
                        raise ValueError(f"{key} deve ser horário HH:MM.") from None
                    cfg[key] = f"{int(hh):02d}:{int(mm):02d}"

            for key in ("enabled", "observe_only", "temp_enabled"):
                boolean(key)
            for key, lo, hi in (("transition_min", 5, 240), ("day_bri", 1, 100),
                                ("night_bri", 1, 100), ("min_bri", 1, 100),
                                ("max_bri", 1, 100), ("day_temp_k", 1000, 9000),
                                ("night_temp_k", 1000, 9000),
                                ("pause_minutes", 1, 1440),
                                ("min_interval_s", 60, 86400),
                                ("deadband_bri", 0, 50), ("max_step", 1, 100)):
                number(key, lo, hi)
            for key, lo, hi in (("latitude", -90, 90), ("longitude", -180, 180)):
                if key in payload:
                    if payload[key] is None:
                        cfg[key] = None
                    else:
                        number(key, lo, hi, integer=False)
            clock("sunrise")
            clock("sunset")
            if cfg["min_bri"] > cfg["max_bri"]:
                raise ValueError("Brilho mínimo maior que o máximo.")
            if "night_mode" in payload:
                nm = payload["night_mode"]
                if not isinstance(nm, dict):
                    raise ValueError("Modo noturno inválido.")
                for key in ("enabled",):
                    if key in nm:
                        if not isinstance(nm[key], bool):
                            raise ValueError("Modo noturno: ativado deve ser sim ou não.")
                        cfg["night_mode"][key] = nm[key]
                for key in ("start", "end"):
                    if key in nm:
                        value = nm[key]
                        try:
                            hh, mm = str(value).split(":")
                            if not (0 <= int(hh) <= 23 and 0 <= int(mm) <= 59):
                                raise ValueError
                        except (ValueError, AttributeError):
                            raise ValueError(f"Modo noturno: {key} deve ser HH:MM.") from None
                        cfg["night_mode"][key] = f"{int(hh):02d}:{int(mm):02d}"
                for key, lo, hi in (("max_bri", 1, 100), ("max_temp_k", 1000, 9000)):
                    if key in nm:
                        value = nm[key]
                        if isinstance(value, bool) or not isinstance(value, (int, float)) \
                                or not lo <= value <= hi:
                            raise ValueError(f"Modo noturno: {key} fora do intervalo.")
                        cfg["night_mode"][key] = int(value)
            if "lights" in payload:
                rows = payload["lights"]
                if not isinstance(rows, dict) or len(rows) > 60:
                    raise ValueError("Configuração por luz inválida.")
                for light_id, row in rows.items():
                    if not isinstance(row, dict) or not str(light_id).strip():
                        raise ValueError("Configuração por luz inválida.")
                    current = dict(cfg["lights"].get(light_id) or {})
                    if "enabled" in row:
                        if not isinstance(row["enabled"], bool):
                            raise ValueError("Luz: ativado deve ser sim ou não.")
                        current["enabled"] = row["enabled"]
                    if "temp_enabled" in row:
                        if not isinstance(row["temp_enabled"], bool):
                            raise ValueError("Luz: temperatura deve ser sim ou não.")
                        current["temp_enabled"] = row["temp_enabled"]
                    for key in ("min_bri", "max_bri"):
                        if key in row:
                            if row[key] is None:
                                current[key] = None
                            elif isinstance(row[key], bool) \
                                    or not isinstance(row[key], (int, float)) \
                                    or not 1 <= row[key] <= 100:
                                raise ValueError(f"Luz: {key} fora do intervalo (1–100).")
                            else:
                                current[key] = int(row[key])
                    if current.get("min_bri") and current.get("max_bri") \
                            and current["min_bri"] > current["max_bri"]:
                        raise ValueError("Luz: brilho mínimo maior que o máximo.")
                    cfg["lights"][str(light_id)[:80]] = current
            self._config = cfg
            self._save()
            return self.config()

    def ensure_lights(self, lights):
        """Registra luz nova com padrão seguro (PartyLight fora, pelo BLE)."""
        with self._lock:
            self._load()
            changed = False
            for item in lights or []:
                if item["id"] not in self._config["lights"]:
                    self._config["lights"][item["id"]] = {
                        "enabled": item.get("kind") != "partylight",
                        "min_bri": None, "max_bri": None, "temp_enabled": True}
                    changed = True
            if changed:
                self._save()

    # -- pausas -----------------------------------------------------------------
    def note_manual(self, light_ids=None, reason="comando manual", now=None):
        now = time.time() if now is None else now
        with self._lock:
            self._load()
            until = now + self._config["pause_minutes"] * 60
            for light_id in (light_ids or ["*"]):
                self._pauses[light_id] = {"until": until, "reason": reason}
            self._save()

    def note_scene(self, name, now=None):
        if name in SCENES_PAUSE:
            self.note_manual(None, SCENES_PAUSE[name], now=now)
            return True
        return False

    def pause(self, minutes=None, now=None):
        now = time.time() if now is None else now
        with self._lock:
            self._load()
            span = minutes if minutes is not None else self._config["pause_minutes"]
            if isinstance(span, bool) or not isinstance(span, (int, float)) \
                    or not 1 <= span <= 1440:
                raise ValueError("Pausa deve ser de 1 a 1440 minutos.")
            self._pauses["*"] = {"until": now + span * 60, "reason": "pausa manual"}
            self._save()

    def resume(self):
        with self._lock:
            self._load()
            self._pauses = {}
            self._save()

    def _pause_for(self, light_id, now):
        best = None
        for key in ("*", light_id):
            row = self._pauses.get(key)
            if row and row.get("until", 0) > now:
                if best is None or row["until"] > best["until"]:
                    best = row
        return best

    # -- curva do dia -------------------------------------------------------------
    def day_factor(self, now=None):
        """(fator 0–1, fonte, elevação ou None). 1 = pleno dia, 0 = noite."""
        now = time.time() if now is None else now
        cfg = self.config()
        if cfg.get("latitude") is not None and cfg.get("longitude") is not None:
            elevation = solar_elevation(cfg["latitude"], cfg["longitude"], now)
            return _smoothstep((elevation + 2) / 12.0), "curva solar", round(elevation, 1)
        local = datetime.fromtimestamp(now, TZ)
        minute = local.hour * 60 + local.minute
        sunrise, sunset = _minutes(cfg["sunrise"]), _minutes(cfg["sunset"])
        transition = cfg["transition_min"]
        if sunrise <= minute <= sunset:
            edge = min(minute - sunrise, sunset - minute)
            factor = _smoothstep(edge / transition) if transition else 1.0
        else:
            factor = 0.0
        return factor, "horários configurados (sem latitude/longitude)", None

    def _night_mode(self, now):
        cfg = self._config
        nm = cfg["night_mode"]
        if not nm.get("enabled"):
            return False
        local = datetime.fromtimestamp(now, TZ)
        minute = local.hour * 60 + local.minute
        start, end = _minutes(nm["start"]), _minutes(nm["end"])
        return start <= minute or minute < end if start > end else start <= minute < end

    def targets(self, now=None):
        now = time.time() if now is None else now
        cfg = self.config()
        factor, source, elevation = self.day_factor(now)
        bri = cfg["night_bri"] + (cfg["day_bri"] - cfg["night_bri"]) * factor
        temp = cfg["night_temp_k"] + (cfg["day_temp_k"] - cfg["night_temp_k"]) * factor
        night = self._night_mode(now)
        if night:
            bri = min(bri, cfg["night_mode"]["max_bri"])
            temp = min(temp, cfg["night_mode"]["max_temp_k"])
        return {"factor": round(factor, 3), "source": source, "elevation": elevation,
                "night_mode": night,
                "bri": int(round(_clamp(bri, cfg["min_bri"], cfg["max_bri"]))),
                "temp_k": int(round(temp))}

    # -- avaliação e comando -------------------------------------------------------
    def evaluate(self, lights, now=None):
        """Decisão por luz, sem enviar nada. `lights` no formato panel_list()."""
        now = time.time() if now is None else now
        with self._lock:
            self.ensure_lights(lights)
            cfg = self._config
            target = self.targets(now)
            mode = ("desligado" if not cfg["enabled"]
                    else "observação" if cfg["observe_only"] else "ativo")
            decisions = []
            for item in lights or []:
                per = cfg["lights"].get(item["id"]) or {}
                lo = per.get("min_bri") or cfg["min_bri"]
                hi = per.get("max_bri") or cfg["max_bri"]
                bri_target = int(_clamp(target["bri"], lo, hi))
                color_capable = bool((item.get("caps") or {}).get("color"))
                temp_on = bool(cfg["temp_enabled"] and per.get("temp_enabled", True)
                               and color_capable)
                rgb = kelvin_rgb(target["temp_k"]) if temp_on else None
                pause = self._pause_for(item["id"], now)
                reason, action = "", "nenhuma"
                if not cfg["enabled"]:
                    reason = "adaptativo desligado"
                elif not per.get("enabled", True):
                    reason = "luz fora do adaptativo"
                elif pause:
                    reason = f"pausado ({pause['reason']})"
                elif not item.get("ok"):
                    reason = "sem leitura"
                elif not item.get("on"):
                    reason = "luz apagada (adaptativo não liga)"
                elif item.get("bri") is not None and \
                        abs(bri_target - item["bri"]) <= cfg["deadband_bri"] and \
                        not self._rgb_far(item, rgb):
                    reason = "dentro da faixa (anti-oscilação)"
                elif now - self._last_command.get(item["id"], 0) < cfg["min_interval_s"]:
                    reason = "aguardando intervalo mínimo"
                else:
                    reason = ("modo noturno" if target["night_mode"] else target["source"])
                    action = "observar" if cfg["observe_only"] else "comandar"
                decisions.append({
                    "id": item["id"], "name": item.get("name", item["id"]),
                    "kind": item.get("kind"), "on": bool(item.get("on")),
                    "ok": bool(item.get("ok")), "bri": item.get("bri"),
                    "target_bri": bri_target,
                    "target_temp_k": target["temp_k"] if temp_on else None,
                    "target_rgb": rgb,
                    "temp_aproximacao_rgb": bool(temp_on),
                    "caps": {"bri": True, "temp_real": False,
                             "rgb_aproximacao": color_capable},
                    "enabled": bool(per.get("enabled", True)),
                    "paused_until": int(pause["until"]) if pause else None,
                    "pause_reason": pause["reason"] if pause else "",
                    "action": action, "reason": reason,
                })
            self._last_decisions = decisions
            return {"mode": mode, "enabled": cfg["enabled"],
                    "observe_only": cfg["observe_only"], "target": target,
                    "lights": decisions}

    @staticmethod
    def _rgb_far(item, rgb):
        if not rgb or not item.get("rgb"):
            return False
        return max(abs(a - b) for a, b in zip(item["rgb"], rgb)) > 24

    def tick(self, lights, command_fn, now=None):
        """Um passo do laço. Só envia se ativo (não observação), respeitando
        pausa, faixa morta, intervalo e passo máximo. command_fn injetável."""
        now = time.time() if now is None else now
        with self._lock:
            result = self.evaluate(lights, now)
            sent = []
            if result["mode"] != "ativo":
                return {**result, "sent": sent}
            cfg = self._config
            by_id = {item["id"]: item for item in lights or []}
            for decision in result["lights"]:
                if decision["action"] != "comandar":
                    continue
                item = by_id[decision["id"]]
                settings = {}
                if item.get("bri") is not None:
                    step = _clamp(decision["target_bri"] - item["bri"],
                                  -cfg["max_step"], cfg["max_step"])
                    if abs(decision["target_bri"] - item["bri"]) > cfg["deadband_bri"]:
                        settings["bri"] = int(item["bri"] + step)
                if decision["target_rgb"] and self._rgb_far(item, decision["target_rgb"]):
                    settings["color"] = tuple(decision["target_rgb"])
                if not settings:
                    continue
                command_fn(decision["id"], settings)
                self._last_command[decision["id"]] = now
                sent.append({"id": decision["id"], "settings": {
                    k: list(v) if isinstance(v, tuple) else v
                    for k, v in settings.items()}})
            if sent:
                self._save()
            return {**result, "sent": sent}

    def snapshot(self, lights, now=None):
        with self._lock:
            result = self.evaluate(lights, now)
            return {"version": 1, "config": self.config(), **result}

    def panel_block(self, lights, now=None):
        result = self.evaluate(lights, now)
        paused = any(d["paused_until"] for d in result["lights"])
        return {"version": 1, "enabled": result["enabled"],
                "observe_only": result["observe_only"], "mode": result["mode"],
                "target_bri": result["target"]["bri"],
                "target_temp_k": result["target"]["temp_k"],
                "night_mode": result["target"]["night_mode"],
                "paused": paused}


service = AdaptiveLights()
