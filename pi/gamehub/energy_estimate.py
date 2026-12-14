# GameHub (Raspberry Pi) - estimativa de consumo sem medição
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Complementa as tomadas Tuya com medição (energy_history.py): para o que não
# tem tomada medidora, estima o consumo a partir de perfis de potência (W)
# configuráveis e dos estados confiáveis que o próprio GameHub já conhece
# (luzes acesas e brilho, PC online, TV ligada, consoles, jogando).
#
# Regras de honestidade:
# - Medido e estimado nunca se somam num número só sem rótulo: a API entrega
#   os dois blocos separados e o site mostra cartões distintos.
# - Dispositivo ligado numa tomada com medição (perfil "measured_by") fica
#   fora da estimativa, para não contar duas vezes.
# - Estado desconhecido/sem leitura não integra nada (nem zero inventado).
# - Perfis padrão são genéricos e marcados "a calibrar" até o dono editar.
# - A integração limita o intervalo entre amostras (MAX_DT): depois de uma
#   queda do Pi, não projeta horas de consumo que ninguém observou.
#
# Perfis e acumulados ficam fora do Git, em DATA_DIR/energy-estimate.json
# (arquivo privado, como o restante dos dados de execução).

import json
import os
import threading
import time
from datetime import datetime

import store
import temperature_history

TZ = temperature_history.TZ
MAX_DT = 900            # s; teto de integração entre duas amostras
KEEP_DAYS = 400         # dias de acumulados guardados (mês atual + histórico)
MAX_PROFILES = 120
MAX_WATTS = 10000.0

# Potências genéricas de partida (W), sempre "a calibrar" até edição do dono.
DEFAULT_WATTS = {
    "cob": {"watts_on": 15, "room": "Setup"},
    "ceiling": {"watts_on": 30, "room": "Setup"},
    "ws": {"watts_on": 20, "room": "Setup"},
    "partylight": {"watts_on": 25, "room": "Setup"},
    "tuya_light": {"watts_on": 9, "room": "Casa"},
    "tuya_switch": {"watts_on": 5, "room": "Casa"},
    "pc": {"watts_on": 150, "watts_gaming": 350, "watts_standby": 5, "room": "Setup"},
    "tv": {"watts_on": 120, "watts_standby": 1, "room": "Setup"},
    "console": {"watts_on": 180, "watts_gaming": 180, "watts_standby": 5, "room": "Setup"},
}
GENERIC = {"watts_on": 10, "room": "Casa"}


def day_at(ts):
    return datetime.fromtimestamp(ts, TZ).strftime("%Y-%m-%d")


def _num(value, lo, hi, label):
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise ValueError(f"{label} deve ser um número.")
    value = float(value)
    if value != value or value in (float("inf"), float("-inf")) or not lo <= value <= hi:
        raise ValueError(f"{label} fora do intervalo permitido ({lo:g}–{hi:g}).")
    return value


def _text(value, limit, label, allow_empty=False):
    if not isinstance(value, str):
        raise ValueError(f"{label} deve ser texto.")
    value = value.strip()[:limit]
    if not value and not allow_empty:
        raise ValueError(f"{label} não pode ficar vazio.")
    return value


