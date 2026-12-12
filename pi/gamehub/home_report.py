"""Relatório simples da casa a partir dos históricos já coletados. Sem coleta nova."""
from datetime import datetime, timedelta
import energy_history, temperature_history

def _week(days):
    vals = [d["kwh"] for d in days if d.get("has_data")]
    return {"kwh_7d": round(sum(vals[-7:]), 2), "kwh_15d": round(sum(vals), 2),
            "best_day": max(days, key=lambda d: d["kwh"]) if days else None,
            "days_with_data": len(vals)}

def build(devices, tarifa=0, sensor_ids=(), now=None):
    energy = energy_history.history(devices, tarifa, now=now)
    # energy["days"] é a contagem; a série fica por tomada em devices[].days.
    series = {}
    for dev in energy.get("devices", []):
        for d in dev.get("days", []):
            row = series.setdefault(d["date"], {"date": d["date"], "kwh": 0.0, "has_data": False})
            row["kwh"] = round(row["kwh"] + d["kwh"], 3); row["has_data"] = row["has_data"] or d["has_data"]
    energy_days = [series[k] for k in sorted(series)]
    temps = temperature_history.history(list(sensor_ids), devices, now=now)
    sensors = []
    for s in temps.get("sensors", []):
        days = [d for d in s.get("days", []) if d.get("has_data")]
        if days:
            sensors.append({"name": s.get("name"), "min_15d": min(d["min"] for d in days if d["min"] is not None),
                            "max_15d": max(d["max"] for d in days if d["max"] is not None),
                            "today": days[-1]})
    return {"energy": {"today_kwh": energy.get("today_kwh"), "days": energy_days,
                       **_week(energy_days)},
            "temperatures": sensors,
            "note": "Eventos da escada e consumo por hora ficam nos históricos existentes do painel; este relatório resume dia/semana sem coleta nova."}
