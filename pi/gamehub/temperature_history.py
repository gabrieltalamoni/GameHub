"""Histórico local dos sensores de temperatura da casa, em dias de São Paulo."""
import copy
import logging
import math
import sqlite3
import threading
import time
from contextlib import contextmanager
from datetime import datetime, timedelta
from zoneinfo import ZoneInfo
import store

TZ = ZoneInfo("America/Sao_Paulo")
IMPORT_INTERVAL = 24 * 60 * 60
IMPORT_PAGES = 3
_lock = threading.RLock()
_cache = {}
_retry = {}
_purged = {}
log = logging.getLogger("gamehub")

@contextmanager
def database():
    con = sqlite3.connect(store.DB_PATH, timeout=10)
    try:
        con.executescript("""
          CREATE TABLE IF NOT EXISTS home_temperature_samples (
            sensor_id TEXT, ts INTEGER, day TEXT, temp REAL, source TEXT,
            PRIMARY KEY(sensor_id, ts, temp));
          CREATE INDEX IF NOT EXISTS home_temperature_day ON home_temperature_samples(sensor_id,day,temp,ts);
          CREATE INDEX IF NOT EXISTS home_temperature_day_only ON home_temperature_samples(day);
          CREATE TABLE IF NOT EXISTS home_temperature_sensors (id TEXT PRIMARY KEY, name TEXT);
          CREATE TABLE IF NOT EXISTS home_temperature_imports (id TEXT PRIMARY KEY, last_end INTEGER);
          CREATE TABLE IF NOT EXISTS home_temperature_pages (
            id TEXT PRIMARY KEY, start_ms INTEGER, end_ms INTEGER, cursor TEXT, done INTEGER);
          CREATE TABLE IF NOT EXISTS home_temperature_attempts (id TEXT PRIMARY KEY, at INTEGER);
        """)
        with con:
            yield con
    finally:
        con.close()

def day_at(ts):
    return datetime.fromtimestamp(ts,TZ).date()

def _purge(con, oldest, today):
    """A retenção muda uma vez por dia; sem isso o DELETE varre a tabela a cada leitura."""
    key = str(store.DB_PATH)
    if _purged.get(key) == today:
        return
    con.execute("DELETE FROM home_temperature_samples WHERE day < ?",(oldest,))
    _purged[key] = today

def record_samples(sensor_id, name, readings, source="reported", now=None):
    now = time.time() if now is None else now
    oldest = str(day_at(now)-timedelta(days=29))
    rows = []
    for value, ts in readings:
        if type(value) not in (int,float) or type(ts) not in (int,float):
            continue
        if not math.isfinite(value) or not math.isfinite(ts) or not -50 <= value <= 100 or ts > now+5:
            continue
        day = str(day_at(ts))
        if day < oldest:
            continue
        rows.append((sensor_id,int(ts),day,round(value,1),source))
    if not rows:
        return
    with _lock, database() as con:
        con.execute("INSERT INTO home_temperature_sensors VALUES (?,?) ON CONFLICT(id) DO UPDATE SET name=excluded.name",(sensor_id,str(name)[:100]))
        con.executemany("INSERT OR IGNORE INTO home_temperature_samples VALUES (?,?,?,?,?)",rows)
        _purge(con,oldest,str(day_at(now)))
        _cache.clear()

def observe(home, now=None):
    now = time.time() if now is None else now
    for item in home:
        if item.get("kind") == "temp" and item.get("online"):
            record_samples(item["id"],item["name"],[(item.get("temp"),now)],"observed",now)

