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
    temps = temperature_history.history(list(sensor_ids), devices, now=now)
    sensors = []
    for s in temps.get("sensors", []):
        days = [d for d in s.get("days", []) if d.get("has_data")]
        if days:
            sensors.append({"name": s.get("name"), "min_15d": min(d["min"] for d in days if d["min"] is not None),
                            "max_15d": max(d["max"] for d in days if d["max"] is not None),
                            "today": days[-1]})
    return {"energy": {"today_kwh": energy.get("today_kwh"), "days": energy.get("days", []),
                       **_week(energy.get("days", []))},
            "temperatures": sensors,
            "note": "Eventos da escada e consumo por hora ficam nos históricos existentes do painel; este relatório resume dia/semana sem coleta nova."}
