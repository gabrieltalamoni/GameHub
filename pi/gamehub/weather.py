# GameHub (Raspberry Pi) - previsão do tempo pela Open-Meteo (grátis, sem conta)
# SPDX-License-Identifier: GPL-3.0-or-later

import logging
import time

import requests

log = logging.getLogger("gamehub")

# Códigos WMO → (ícone, texto)
WMO = {0: ("☀️", "Céu limpo"), 1: ("🌤️", "Quase limpo"), 2: ("⛅", "Parcialmente nublado"), 3: ("☁️", "Nublado"),
       45: ("🌫️", "Neblina"), 48: ("🌫️", "Neblina"), 51: ("🌦️", "Garoa"), 53: ("🌦️", "Garoa"), 55: ("🌦️", "Garoa forte"),
       61: ("🌧️", "Chuva fraca"), 63: ("🌧️", "Chuva"), 65: ("🌧️", "Chuva forte"), 66: ("🌧️", "Chuva gelada"),
       67: ("🌧️", "Chuva gelada"), 71: ("🌨️", "Neve"), 73: ("🌨️", "Neve"), 75: ("🌨️", "Neve forte"),
       80: ("🌦️", "Pancadas de chuva"), 81: ("🌧️", "Pancadas de chuva"), 82: ("⛈️", "Pancadas fortes"),
       95: ("⛈️", "Trovoadas"), 96: ("⛈️", "Trovoadas com granizo"), 99: ("⛈️", "Trovoadas com granizo")}

state = {"ok": False, "err": "", "city": "", "now": None, "days": [], "at": 0}
_geo = {"q": "", "lat": None, "lon": None, "name": ""}
http = requests.Session()
UF = {"ac": "acre", "al": "alagoas", "ap": "amapá", "am": "amazonas", "ba": "bahia", "ce": "ceará", "df": "distrito federal",
      "es": "espírito santo", "go": "goiás", "ma": "maranhão", "mt": "mato grosso", "ms": "mato grosso do sul",
      "mg": "minas gerais", "pa": "pará", "pb": "paraíba", "pr": "paraná", "pe": "pernambuco", "pi": "piauí",
      "rj": "rio de janeiro", "rn": "rio grande do norte", "rs": "rio grande do sul", "ro": "rondônia", "rr": "roraima",
      "sc": "santa catarina", "sp": "são paulo", "se": "sergipe", "to": "tocantins"}


def _wmo(code):
    return WMO.get(code, ("🌡️", ""))


def refresh(city):
    city = (city or "").strip()
    if not city:
        state.update(ok=False, err="", city="", now=None, days=[])
        return state
    try:
        if _geo["q"] != city:
            # Aceita "Cidade, Estado" (ou a sigla): o estado desempata cidades com o mesmo nome.
            name, _, hint = city.partition(",")
            hint = hint.strip().lower()
            hint = UF.get(hint, hint)
            r = http.get("https://geocoding-api.open-meteo.com/v1/search",
                         params={"name": name.strip(), "count": 10, "language": "pt", "format": "json"}, timeout=15).json()
            found = r.get("results") or []
            res = next((x for x in found if hint and hint in (x.get("admin1") or "").lower()), found[0] if found else None)
            if not res:
                state.update(ok=False, err=f"Cidade não encontrada: {city}", days=[])
                return state
            _geo.update(q=city, lat=res["latitude"], lon=res["longitude"],
                        name=", ".join(x for x in (res.get("name"), res.get("admin1")) if x))
        r = http.get("https://api.open-meteo.com/v1/forecast", timeout=15, params={
            "latitude": _geo["lat"], "longitude": _geo["lon"], "timezone": "auto", "forecast_days": 3,
            "current": "temperature_2m,weather_code,is_day",
            "daily": "weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"}).json()
        c, dd = r["current"], r["daily"]
        ico, txt = _wmo(c["weather_code"])
        if not c.get("is_day", 1) and c["weather_code"] in (0, 1):
            ico = "🌙"
        days = [{"date": dd["time"][i], "icon": _wmo(dd["weather_code"][i])[0], "text": _wmo(dd["weather_code"][i])[1],
                 "max": dd["temperature_2m_max"][i], "min": dd["temperature_2m_min"][i],
                 "rain": dd["precipitation_probability_max"][i]} for i in range(len(dd["time"]))]
        state.update(ok=True, err="", city=_geo["name"], now={"temp": c["temperature_2m"], "icon": ico, "text": txt},
                     days=days, at=int(time.time()))
    except Exception as e:
        state.update(ok=False, err="Previsão indisponível")
        log.warning("Previsão: %s", e)
    return state
