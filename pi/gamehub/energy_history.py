# GameHub (Raspberry Pi) - histórico diário de consumo das tomadas
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A Tuya grátis não entrega relatório diário, então o GameHub soma a potência lida
# a cada cinco minutos. O total do dia fica em energy.json (tuya._energy_step) e aqui só
# guardamos o fechamento de cada dia, uma linha por tomada, para o gráfico de 15 dias.

import logging
import sqlite3
import threading
import time
from contextlib import contextmanager
from datetime import datetime, timedelta

import store
import temperature_history

TZ = temperature_history.TZ
DAYS = 15          # dias mostrados no painel e no site
KEEP_DAYS = 90     # dias guardados no banco
WRITE_EVERY = 300  # segundos entre gravações no cartão

_lock = threading.RLock()
_last_write = 0.0
_last_day = ""
log = logging.getLogger("gamehub")


@contextmanager
def database():
    con = sqlite3.connect(store.DB_PATH, timeout=10)
    try:
        con.executescript("""
          CREATE TABLE IF NOT EXISTS energy_daily (
            device_id TEXT, day TEXT, kwh REAL, PRIMARY KEY(device_id, day));
          CREATE INDEX IF NOT EXISTS energy_daily_day ON energy_daily(day);
          CREATE TABLE IF NOT EXISTS energy_devices (id TEXT PRIMARY KEY, name TEXT);
        """)
        with con:
            yield con
    finally:
        con.close()


def day_at(ts):
    return datetime.fromtimestamp(ts, TZ).strftime("%Y-%m-%d")


def record_totals(day, kwh, devices, now=None, force=False):
    """Grava o total acumulado do dia por tomada.

    Chamado a cada leitura da Tuya, mas só escreve no cartão a cada WRITE_EVERY
    segundos, ou na hora quando o dia vira (force)."""
    global _last_write, _last_day
    now = time.time() if now is None else now
    rows = [(d["id"], str(d["name"])[:100], round(float(kwh.get(d["id"], 0.0)), 4))
            for d in devices if d.get("meter") and d.get("id") in kwh]
    if not rows:
        return
    if not force and _last_day == day and now - _last_write < WRITE_EVERY:
        return
    oldest = (datetime.strptime(day, "%Y-%m-%d") - timedelta(days=KEEP_DAYS - 1)).strftime("%Y-%m-%d")
    try:
        with _lock, database() as con:
            con.executemany("INSERT INTO energy_devices VALUES (?,?) ON CONFLICT(id) DO UPDATE SET name=excluded.name",
                            [(r[0], r[1]) for r in rows])
            con.executemany("INSERT INTO energy_daily VALUES (?,?,?) "
                            "ON CONFLICT(device_id,day) DO UPDATE SET kwh=excluded.kwh",
                            [(r[0], day, r[2]) for r in rows])
            con.execute("DELETE FROM energy_daily WHERE day < ?", (oldest,))
        _last_write, _last_day = now, day
    except Exception as e:
        log.warning("energia: %s", e)


def history(devices, tarifa=0, now=None):
    """Consumo dos últimos DAYS dias, por tomada e no total, com o custo pela tarifa."""
    now = time.time() if now is None else now
    today = day_at(now)
    days = [(datetime.strptime(today, "%Y-%m-%d") - timedelta(days=i)).strftime("%Y-%m-%d")
            for i in range(DAYS - 1, -1, -1)]
    try:
        with _lock, database() as con:
            rows = con.execute("SELECT device_id, day, kwh FROM energy_daily WHERE day >= ?", (days[0],)).fetchall()
            names = dict(con.execute("SELECT id, name FROM energy_devices").fetchall())
    except Exception as e:
        log.warning("energia: %s", e)
        rows, names = [], {}
    saved = {}
    for device_id, day, kwh in rows:
        saved.setdefault(device_id, {})[day] = float(kwh or 0)
    plugs = [d for d in devices if d.get("meter") and d.get("id")]
    order = [d["id"] for d in plugs] + [i for i in saved if i not in {d["id"] for d in plugs}]
    by_id = {d["id"]: d for d in plugs}
    out = []
    for device_id in order:
        d = by_id.get(device_id) or {}
        registered = saved.get(device_id, {})
        series = [{"date": day, "kwh": round(registered.get(day, 0.0), 3), "has_data": day in registered} for day in days]
        total = sum(s["kwh"] for s in series)
        out.append({"id": device_id, "name": d.get("name") or names.get(device_id) or "Tomada",
                    "online": bool(d.get("online")), "present": bool(d),
                    "has_data": any(s["has_data"] for s in series), "today_has_data": series[-1]["has_data"],
                    "today": series[-1]["kwh"], "total": round(total, 3),
                    "cost": round(total * tarifa, 2), "days": series})
    total_kwh = round(sum(x["total"] for x in out), 3)
    today_kwh = round(sum(x["today"] for x in out), 3)
    message = ("Consumo somado pelo GameHub a cada leitura da Tuya · Dias e horários de São Paulo"
               if out else "Nenhuma tomada com medição de consumo na Tuya.")
    return {"timezone": "America/Sao_Paulo", "today": today, "days": DAYS, "tarifa": tarifa,
            "devices": out, "total_kwh": total_kwh, "total_cost": round(total_kwh * tarifa, 2),
            "today_kwh": today_kwh, "today_cost": round(today_kwh * tarifa, 2), "message": message,
            "has_data": any(d["has_data"] for d in out), "today_has_data": any(d["today_has_data"] for d in out)}
