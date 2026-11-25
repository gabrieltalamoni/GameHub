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
    start = datetime.combine(today-timedelta(days=14),datetime.min.time(),TZ).timestamp()
    allowed = set(cfg.get("tv_home") or [])
    for device in list(devices):
        identity = device["id"]
        if identity not in allowed or not device.get("temp_code"):
            continue
        with database() as con:
            row=con.execute("SELECT last_end FROM home_temperature_imports WHERE id=?",(identity,)).fetchone()
        if row and day_at(row[0]) == today and now-row[0]<3600:
            continue
        if now-_retry.get(identity,0)<3600:
            continue
        _retry[identity]=now
        start_ms=int(max(start,row[0]-86400 if row else start)*1000)
        end_ms=int(now*1000)
        cursor=""
        newest=0
        complete=False
        try:
            for _ in range(50):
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
                    newest=max(newest,moment)
                record_samples(identity,device["name"],readings,now=now)
                if not response.get("has_more"):
                    complete=True
                    break
                following=response.get("last_row_key")
                if not following or following==cursor:
                    break
                cursor=following
        except Exception:
            log.warning("Não foi possível completar a importação de temperaturas de %s; os registros locais foram preservados.",device["name"])
        # Grava o progresso também quando as 50 páginas se esgotam ou a paginação
        # trava: sem isso a próxima tentativa recomeçaria do mesmo ponto e a
        # importação nunca avançaria naquele dia.
        resume=int(now) if complete else int(newest)
        if resume:
            with database() as con:
                con.execute("INSERT INTO home_temperature_imports VALUES (?,?) ON CONFLICT(id) DO UPDATE SET last_end=excluded.last_end",(identity,resume))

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