class EnergyEstimate:
    """Perfis + integração de kWh estimado. `path` injetável para testes;
    sem path, resolve DATA_DIR a cada gravação (respeita GAMEHUB_DATA)."""

    def __init__(self, path=None):
        self._path = path
        self._lock = threading.RLock()
        self._loaded = False
        self._profiles = {}
        self._daily = {}          # dia -> {id: kwh}
        self._session = {"current": None, "last": None}
        self._last_ts = None
        self._prev_watts = {}
        self._last_states = {}
        self._last_measured = set()
        self._last_playing = False

    # -- persistência ------------------------------------------------------
    def _file(self):
        return self._path or os.path.join(store.DATA_DIR, "energy-estimate.json")

    def _load(self):
        if self._loaded:
            return
        self._loaded = True
        try:
            with open(self._file(), encoding="utf-8") as f:
                doc = json.load(f)
        except (FileNotFoundError, json.JSONDecodeError, OSError):
            return
        if isinstance(doc.get("profiles"), dict):
            self._profiles = {k: v for k, v in doc["profiles"].items() if isinstance(v, dict)}
        if isinstance(doc.get("daily"), dict):
            self._daily = {d: {k: float(v) for k, v in row.items()
                               if isinstance(v, (int, float))}
                           for d, row in doc["daily"].items() if isinstance(row, dict)}
        if isinstance(doc.get("session"), dict):
            self._session = {"current": doc["session"].get("current"),
                             "last": doc["session"].get("last")}

    def _save(self):
        doc = {"version": 1, "profiles": self._profiles, "daily": self._daily,
               "session": self._session}
        path = self._file()
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
        tmp = path + ".tmp"
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(json.dumps(doc, ensure_ascii=False))
        os.replace(tmp, path)

    # -- perfis ------------------------------------------------------------
    def ensure_profiles(self, states):
        """Cria perfil genérico (a calibrar) para dispositivo novo conhecido."""
        with self._lock:
            self._load()
            changed = False
            for dev_id, st in (states or {}).items():
                if dev_id in self._profiles or len(self._profiles) >= MAX_PROFILES:
                    continue
                base = DEFAULT_WATTS.get(st.get("kind"), GENERIC)
                self._profiles[dev_id] = {
                    "id": dev_id,
                    "name": str(st.get("name") or dev_id)[:60],
                    "kind": str(st.get("kind") or "generico")[:30],
                    "room": st.get("room") or base["room"],
                    "watts_on": base["watts_on"],
                    "watts_gaming": base.get("watts_gaming"),
                    "watts_standby": base.get("watts_standby"),
                    "enabled": True,
                    "measured_by": None,
                    "calibrated": False,
                }
                changed = True
            if changed:
                self._save()
            return self._profiles

    def update_profiles(self, payload):
        """Valida e grava edições do site. Aceita {"profiles":[{id,...}]}."""
        if not isinstance(payload, dict) or not isinstance(payload.get("profiles"), list):
            raise ValueError("Informe a lista de perfis.")
        rows = payload["profiles"]
        if not rows or len(rows) > MAX_PROFILES:
            raise ValueError("Lista de perfis vazia ou grande demais.")
        with self._lock:
            self._load()
            staged = {}
            for row in rows:
                if not isinstance(row, dict):
                    raise ValueError("Perfil inválido.")
                dev_id = _text(row.get("id"), 120, "Identificador")
                current = dict(self._profiles.get(dev_id) or {
                    "id": dev_id, "name": dev_id, "kind": "generico", "room": "Casa",
                    "watts_on": GENERIC["watts_on"], "watts_gaming": None,
                    "watts_standby": None, "enabled": True, "measured_by": None,
                    "calibrated": False})
                if "name" in row:
                    current["name"] = _text(row["name"], 60, "Nome")
                if "room" in row:
                    current["room"] = _text(row["room"], 40, "Ambiente")
                if "watts_on" in row:
                    current["watts_on"] = _num(row["watts_on"], 0, MAX_WATTS, "Potência ligado")
                for key, label in (("watts_gaming", "Potência jogando"),
                                   ("watts_standby", "Potência em espera")):
                    if key in row:
                        current[key] = (None if row[key] is None
                                        else _num(row[key], 0, MAX_WATTS, label))
                if "enabled" in row:
                    if not isinstance(row["enabled"], bool):
                        raise ValueError("Ativado deve ser sim ou não.")
                    current["enabled"] = row["enabled"]
                if "measured_by" in row:
                    current["measured_by"] = (None if row["measured_by"] in (None, "")
                                              else _text(row["measured_by"], 120, "Tomada medidora"))
                current["calibrated"] = True
                staged[dev_id] = current
            self._profiles.update(staged)
            self._save()
            return [dict(self._profiles[k]) for k in staged]

    # -- amostragem ----------------------------------------------------------
    def _watts(self, profile, st, measured_ids):
        """W estimados agora, ou None quando não dá para afirmar o estado."""
        if not profile.get("enabled", True):
            return 0.0
        measured_by = profile.get("measured_by") or st.get("measured_by")
        if measured_by and measured_by in measured_ids:
            return None                     # já está na medição da tomada
        if not st.get("reliable") or st.get("on") is None:
            return None
        if st.get("standby"):
            watts = profile.get("watts_standby")
            return float(watts) if watts is not None else 0.0
        if not st["on"]:
            return 0.0
        if st.get("gaming") and profile.get("watts_gaming") is not None:
            watts = float(profile["watts_gaming"])
        else:
            watts = float(profile.get("watts_on") or 0)
        bri = st.get("bri")
        if bri is not None and st.get("kind") in ("cob", "ceiling", "ws",
                                                  "partylight", "tuya_light"):
            # Fita/luz dimerizável: parcela fixa do controlador + proporcional.
            watts *= 0.1 + 0.9 * max(0, min(100, float(bri))) / 100.0
        return watts

    def sample(self, states, measured_ids=(), playing=False, now=None):
        """Integra o intervalo desde a amostra anterior (limitado a MAX_DT)."""
        now = time.time() if now is None else now
        states = states or {}
        measured_ids = set(measured_ids or ())
        with self._lock:
            self.ensure_profiles(states)
            current = {}
            for dev_id, st in states.items():
                profile = self._profiles.get(dev_id)
                if profile:
                    current[dev_id] = self._watts(profile, st, measured_ids)
            if self._last_ts is not None:
                dt = max(0.0, min(now - self._last_ts, MAX_DT))
                if dt > 0:
                    day = day_at(now)
                    row = self._daily.setdefault(day, {})
                    session_kwh = 0.0
                    for dev_id, watts in current.items():
                        prev = self._prev_watts.get(dev_id)
                        if watts is None or prev is None:
                            continue
                        kwh = (prev + watts) / 2.0 * dt / 3600000.0
                        if kwh:
                            row[dev_id] = round(row.get(dev_id, 0.0) + kwh, 6)
                            if self._session["current"] is not None:
                                session_kwh += kwh
                    if self._session["current"] is not None and session_kwh:
                        cur = self._session["current"]
                        cur["kwh"] = round(cur.get("kwh", 0.0) + session_kwh, 6)
                    self._prune(day)
                    self._save()
            self._update_session(playing, now)
            self._last_ts = now
            self._prev_watts = current
            self._last_states = states
            self._last_measured = measured_ids
            self._last_playing = bool(playing)
            return current

    def _prune(self, today):
        days = sorted(self._daily)
        for day in days[:-KEEP_DAYS] if len(days) > KEEP_DAYS else []:
            del self._daily[day]

    def _update_session(self, playing, now):
        cur = self._session["current"]
        if playing and cur is None:
            self._session["current"] = {"started_at": int(now), "ended_at": None,
                                        "kwh": 0.0}
            self._save()
        elif not playing and cur is not None:
            cur["ended_at"] = int(now)
            cur["seconds"] = max(0, int(now - cur["started_at"]))
            self._session["last"] = cur
            self._session["current"] = None
            self._save()

    # -- leitura -------------------------------------------------------------
    def _totals(self, day, month):
        today = self._daily.get(day, {})
        month_row = {}
        for d, row in self._daily.items():
            if d.startswith(month):
                for dev_id, kwh in row.items():
                    month_row[dev_id] = month_row.get(dev_id, 0.0) + kwh
        return today, month_row

    def snapshot(self, states=None, measured_ids=None, measured=None,
                 tarifa=0, now=None):
        """Bloco completo para o site: medido e estimado sempre separados."""
        now = time.time() if now is None else now
        with self._lock:
            self._load()
            if states is not None:
                self.ensure_profiles(states)
                self._last_states = states
            if measured_ids is not None:
                self._last_measured = set(measured_ids)
            states = self._last_states
            day, month = day_at(now), day_at(now)[:7]
            today_row, month_row = self._totals(day, month)
            devices, rooms = [], {}
            current_w = 0.0
            for dev_id, profile in sorted(self._profiles.items(),
                                          key=lambda kv: kv[1].get("name", kv[0]).lower()):
                st = states.get(dev_id) or {}
                watts = self._watts(profile, st, self._last_measured) if st else None
                excluded = bool((profile.get("measured_by") or st.get("measured_by"))
                                and (profile.get("measured_by") or st.get("measured_by"))
                                in self._last_measured)
                if watts:
                    current_w += watts
                today_kwh = round(today_row.get(dev_id, 0.0), 4)
                month_kwh = round(month_row.get(dev_id, 0.0), 4)
                room = rooms.setdefault(profile.get("room") or "Casa",
                                        {"room": profile.get("room") or "Casa",
                                         "watts_now": 0.0, "today_kwh": 0.0,
                                         "month_kwh": 0.0})
                room["watts_now"] = round(room["watts_now"] + (watts or 0), 1)
                room["today_kwh"] = round(room["today_kwh"] + today_kwh, 4)
                room["month_kwh"] = round(room["month_kwh"] + month_kwh, 4)
                devices.append({
                    **{k: profile.get(k) for k in
                       ("id", "name", "kind", "room", "watts_on", "watts_gaming",
                        "watts_standby", "enabled", "measured_by", "calibrated")},
                    "on": st.get("on"), "reliable": bool(st.get("reliable")),
                    "standby": bool(st.get("standby")), "gaming": bool(st.get("gaming")),
                    "bri": st.get("bri"),
                    "watts_now": None if watts is None else round(watts, 1),
                    "excluded_measured": excluded,
                    "today_kwh": today_kwh, "month_kwh": month_kwh,
                    "today_cost": round(today_kwh * tarifa, 2),
                    "month_cost": round(month_kwh * tarifa, 2),
                })
            today_kwh = round(sum(today_row.values()), 4)
            month_kwh = round(sum(month_row.values()), 4)
            session = {"playing": self._last_playing,
                       "current": self._session_view(self._session["current"], now, tarifa),
                       "last": self._session_view(self._session["last"], now, tarifa)}
            return {
                "version": 1, "at": int(now), "timezone": "America/Sao_Paulo",
                "tarifa": tarifa,
                "measured": measured or {"today_kwh": None, "month_kwh": None,
                                         "today_cost": None, "month_cost": None,
                                         "has_data": False, "devices": []},
                "estimated": {
                    "watts_now": round(current_w, 1),
                    "today_kwh": today_kwh, "month_kwh": month_kwh,
                    "today_cost": round(today_kwh * tarifa, 2),
                    "month_cost": round(month_kwh * tarifa, 2),
                    "devices": devices,
                    "rooms": sorted(rooms.values(), key=lambda r: r["room"].lower()),
                    "session": session,
                    "note": ("Estimativa por perfis de potência e estados conhecidos; "
                             "não é medição. Perfis marcados “a calibrar” usam "
                             "valores genéricos."),
                },
            }

    @staticmethod
    def _session_view(session, now, tarifa):
        if not session:
            return None
        seconds = session.get("seconds")
        if seconds is None:
            seconds = max(0, int(now - session.get("started_at", now)))
        kwh = round(float(session.get("kwh") or 0), 4)
        return {"started_at": session.get("started_at"),
                "ended_at": session.get("ended_at"), "seconds": seconds,
                "kwh": kwh, "cost": round(kwh * tarifa, 2)}

    def panel_block(self, now=None):
        """Resumo compacto para a Guition (campos novos, painel antigo ignora)."""
        now = time.time() if now is None else now
        with self._lock:
            self._load()
            day, month = day_at(now), day_at(now)[:7]
            today_row, month_row = self._totals(day, month)
            watts = sum(w for w in self._prev_watts.values() if w)
            cur = self._session["current"]
            return {"version": 1, "watts_now": round(watts, 1),
                    "today_kwh": round(sum(today_row.values()), 3),
                    "month_kwh": round(sum(month_row.values()), 3),
                    "playing": self._last_playing,
                    "session_kwh": round(float(cur.get("kwh") or 0), 3) if cur else 0}


service = EnergyEstimate()