def import_if_due(cfg, devices, query, now=None):
    now = time.time() if now is None else now
    today = day_at(now)
    window_start = int(datetime.combine(today-timedelta(days=14),datetime.min.time(),TZ).timestamp()*1000)
    allowed = set(cfg.get("tv_home") or [])
    for device in list(devices):
        identity = device["id"]
        if identity not in allowed or not device.get("temp_code"):
            continue
        with database() as con:
            row=con.execute("SELECT last_end FROM home_temperature_imports WHERE id=?",(identity,)).fetchone()
            progress=con.execute("SELECT start_ms,end_ms,cursor,done FROM home_temperature_pages WHERE id=?",(identity,)).fetchone()
            attempt=con.execute("SELECT at FROM home_temperature_attempts WHERE id=?",(identity,)).fetchone()
        pending=bool(progress and not progress[3] and progress[1]>=window_start)
        # A primeira passagem desta versão refaz a janela completa: o código
        # anterior podia marcar como concluída uma importação de só 50 páginas.
        if not pending and progress and progress[3] and row and day_at(row[0])==today and now-row[0]<IMPORT_INTERVAL:
            continue
        if attempt and now-attempt[0]<IMPORT_INTERVAL:
            continue
        _retry[identity]=now
        with database() as con:
            con.execute("INSERT INTO home_temperature_attempts VALUES (?,?) ON CONFLICT(id) DO UPDATE SET at=excluded.at",(identity,int(now)))
        if pending:
            start_ms,end_ms,cursor=progress[:3]
        else:
            start_ms=max(window_start,int((row[0]-86400)*1000)) if row and progress and progress[3] else window_start
            end_ms,cursor=int(now*1000),""
            with database() as con:
                con.execute("INSERT INTO home_temperature_pages VALUES (?,?,?,?,0) "
                            "ON CONFLICT(id) DO UPDATE SET start_ms=excluded.start_ms,end_ms=excluded.end_ms,cursor='',done=0",
                            (identity,start_ms,end_ms,cursor))
        try:
            for _ in range(IMPORT_PAGES):
                parameters={"codes":device["temp_code"],"start_time":start_ms,"end_time":end_ms,"size":100}
                if cursor: parameters["last_row_key"]=cursor
                response=query(cfg,"GET","/v2.0/cloud/thing/"+identity+"/report-logs",parameters)
                readings=[]
                for entry in response.get("logs") or []:
                    try:
                        value=float(entry["value"])/device.get("temp_div",1)
                        moment=int(entry["event_time"])/1000
                    except (ValueError,TypeError,KeyError,ZeroDivisionError): continue
                    readings.append((value,moment))
                record_samples(identity,device["name"],readings,now=now)
                if not response.get("has_more"):
                    with database() as con:
                        con.execute("INSERT INTO home_temperature_imports VALUES (?,?) "
                                    "ON CONFLICT(id) DO UPDATE SET last_end=MAX(last_end,excluded.last_end)",
                                    (identity,end_ms//1000))
                        con.execute("UPDATE home_temperature_pages SET cursor='',done=1 WHERE id=?",(identity,))
                    break
                following=response.get("last_row_key")
                if not following or following==cursor:
                    break
                cursor=following
                # Só avança depois de salvar as leituras. Se houver uma queda
                # entre as transações, a repetição é deduplicada na próxima vez.
                with database() as con:
                    con.execute("UPDATE home_temperature_pages SET cursor=? WHERE id=?",(cursor,identity))
        except Exception:
            log.warning("Não foi possível completar a importação de temperaturas de %s; os registros locais foram preservados.",device["name"])


def history(ids, devices=(), now=None):
    moment = time.time() if now is None else now
    today=day_at(moment)
    dates=[str(today-timedelta(days=14-i)) for i in range(15)]
    key=(str(store.DB_PATH),tuple(ids),str(today))
    with _lock:
        cached=_cache.get(key)
        if now is None and cached and moment-cached[0]<60:
            return copy.deepcopy(cached[1])
        names={d["id"]:d["name"] for d in devices if d.get("temp_code")}
        with database() as con:
            saved=dict(con.execute("SELECT id,name FROM home_temperature_sensors"))
            sensors=[]
            for identity in ids:
                if identity not in names and identity not in saved: continue
                records=con.execute("""
                  WITH ranked AS (
                    SELECT day,temp,ts,
                     ROW_NUMBER() OVER (PARTITION BY day ORDER BY temp,ts) AS lo,
                     ROW_NUMBER() OVER (PARTITION BY day ORDER BY temp DESC,ts) AS hi
                    FROM home_temperature_samples WHERE sensor_id=? AND day>=? AND day<=?)
                  SELECT day,MIN(temp),MAX(temp),COUNT(*),
                    MAX(CASE WHEN lo=1 THEN ts END),MAX(CASE WHEN hi=1 THEN ts END),MAX(ts)
                  FROM ranked GROUP BY day ORDER BY day
                """,(identity,dates[0],dates[-1])).fetchall()
                by_day={r[0]:r for r in records}
                days=[]
                for day in dates:
                    row=by_day.get(day)
                    days.append({"date":day,"has_data":bool(row),"min":row[1] if row else None,"max":row[2] if row else None,
                         "samples":row[3] if row else 0,"min_time":datetime.fromtimestamp(row[4],TZ).strftime("%H:%M") if row else "",
                         "max_time":datetime.fromtimestamp(row[5],TZ).strftime("%H:%M") if row else ""})
                sensors.append({"id":identity,"name":names.get(identity,saved.get(identity,"Sensor")),"days":days,
                    "updated_at":max((r[6] for r in records),default=0)})
        result={"timezone":"America/Sao_Paulo","today":str(today),"days":15,"sensors":sensors,
                "message":"Máximas e mínimas dos registros disponíveis. Dias sem dados aparecem como sem registro."}
        _cache[key]=(moment,copy.deepcopy(result))
        return result


def intraday(ids, now=None, buckets=48, step=1800):
    """Série de 24 h por sensor, em até 48 baldes de 30 min, só com amostras reais.

    Cada balde traz a média dos registros existentes naquele intervalo. Balde sem
    amostra fica None: nada é interpolado nem estimado. Consulta indexada e única
    por sensor, sem falar com a Tuya."""
    moment = time.time() if now is None else now
    end = int(moment // step * step)
    start = end - (buckets - 1) * step
    out = {}
    try:
        with _lock, database() as con:
            for identity in ids:
                rows = con.execute(
                    "SELECT (ts/?)*? AS bucket, AVG(temp) FROM home_temperature_samples "
                    "WHERE sensor_id=? AND ts>=? AND ts<=? GROUP BY bucket",
                    (step, step, identity, start, moment)).fetchall()
                found = {int(b): round(float(v), 1) for b, v in rows if v is not None}
                points = [[start + i * step, found.get(start + i * step)] for i in range(buckets)]
                out[identity] = {"from": start, "to": end, "step": step, "points": points}
    except Exception as e:
        log.warning("temperaturas: %s", e)
        return {}
    return out

