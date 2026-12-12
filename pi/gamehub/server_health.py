"""Saúde do Raspberry Pi: tensão, temperatura, recursos e alertas contidos."""
import os, shutil, subprocess
from pathlib import Path

def parse_throttled(flags):
    if flags is None: return {"known": False, "undervoltage_now": None, "throttled_now": None,
                               "undervoltage_since_boot": None, "throttled_since_boot": None}
    return {"known": True, "undervoltage_now": bool(flags & 0x1), "freq_capped_now": bool(flags & 0x2),
            "throttled_now": bool(flags & 0x4), "soft_temp_limit_now": bool(flags & 0x8),
            "undervoltage_since_boot": bool(flags & 0x10000), "freq_capped_since_boot": bool(flags & 0x20000),
            "throttled_since_boot": bool(flags & 0x40000), "soft_temp_limit_since_boot": bool(flags & 0x80000)}

def alerts(health):
    out = []
    p = health.get("power") or {}
    if p.get("undervoltage_now"): out.append({"level": "alerta", "text": "Tensão baixa agora — confira a fonte do Pi."})
    elif p.get("undervoltage_since_boot"): out.append({"level": "aviso", "text": "Houve tensão baixa desde o boot."})
    t = health.get("temperature")
    if t is not None and t >= 80: out.append({"level": "alerta", "text": "Temperatura do Pi alta."})
    elif t is not None and t >= 70: out.append({"level": "aviso", "text": "Temperatura do Pi elevada."})
    if health.get("disk_total") and health.get("disk_free") is not None and health["disk_free"] < 0.1 * health["disk_total"]:
        out.append({"level": "aviso", "text": "Pouco espaço livre no cartão."})
    b = health.get("backup") or {}
    if b.get("known") and b.get("age_hours") is not None and b["age_hours"] > 48:
        out.append({"level": "aviso", "text": "Backup automático atrasado."})
    return out

def collect(integrations=None, backup_status=None):
    def read_number(path):
        try: return float(Path(path).read_text().split()[0])
        except (OSError, ValueError, IndexError): return None
    memory = {}
    try:
        for line in Path("/proc/meminfo").read_text().splitlines():
            k, v = line.split(":", 1)
            if k in ("MemTotal", "MemAvailable"): memory[k] = int(v.split()[0]) * 1024
    except (OSError, ValueError, IndexError): pass
    disk = shutil.disk_usage("/")
    temp = read_number("/sys/class/thermal/thermal_zone0/temp")
    try:
        out = subprocess.check_output(["/usr/bin/vcgencmd", "get_throttled"], text=True, timeout=2)
        flags = int(out.strip().split("=")[1], 16)
    except (OSError, ValueError, IndexError, subprocess.SubprocessError): flags = None
    try: load = [round(x, 2) for x in os.getloadavg()]
    except OSError: load = None
    h = {"uptime": read_number("/proc/uptime"),
         "temperature": None if temp is None else round(temp / 1000, 1),
         "ram_total": memory.get("MemTotal"), "ram_available": memory.get("MemAvailable"),
         "disk_total": disk.total, "disk_free": disk.free, "power_flags": flags,
         "power": parse_throttled(flags), "load": load,
         "integrations": integrations or [], "backup": backup_status or {"known": False}}
    h["alerts"] = alerts(h)
    return h
