# GameHub (Raspberry Pi) - servidor: busca os dados e entrega o painel
# SPDX-License-Identifier: GPL-3.0-or-later

import logging
import os
import socket
import threading
import time
from datetime import datetime, timedelta

import hashlib
import io
from urllib.parse import urlparse

from flask import Flask, abort, jsonify, redirect, request, send_file, send_from_directory
from PIL import Image

import fetchers
import lights
import store
import display_scenes
import scene_events
import pc
import consoles
import shutdown_all
import tuya
import tv
import weather
import partylight
import energy_history
import energy_estimate
import adaptive_lights
import guition_ota
import temperature_history
import system_control
import hdmi
import subprocess
import network_monitor
import camera
import ble_radio
import ble_host
import pixel_display
import pixel_events
import panel_assets
import server_health
import backup as backup_mod
import home_report
import events as events_mod
import command_token
import football

logging.basicConfig(level=logging.INFO, format="%(asctime)s %(message)s")
log = logging.getLogger("gamehub")

BASE = os.path.dirname(os.path.abspath(__file__))
app = Flask(__name__, static_folder=os.path.join(BASE, "static"), static_url_path="/static")

app.register_blueprint(pixel_display.bp)
app.register_blueprint(panel_assets.bp)   # arte 2.6 da Guition, somente leitura
app.register_blueprint(events_mod.bp)     # eventos SSE/long-poll; /api/panel segue igual
app.register_blueprint(football.bp)       # Football Hub; coleta em thread própria
app.before_request(command_token.check)   # token opcional, desligado por padrão

@app.after_request
def _events_bump_on_command(response):
    # Comando aceito muda o estado: avisa quem espera em /api/events(/wait)
    # para buscar /api/panel já, sem esperar a consulta de reserva.
    # /api/pc/hello é batimento do app do Windows, não comando: não avisa.
    if (request.method == "POST" and response.status_code < 400
            and request.path not in command_token.EXEMPT
            and request.path.startswith(command_token.COMMAND_PREFIXES)):
        events_mod.bump()
    return response

cfg = store.load_config()
state = store.load_json("state.json", {"profiles": {}, "games": [], "achs": [], "updated": 0, "version": 0})
scenes_doc = display_scenes.load()
# Evento confirmado (jogar/filme) com histerese; avança a cada /api/panel,
# que a Guition consulta a cada poucos segundos. Só apresentação.
scene_event_tracker = scene_events.EventTracker()
scene_event_lock = threading.Lock()
fail_streak = {pf: 0 for pf in store.PLATFORMS}
refresh_now = threading.Event()
fetching = {"on": False}


# ---------------------------------------------------------------------------
#  Busca em segundo plano
# ---------------------------------------------------------------------------

def fetch_all():
    fetching["on"] = True
    c = dict(cfg)
    results, daily = {}, []
    for pf, fn in (("steam", fetchers.steam), ("ra", fetchers.retro), ("xbox", fetchers.xbox),
                   ("psn", fetchers.psn), ("sw1", fetchers.switch1), ("mister", fetchers.mister_fetch)):
        t0 = time.time()
        results[pf] = fn(c)
        p = results[pf][0]
        log.info("[%s] %s em %.1f s", pf.upper(), "ok" if p["ok"] else (p["error"] or "não configurado"),
                 time.time() - t0)
    t0 = time.time()
    p2, g2, a2, daily = fetchers.switch2(c)
    results["sw2"] = (p2, g2, a2)
    log.info("[SW2] %s em %.1f s", "ok" if p2["ok"] else (p2["error"] or "não configurado"), time.time() - t0)

    with store.lock:
        old = state
        profiles, games, achs = {}, [], []
        for pf in store.PLATFORMS:
            p, g, a = results[pf]
            failed = p["configured"] and not p["ok"]
            fail_streak[pf] = fail_streak[pf] + 1 if failed else 0
            prev = old["profiles"].get(pf)
            if failed and prev and prev.get("ok"):
                # Falha passageira: mantém o que estava; só avisa depois de 3 seguidas.
                err = p["error"]
                p = dict(prev)
                p["error"] = err if fail_streak[pf] >= 3 else ""
                g = [x for x in old["games"] if x["platform"] == pf]
                a = [x for x in old["achs"] if x["platform"] == pf]
            profiles[pf] = p
            games += g
            achs += a
        games.sort(key=lambda g: -(g.get("last_played") or 0))
        achs.sort(key=lambda a: -(a.get("unlocked") or 0))
        state.update(profiles=profiles, games=games, achs=achs[:120], updated=int(time.time()),
                     version=old.get("version", 0) + 1)
        store.save_json("state.json", state)
    try:
        store.record_history(games, achs, daily)
    except Exception as e:
        log.warning("histórico: %s", e)
    fetching["on"] = False
    events_mod.bump()


def fetch_loop():
    while True:
        try:
            fetch_all()
        except Exception:
            log.exception("erro na busca")
            fetching["on"] = False
        retry = any(0 < n < 3 for n in fail_streak.values())
        wait = 60 if retry else max(2, int(cfg.get("refresh_min", 5))) * 60
        refresh_now.wait(wait)
        refresh_now.clear()


def mister_watch():
    """Quando o MiSTer muda de jogo, atualiza só o perfil dele na hora."""
    while True:
        fetchers.mister_changed.wait()
        fetchers.mister_changed.clear()
        p, g, _ = fetchers.mister_fetch(cfg)
        with store.lock:
            state["profiles"]["mister"] = p
            state["games"] = sorted([x for x in state["games"] if x["platform"] != "mister"] + g,
                                    key=lambda x: -(x.get("last_played") or 0))
            state["version"] = state.get("version", 0) + 1


def sw1_watch():
    """Quando o Switch 1 muda de jogo, atualiza só o perfil dele na hora."""
    while True:
        fetchers.sw1_changed.wait()
        fetchers.sw1_changed.clear()
        p, g, _ = fetchers.switch1(cfg)
        with store.lock:
            state["profiles"]["sw1"] = p
            state["games"] = sorted([x for x in state["games"] if x["platform"] != "sw1"] + g,
                                    key=lambda x: -(x.get("last_played") or 0))
            state["version"] = state.get("version", 0) + 1


# ---------------------------------------------------------------------------
#  Estatísticas
# ---------------------------------------------------------------------------

def stats():
    now = time.time()
    week_ago, month_ago = now - 7 * 86400, now - 30 * 86400
    out = {"platforms": {}, "top_month": [], "days": []}
    with store.lock, store.db() as con:
        for pf in store.PLATFORMS:
            a7 = con.execute("SELECT COUNT(*), COALESCE(SUM(points),0) FROM achievements WHERE platform=? AND unlocked>=?",
                             (pf, week_ago)).fetchone()
            a30 = con.execute("SELECT COUNT(*) FROM achievements WHERE platform=? AND unlocked>=?",
                              (pf, month_ago)).fetchone()[0]
            out["platforms"][pf] = {"achs_7d": a7[0], "points_7d": a7[1], "achs_30d": a30, "min_7d": 0}

        # Minutos jogados: diferença do tempo total de cada jogo entre o início do
        # período e agora (o histórico começa quando o Pi foi instalado).
        per_game = {}
        for since, key in ((week_ago, "min_7d"), (month_ago, None)):
            rows = con.execute("""
                SELECT platform, title, MAX(minutes) - COALESCE(
                    (SELECT minutes FROM playtime p2 WHERE p2.platform=p.platform AND p2.title=p.title AND p2.ts<?
                     ORDER BY ts DESC LIMIT 1), MIN(minutes))
                FROM playtime p WHERE ts>=? GROUP BY platform, title""", (since, since)).fetchall()
            for pf, title, mins in rows:
                mins = max(0, mins or 0)
                if key:
                    out["platforms"][pf]["min_7d"] += mins
                else:
                    per_game[(pf, title)] = per_game.get((pf, title), 0) + mins
        # Switch 2 informa os minutos por dia direto.
        d7 = (datetime.now() - timedelta(days=7)).strftime("%Y-%m-%d")
        d30 = (datetime.now() - timedelta(days=30)).strftime("%Y-%m-%d")
        out["platforms"]["sw2"]["min_7d"] = con.execute(
            "SELECT COALESCE(SUM(minutes),0) FROM daily WHERE platform='sw2' AND day>=?", (d7,)).fetchone()[0]
        for title, mins in con.execute(
                "SELECT title, SUM(minutes) FROM daily WHERE platform='sw2' AND day>=? GROUP BY title", (d30,)):
            per_game[("sw2", title)] = mins
        # Steam também informa as últimas 2 semanas: usa metade se o histórico ainda é curto.
        first = con.execute("SELECT MIN(ts) FROM playtime").fetchone()[0] or now
        if now - first < 6 * 86400:
            steam2w = sum(g.get("play2w_min", 0) for g in state["games"] if g["platform"] == "steam")
            out["platforms"]["steam"]["min_7d"] = max(out["platforms"]["steam"]["min_7d"], steam2w // 2)
        out["history_days"] = int((now - first) // 86400)

        top = sorted(per_game.items(), key=lambda kv: -kv[1])[:5]
        imgs = {(g["platform"], g["title"]): g.get("img", "") for g in state["games"]}
        out["top_month"] = [{"platform": pf, "title": t, "minutes": m, "img": imgs.get((pf, t), "")}
                            for (pf, t), m in top if m > 0]
        # Conquistas por dia (últimos 14 dias)
        for i in range(13, -1, -1):
            day = datetime.now() - timedelta(days=i)
            start = datetime(day.year, day.month, day.day).timestamp()
            n = con.execute("SELECT COUNT(*) FROM achievements WHERE unlocked>=? AND unlocked<?",
                            (start, start + 86400)).fetchone()[0]
            out["days"].append({"day": day.strftime("%d/%m"), "achs": n})
    return out


# ---------------------------------------------------------------------------
#  Rotas
# ---------------------------------------------------------------------------

@app.route("/")
def index():
    return send_from_directory(app.static_folder, "index.html")


tv_casa = {"seen": 0.0, "last_on": None}


@app.route("/api/state")
def api_state():
    if request.remote_addr == cfg.get("tv_host"):
        tv_casa["seen"] = time.time()   # a página /casa na TV está viva
    with store.lock:
        data = dict(state)
        data["fetching"] = fetching["on"]
        data["sw1_online"] = fetchers.sw1["online"]
        data["names"] = store.PLATFORM_NAMES
        data["display"] = cfg["display"]
        data["home"] = tuya.state.get("home", [])
        data["events"] = tuya.state.get("events", [])
        data["weather"] = weather.state
        data["lights_on"] = lights_on()
        data["tarifa"] = cfg.get("tarifa", 0)
        data["pc"] = pc.status(cfg)
        data["temperature_history"] = temperature_history.history(cfg.get("tv_home") or [], tuya.state["devices"])
        data["energy_history"] = energy_history.history(tuya.state["devices"], cfg.get("tarifa", 0))
        data["energy_estimate"] = energy_estimate.service.panel_block()
        data["shutdown"] = shutdown_all.status(cfg)
        return jsonify(data)


@app.get("/tv-preview")
def tv_preview():
    return send_from_directory(app.static_folder, "tv-preview.html")


@app.route("/tv")
def tv_page():
    return send_from_directory(app.static_folder, "tv.html")


@app.route("/casa")
def casa_page():
    return send_from_directory(app.static_folder, "casa.html")


@app.route("/api/display", methods=["GET"])
def api_display_get():
    return jsonify(display=cfg["display"], screens=store.SCREENS, presets=list(store.PRESETS),
                   scenes_config=scenes_doc, targets=display_scenes.TARGETS,
                   layouts=list(display_scenes.LAYOUTS), widgets=list(display_scenes.WIDGETS))


@app.route("/api/display", methods=["POST"])
def api_display_post():
    data = request.get_json(force=True) or {}
    with store.lock:
        d = dict(cfg["display"])
        if data.get("preset") in store.PRESETS:
            d.update(store.PRESETS[data["preset"]], preset=data["preset"])
        for k in ("mode", "fixed", "focus_when_playing", "toasts", "rest_enabled"):
            if k in data:
                d[k] = data[k]
                d["preset"] = ""
        if "rotate" in data:
            d["rotate"] = [s for s in data["rotate"] if s in store.SCREENS] or ["painel"]
            d["preset"] = ""
        for k, lo, hi in (("interval", 8, 600), ("rest_from", 0, 23), ("rest_to", 0, 23), ("rest_idle_hours", 0, 24)):
            if k in data:
                d[k] = max(lo, min(hi, int(data[k])))
        if d["fixed"] not in store.SCREENS:
            d["fixed"] = "painel"
        # Quem acabou de escolher algo quer ver na hora: pausa o descanso por 30 min.
        if d.get("fixed") != "relogio":
            d["rest_snooze_until"] = int(time.time()) + 30 * 60
        cfg["display"] = d
        store.save_config(cfg)
    return jsonify(display=d)


@app.route("/api/display/scenes", methods=["GET"])
def api_display_scenes_get():
    return jsonify(scenes_config=scenes_doc, targets=display_scenes.TARGETS,
                   target_names=display_scenes.TARGET_NAMES,
                   layouts=list(display_scenes.LAYOUTS), layout_names=display_scenes.LAYOUT_NAMES,
                   widgets=list(display_scenes.WIDGETS), grid={"cols": display_scenes.GRID_COLS,
                                                               "rows": display_scenes.GRID_ROWS})


@app.route("/api/display/scenes", methods=["POST"])
def api_display_scenes_post():
    global scenes_doc
    data = request.get_json(force=True) or {}
    ok, errors, normalized = display_scenes.validate(data.get("scenes_config", data))
    if not ok:
        return jsonify(ok=False, errors=errors), 400
    with store.lock:
        scenes_doc = normalized
        display_scenes.save(scenes_doc)
    return jsonify(ok=True, scenes_config=scenes_doc)


@app.route("/api/display/scenes/widgets", methods=["POST"])
def api_display_scenes_widgets():
    """Salvar widgets editados na Guition, com trava de revisão (409)."""
    global scenes_doc
    data = request.get_json(force=True) or {}
    target = data.get("target", "guition")
    with store.lock:
        status, error, updated = display_scenes.update_widgets(
            scenes_doc, target, str(data.get("scene") or ""),
            data.get("widgets"), data.get("base_revision"))
        if status == "conflict":
            return jsonify(ok=False, error=error, revision=scenes_doc["revision"],
                           display=scene_block(target)), 409
        if status != "ok":
            return jsonify(ok=False, error=error), 400
        scenes_doc = updated
        display_scenes.save(scenes_doc)
    return jsonify(ok=True, message="Widgets salvos.", revision=scenes_doc["revision"],
                   display=scene_block(target))


@app.route("/api/display/select", methods=["POST"])
def api_display_select():
    global scenes_doc
    data = request.get_json(force=True) or {}
    target = data.get("target", "guition")
    scene_id = str(data.get("scene") or "")
    source = "manual" if data.get("source", "manual") == "manual" else "rule"
    minutes = max(0, min(1440, int(data.get("manual_minutes") or 0)))
    with store.lock:
        ok, error, scene, updated = display_scenes.select(scenes_doc, target, scene_id,
                                                          source=source, manual_minutes=minutes)
        if not ok:
            return jsonify(ok=False, error=error), 400
        scenes_doc = updated
        display_scenes.save(scenes_doc)
        if target == "hdmi":
            # Mantém o mecanismo HDMI existente coerente com a cena escolhida.
            d = dict(cfg["display"])
            d.update(fixed=scene["layout"], preset="", rest_snooze_until=int(time.time()) + 30 * 60)
            cfg["display"] = d
            store.save_config(cfg)
    try:
        pixel_events.display_mode(scene)
    except Exception:
        log.exception("Pixel Display: modo de exibição")
    return jsonify(ok=True, scene=scene, revision=scenes_doc["revision"],
                   display=scene_block(target))


@app.route("/api/display/mode", methods=["POST"])
def api_display_mode():
    global scenes_doc
    data = request.get_json(force=True) or {}
    with store.lock:
        ok, error, updated = display_scenes.set_mode(scenes_doc, data.get("target", "guition"),
                                                     data.get("mode", "auto"))
        if not ok:
            return jsonify(ok=False, error=error), 400
        scenes_doc = updated
        display_scenes.save(scenes_doc)
    return jsonify(ok=True, revision=scenes_doc["revision"],
                   display=scene_block(data.get("target", "guition")))


def scene_block(target="guition"):
    """Bloco de cenas com a cena efetiva; o evento confirmado só vale para a
    Guition (o HDMI não tem as telas Gaming/Cinema)."""
    event = scene_event_tracker.current if target == "guition" else None
    return display_scenes.panel_block(scenes_doc, target, event=event)


def lights_on():
    """O que está aceso agora: as duas fitas do setup e luzes/tomadas Tuya ligadas."""
    out = []
    c, w = lights.state["cob"], lights.state["ws"]
    if c["ok"] and c["on"]:
        out.append({"name": "Mesa · consoles", "rgb": "255,170,90", "bri": c["bri"]})
    if w["ok"] and w["on"]:
        out.append({"name": "Mesa · PC", "rgb": ",".join(map(str, w["rgb"])), "bri": w["bri"]})
    ceiling = lights.state["ceiling"]
    if ceiling.get("configured") and ceiling["ok"] and ceiling["on"]:
        out.append({"name": "LED do teto", "rgb": "255,224,160", "bri": ceiling["bri"]})
    for d in tuya.state.get("devices", []):
        if d.get("kind") == "switch" and d.get("gangs") and d["online"]:    # um item por botão aceso do interruptor
            out += [{"name": g["name"], "rgb": "255,200,120", "bri": None} for g in d["gangs"] if g["on"]]
            continue
        if d.get("kind") == "switch" and not d.get("meter") and d["online"] and d["on"]:   # tomadas ficam no cartão Energia
            out.append({"name": d["name"], "rgb": "255,200,120" if d["light"] else "", "bri": d.get("bri")})
    return out


def weather_loop():
    while True:
        weather.refresh(cfg.get("city"))
        time.sleep(1800)


def party_loop():
    """Mantém o resumo do PartyLight atualizado sem abrir conexão BLE."""
    while True:
        lights.party_refresh(cfg)
        time.sleep(3)


def lights_out():
    return {"state": lights.state, "ws_list": lights.ws_list(),
            "lights_list": lights.panel_list(),
            "partylight": lights.state.get("partylight"),
            "auto": {k: cfg["lights"][k] for k in ("auto_play", "play_scene", "auto_off")},
            "colors": lights.COLORS, "scenes": list(lights.SCENES), "rest_from": cfg["display"]["rest_from"],
            "tuya": tuya.state, "remotes": tuya.remotes_status(cfg),
            "tv_home": cfg.get("tv_home") or [], "pc": pc.status(cfg), "tv": tv.status(),
            "adaptive": adaptive_lights.service.snapshot(lights.panel_list())}


@app.route("/api/lights", methods=["GET"])
def api_lights_get():
    return jsonify(lights_out())


@app.route("/api/lights/adaptive", methods=["GET"])
def api_lights_adaptive_get():
    return jsonify(adaptive_lights.service.snapshot(lights.panel_list()))


@app.route("/api/lights/adaptive", methods=["POST"])
def api_lights_adaptive_post():
    data = request.get_json(silent=True)
    if not isinstance(data, dict):
        return jsonify(ok=False, message="Pedido inválido."), 400
    try:
        if data.get("action") == "pause":
            adaptive_lights.service.pause(data.get("minutes"))
            message = "Luz adaptativa pausada."
        elif data.get("action") == "resume":
            adaptive_lights.service.resume()
            message = "Luz adaptativa retomada."
        elif isinstance(data.get("config"), dict):
            adaptive_lights.service.update_config(data["config"])
            message = "Luz adaptativa salva."
        else:
            return jsonify(ok=False, message="Informe config ou ação pause/resume."), 400
    except ValueError as e:
        return jsonify(ok=False, message=str(e)), 400
    return jsonify(ok=True, message=message,
                   **adaptive_lights.service.snapshot(lights.panel_list()))


def adaptive_command(light_id, settings):
    """Envio real do adaptativo (só chamado quando ativo, fora de observação).

    Reusa as filas coalescidas existentes; nunca liga/apaga, só brilho/cor."""
    if light_id in ("cob", "ceiling"):
        lights.submit_magic(light_id, {"bri": settings["bri"]})
    elif light_id == "partylight":
        lights.party(cfg=cfg, bri=settings.get("bri"),
                     color=settings.get("color"))
    else:
        lights.submit_ws(settings, dev=light_id)


def adaptive_lights_loop():
    """Passo leve a cada 5 minutos; desligado/observação não envia nada."""
    while True:
        try:
            adaptive_lights.service.tick(lights.panel_list(), adaptive_command)
        except Exception:
            log.exception("luz adaptativa")
        time.sleep(300)


@app.route("/api/shutdown", methods=["GET"])
def api_shutdown_get():
    return jsonify(shutdown_all.status(cfg))


@app.route("/api/shutdown/jobs", methods=["POST"])
def api_shutdown_start():
    data = request.get_json(silent=True)
    if (not isinstance(data, dict) or (set(data) - {"intent"}) not in ({"confirmed"}, {"confirmed", "targets"}, {"confirmed", "scene"})
            or data.get("confirmed") is not True):
        return jsonify(ok=False, message="Confirme o desligamento dos aparelhos."), 400
    if "intent" in data and data["intent"] not in ("on", "off"):
        return jsonify(ok=False, message="Escolha Ligar ou Desligar."), 400
    if data.get("intent") == "on" and "scene" not in data and "targets" not in data:
        return jsonify(ok=False, message="Escolha a cena ou os aparelhos para ligar."), 400
    options = {"intent": data["intent"]} if "intent" in data else {}
    if "targets" in data:
        if not isinstance(data["targets"], list) or not data["targets"] or len(data["targets"]) > 100 or any(not isinstance(key, str) for key in data["targets"]):
            return jsonify(ok=False, message="Selecione os aparelhos antes de confirmar."), 400
        return jsonify(shutdown_all.start(cfg, targets=data["targets"], **options))
    if "scene" in data:
        if not isinstance(data["scene"], str) or not data["scene"]:
            return jsonify(ok=False, message="Escolha um grupo de desligamento."), 400
        return jsonify(shutdown_all.start(cfg, scene=data["scene"], **options))
    return jsonify(shutdown_all.start(cfg, **options))


@app.route("/api/shutdown/jobs/<job_id>", methods=["GET"])
def api_shutdown_job(job_id):
    return jsonify(shutdown_all.job_status(job_id, cfg))


@app.route("/api/shutdown/cancel-pc", methods=["POST"])
def api_shutdown_cancel_pc():
    data = request.get_json(silent=True)
    if not isinstance(data, dict) or set(data) != {"job_id"} or not isinstance(data["job_id"], str):
        return jsonify(ok=False, message="Operação inválida."), 400
    return jsonify(shutdown_all.cancel_pc(cfg, data["job_id"]))


@app.route("/api/lights", methods=["POST"])
def api_lights_post():
    data = request.get_json(force=True) or {}
    # Controles têm uma ação própria: nunca caem na aplicação das fitas/cenas.
    if "remote" in data:
        result = tuya.remote_command(cfg, data["remote"])
        return jsonify({**lights_out(), "remote_result": result})
    if data.get("remote_refresh"):
        tuya.refresh(cfg, force=True)
        remotes = tuya.refresh_remotes(cfg, force=True)
        return jsonify({**lights_out(), "remote_result": {
            "ok": remotes["ok"], "message": remotes["err"] or remotes["message"] or "Controles atualizados."}})
    changed = False
    with store.lock:
        L = cfg["lights"]
        for k in ("auto_play", "auto_off"):
            if k in data:
                L[k], changed = bool(data[k]), True
        if data.get("tv_home_toggle"):
            ids, i = list(cfg.get("tv_home") or []), data["tv_home_toggle"]
            cfg["tv_home"], changed = ([x for x in ids if x != i] if i in ids else ids + [i]), True
        if data.get("play_scene") in lights.SCENES:
            L["play_scene"], changed = data["play_scene"], True
        if changed:
            store.save_config(cfg)
    if data.get("gang_names"):
        try:
            msg = tuya.rename_gangs(cfg, data["gang_names"].get("id", ""), data["gang_names"].get("names"))
            return jsonify({**lights_out(), "message": msg, "ok": True})
        except Exception as e:
            return jsonify({**lights_out(), "message": str(e), "ok": False})
    message = "Pedido recebido pelo GameHub."
    accepted = confirmed = None
    # Comando manual numa luz do setup pausa o adaptativo nela (cenas
    # Jogar/Filme/Noite pausam tudo via lights.on_scene). Ajustes de
    # configuração/automático não pausam.
    if any(k in data for k in ("on", "bri", "color")) and not data.get("tuya"):
        dev = data.get("dev", "all")
        if dev == "all":
            adaptive_lights.service.note_manual(None)
        elif dev == "ws":
            adaptive_lights.service.note_manual([data.get("ws_id") or "ws"])
        elif dev in ("cob", "ceiling", "partylight"):
            adaptive_lights.service.note_manual([dev])
    if data.get("tv_home_toggle"):
        tuya.home(cfg, cfg["tv_home"])
    elif data.get("tuya"):
        tuya.command(cfg, data["tuya"], data.get("on"), data.get("bri"), code=data.get("code"))
    elif data.get("tuya_refresh"):
        tuya.refresh(cfg, force=True)
        tuya.refresh_remotes(cfg)
    elif data.get("scene"):
        # Cena responde "aceito" na hora; a confirmação vem no estado
        # (pending/stale até cada luz ler de volta), sem segurar a rota no BLE.
        result = lights.scene_async(data["scene"])
        if result is None:
            return jsonify({**lights_out(), "ok": False, "accepted": False,
                            "confirmed": False, "message": "Cena desconhecida."})
        accepted, confirmed = result["accepted"], result["confirmed"]
    else:
        pick = lambda keys: {k: data[k] for k in keys if k in data} or None
        dev = data.get("dev", "all")
        if dev in ("cob", "ceiling") and ("on" in data or "bri" in data):
            # Rede local responde rápido: mantém a confirmação síncrona.
            lights.note_command()
            status = getattr(lights, dev)(**pick(("on", "bri")))
            confirmed = bool(status.get("ok") and not status.get("stale")
                             and all(status.get(key) == data[key]
                                     for key in ("on", "bri") if key in data))
            return jsonify({**lights_out(), "ok": confirmed, "accepted": True,
                            "confirmed": confirmed,
                            "message": "Confirmado pelo controlador." if confirmed else "Sem confirmação do controlador."})
        if dev == "partylight":
            message = "Pedido recebido. Veja o retorno das barras no grupo."
            lights.note_command()
            lights.party(cfg=cfg, **(pick(("on", "bri", "color", "pattern", "speed",
                                          "rear", "sound", "auracast", "refresh")) or {}))
            accepted, confirmed = True, False
        else:
            if dev == "all" and "on" in data:
                pc.queue(pc.rgb_cmd(on=data["on"]))
            result = lights.apply_async(
                pick(("on", "bri")) if dev in ("all", "cob") else None,
                pick(("on", "bri", "color")) if dev in ("all", "ws") else None,
                pick(("on", "bri")) if dev in ("all", "ceiling") else None,
                ws_dev=data.get("ws_id"),
                party_set=pick(("on", "bri", "color", "pattern")) if dev == "all" else None)
            accepted, confirmed = result["accepted"], result["confirmed"]
    out = {**lights_out(), "message": message}
    if accepted is not None:
        out.update(ok=bool(accepted), accepted=bool(accepted), confirmed=bool(confirmed))
    return jsonify(out)


# ---------------------------------------------------------------------------
#  Painel secundário (Guition 10"): só o que ele mostra, em JSON pequeno.
#  Imagens já vêm como caminho do /img em JPEG no tamanho certo.
# ---------------------------------------------------------------------------

def panel_img(url, w):
    from urllib.parse import quote
    return f"/img?fmt=jpg&w={w}&u={quote(url, safe='')}" if url else ""


# Minigráficos da Home: série intradiária real, cache curto e sem consulta à nuvem.
_charts_lock = threading.Lock()
_charts_cache = {"at": 0.0, "key": None, "value": None}
CHARTS_TTL = 60


def home_charts(ids, devices, now=None):
    """Séries de 24 h dos sensores e curva do dia das tomadas.

    Lê só o SQLite local. Cache de 60 s por conjunto de sensores; payload limitado
    a 48 pontos por série. Campo ausente no painel antigo continua funcionando."""
    moment = time.time() if now is None else now
    key = (tuple(ids), tuple(sorted(d.get("id", "") for d in devices if d.get("meter"))))
    with _charts_lock:
        cached = _charts_cache["value"]
        if now is None and cached and _charts_cache["key"] == key and moment - _charts_cache["at"] < CHARTS_TTL:
            return cached
    temperatures = temperature_history.intraday(ids, moment)
    energy = energy_history.intraday(devices, moment)
    value = {"version": 1, "at": int(moment), "timezone": "America/Sao_Paulo",
             "temperatures": temperatures, "energy_today": energy}
    with _charts_lock:
        _charts_cache.update({"at": moment, "key": key, "value": value})
    return value


@app.route("/api/panel")
def api_panel():
    if request.headers.get("X-GameHub-Panel") == "guition":
        guition_ota.service.set_learned_host(request.remote_addr)
    with store.lock:
        P, games = state.get("profiles", {}), state.get("games", [])
        playing = [{"pf": pf, "name": store.PLATFORM_NAMES.get(pf, pf), "title": p["now_playing"],
                    "sub": p.get("presence") or "", "img": panel_img(p.get("now_img"), 320)}
                   for pf, p in P.items() if p.get("ok") and p.get("now_playing")]
        recent = [{"pf": g["platform"], "title": g["title"], "last": g.get("last_played") or 0,
                   "min": g.get("play_min") or 0, "img": panel_img(g.get("img"), 200)} for g in games[:6]]
    W = weather.state
    tuya_sw = []
    for d in tuya.state.get("devices", []):
        if d.get("kind") != "switch" or not d["online"] or d.get("meter"):
            continue
        if d.get("gangs"):
            tuya_sw += [{"id": d["id"], "code": g["code"], "name": g["name"], "on": bool(g["on"]), "light": True}
                        for g in d["gangs"]]
        else:
            tuya_sw.append({"id": d["id"], "code": "", "name": d["name"], "on": bool(d["on"]), "light": d["light"]})
    tuya_sw = tuya_sw[:8]
    cob, ws = lights.state["cob"], lights.state["ws"]
    party = lights.state.get("partylight") or {}
    power_results = party.get("power_results") or []
    party_panel = {k: party.get(k) for k in ("configured", "ok", "on", "bri", "rgb", "pattern", "busy", "err",
                                             "speed", "rear", "sound", "auracast", "verified")}
    party_panel.update(controls_version=2, detected=len(party.get("devices") or []),
                       power_total=sum(not r.get("missing") for r in power_results),
                       power_ok=sum(bool(r.get("ok")) for r in power_results),
                       power_missing=sum(r.get("missing", 0) for r in power_results))
    pc_status, tv_status, consoles_status = pc.status(cfg), tv.status(), consoles.status()
    # Gatilho de cena (jogar/filme) só com sinais já coletados acima; a
    # histerese evita trocar a cena da Guition a cada oscilação de estado.
    raw_event = scene_events.detect({
        "playing": bool(playing),
        "console_on": any(item.get("power") == "on" for item in consoles_status.values()),
        "tv_on": tv_status.get("on") is True,
        "tv_app": tv_status.get("app", ""), "tv_app_name": tv_status.get("app_name", ""),
    })
    with scene_event_lock:
        scene_event = scene_event_tracker.update(raw_event, time.time())
    return jsonify({
        "t": int(time.time()),
        "system": system_control.status(),
        "camera": camera.settings(cfg),
        "temperature_history": temperature_history.history(cfg.get("tv_home") or [], tuya.state["devices"]),
        "energy_history": energy_history.history(tuya.state["devices"], cfg.get("tarifa", 0)),
        "weather": {"ok": W.get("ok"), "at": W.get("at", 0), "city": W.get("city", ""), "now": W.get("now"),
                    "days": [{k: d[k] for k in ("date", "text", "max", "min", "rain")} for d in W.get("days", [])[:3]]},
        "home": tuya.state.get("home", []),
        "home_status": {"ok": bool(tuya.state.get("ok")), "at": tuya.state.get("at", 0)},
        "home_charts": home_charts(cfg.get("tv_home") or [], tuya.state["devices"]),
        "events": tuya.state.get("events", [])[:6],
        "lights": {"cob": {k: cob.get(k) for k in ("ok", "on", "bri")},
                   "ceiling": {k: lights.state["ceiling"].get(k) for k in ("configured", "ok", "on", "bri")},
                   "ws": {k: ws.get(k) for k in ("ok", "on", "bri", "rgb")},
                   "partylight": party_panel,
                   "list": lights.panel_list() if hasattr(lights, "panel_list") else []},
        "colors": lights.COLORS, "scenes": list(lights.SCENES),
        "tuya": tuya_sw, "on_now": lights_on(), "tarifa": cfg.get("tarifa", 0),
        "pc": pc_status, "tv": tv_status, "playing": playing, "recent": recent,
        "console_controls_version": 1,
        "shutdown_controls_version": 1,
        "shutdown": shutdown_all.status(cfg),
        "consoles": {key: {"at": int(item.get("at") or 0), **{field: value for field, value in item.items()
                           if field in ("name", "power", "available", "can_wake", "can_sleep", "paired", "authenticated", "err", "busy")}}
                     for key, item in consoles_status.items()},
        "remotes": [{"hub": d["hub_id"], "id": d["id"], "name": d["name"], "online": d["online"],
                     "keys": [{"id": k["id"], "name": k["name"].strip()} for k in d["keys"]]}
                    for d in tuya.remotes_status(cfg).get("devices", [])],
        "preset": (cfg.get("display") or {}).get("preset", ""),
        "display_scenes": display_scenes.panel_block(scenes_doc, "guition", event=scene_event),
        "football": football.panel_block(),
        "energy_estimate": energy_estimate.service.panel_block(),
        "adaptive_lights": adaptive_lights.service.panel_block(
            lights.panel_list() if hasattr(lights, "panel_list") else []),
    })


@app.route("/api/report")
def api_report():
    return jsonify(home_report.build(tuya.state["devices"], cfg.get("tarifa", 0),
                                     cfg.get("tv_home") or []))


@app.route("/api/energy")
def api_energy():
    return jsonify(energy_history.history(tuya.state["devices"], cfg.get("tarifa", 0)))


def energy_states():
    """Estados confiáveis para a estimativa, só do que o app já coleta.

    Sem leitura (luz sem resposta, TV desconectada, console desconhecido,
    PC offline que pode estar suspenso) o estado vai como não confiável e
    não integra consumo. Portões/fechaduras nunca entram (somente leitura
    e fora da estimativa). Retorna (estados, ids das tomadas com medição,
    jogando)."""
    with store.lock:
        playing = any(p.get("now_playing") for p in state.get("profiles", {}).values())
    states = {}
    for item in lights.panel_list():
        states[item["id"]] = {"name": item["name"], "kind": item["kind"],
                              "on": bool(item["on"]) if item["ok"] else None,
                              "reliable": bool(item["ok"]), "bri": item.get("bri")}
    for d in tuya.state.get("devices", []):
        if d.get("kind") != "switch" or d.get("meter"):
            continue
        kind = "tuya_light" if d.get("light") else "tuya_switch"
        if d.get("gangs"):
            for g in d["gangs"]:
                states[f"tuya:{d['id']}:{g['code']}"] = {
                    "name": g["name"], "kind": "tuya_light",
                    "on": bool(g["on"]) if d.get("online") else None,
                    "reliable": bool(d.get("online")), "bri": None}
        else:
            states[f"tuya:{d['id']}"] = {
                "name": d["name"], "kind": kind,
                "on": bool(d["on"]) if d.get("online") and d.get("on") is not None else None,
                "reliable": bool(d.get("online") and d.get("on") is not None),
                "bri": d.get("bri")}
    pc_st = pc.status(cfg)
    states["pc"] = {"name": "PC", "kind": "pc",
                    "on": True if pc_st.get("online") else None,
                    "reliable": bool(pc_st.get("online")), "gaming": playing}
    tv_st = tv.status()
    tv_known = bool(tv_st.get("connected") and tv_st.get("on") is not None)
    states["tv"] = {"name": tv_st.get("name") or "TV", "kind": "tv",
                    "on": bool(tv_st.get("on")) if tv_known else None,
                    "reliable": tv_known,
                    "standby": bool(tv_known and not tv_st.get("on")),
                    "gaming": playing}
    for key, item in consoles.status().items():
        power = item.get("power")
        states[f"console:{key}"] = {
            "name": item.get("name") or key, "kind": "console",
            "on": True if power == "on" else False if power in ("standby", "off") else None,
            "reliable": power in ("on", "standby", "off"),
            "standby": power == "standby", "gaming": power == "on"}
    measured_ids = {d["id"] for d in tuya.state.get("devices", [])
                    if d.get("meter") and d.get("id")}
    return states, measured_ids, playing


def energy_estimate_snapshot():
    states, measured_ids, _ = energy_states()
    tarifa = cfg.get("tarifa", 0)
    measured = energy_history.period_totals(tuya.state["devices"], tarifa)
    return energy_estimate.service.snapshot(states, measured_ids, measured, tarifa)


@app.route("/api/energy/estimate", methods=["GET"])
def api_energy_estimate():
    return jsonify(energy_estimate_snapshot())


@app.route("/api/energy/profiles", methods=["POST"])
def api_energy_profiles():
    try:
        energy_estimate.service.update_profiles(request.get_json(silent=True))
    except ValueError as e:
        return jsonify(ok=False, message=str(e)), 400
    return jsonify(ok=True, message="Perfis de estimativa salvos.",
                   **energy_estimate_snapshot())


def energy_estimate_loop():
    """Amostra leve a cada minuto; só lê estados já coletados, sem comandar
    nem consultar nuvem/BLE por conta própria."""
    while True:
        try:
            states, measured_ids, playing = energy_states()
            energy_estimate.service.sample(states, measured_ids, playing)
        except Exception:
            log.exception("estimativa de energia")
        time.sleep(60)


@app.route("/api/tv", methods=["GET"])
def api_tv_get():
    return jsonify(tv.status())


@app.route("/api/tv", methods=["POST"])
def api_tv_post():
    data = request.get_json(force=True) or {}
    if data.get("action") == "gamehub":
        data = {"action":"gamehub", "url":f"http://{_local_ip(cfg.get('tv_host'))}:8080/tv-preview"}
    if data.get("action") == "casa" and not data.get("url"):
        data["url"] = f"http://{request.host}/casa"
    try:
        return jsonify(ok=True, message=tv.command(data.get("action", ""), data), tv=tv.status())
    except Exception as e:
        return jsonify(ok=False, message=str(e), tv=tv.status())


@app.route("/api/pc", methods=["GET"])
def api_pc_get():
    return jsonify(pc.status(cfg))


@app.route("/api/consoles", methods=["GET"])
def api_consoles_get():
    return jsonify(consoles.status())


@app.route("/api/consoles", methods=["POST"])
def api_consoles_post():
    data = request.get_json(silent=True)
    if not isinstance(data, dict):
        return jsonify(ok=False, message="Pedido inválido."), 400
    if data.get("action") == "auth_start" and data.get("console") == "xbox":
        return jsonify(ok=True, **consoles.begin_auth())
    result = consoles.command(data.get("console"), data.get("action"), data)
    return jsonify(**result, consoles=consoles.status())


@app.route("/api/consoles/jobs", methods=["POST"])
def api_console_job_start():
    data = request.get_json(silent=True)
    if not isinstance(data, dict) or set(data) != {"console", "action"}:
        return jsonify(ok=False, message="Informe somente o console e a ação."), 400
    result = consoles.start_job(data.get("console"), data.get("action"))
    return jsonify(result)


@app.route("/api/consoles/jobs/<job_id>", methods=["GET"])
def api_console_job_status(job_id):
    return jsonify(consoles.job_status(job_id))


@app.route("/api/system/hdmi", methods=["GET", "POST"])
def api_system_hdmi():
    target = None
    if request.method == "POST":
        data = request.get_json(silent=True)
        if not isinstance(data, dict) or not isinstance(data.get("on"), bool):
            return jsonify(ok=False, message="Informe ligar ou desligar o HDMI."), 400
        target = data["on"]
    try:
        on = hdmi.control(target)
    except (OSError, ValueError, subprocess.SubprocessError):
        return jsonify(ok=False, message="HDMI indisponível. Confira o monitor e o painel do Pi."), 503
    if target is not None and target != on:
        return jsonify(ok=False, on=on, message="O Pi não confirmou a alteração."), 409
    response = jsonify(ok=True, on=on)
    response.headers["Cache-Control"] = "no-store"
    return response


@app.get("/api/system/bluetooth")
def api_system_bluetooth():
    report=ble_radio.diagnostics()
    report.update(ble_host.host_status())
    report["jbl"]=partylight.status()
    report["strips"]=[{"id":d["id"],"name":d["name"]} for d in lights._ws_devices()]
    report["pixel"]={"configured":bool(pixel_display.display.cfg["address"]),"status":pixel_display.display.report}
    return jsonify(report)


@app.get("/api/system/health")
def api_system_health():
    integrations = [{"platform": pf, "ok": bool(p.get("ok")), "error": p.get("error") or "",
                     "configured": bool(p.get("configured"))}
                    for pf, p in state.get("profiles", {}).items()]
    health = server_health.collect(integrations, backup_mod.status())
    ble_radio.observe_power(health.get("power_flags"))
    response = jsonify({"server_version": "2.7.0", "bluetooth_version": "2.0",
                        **system_control.status(),
                        **health,
                        "command_token_enabled": command_token.enabled(),
                        "events_version": events_mod.version(),
                        "lights_telemetry": lights.telemetry()})
    response.headers["Cache-Control"] = "no-store"
    return response


@app.route("/api/system/reboot", methods=["POST"])
def api_system_reboot():
    data=request.get_json(silent=True)
    job=shutdown_all.status(cfg).get("job")
    busy=bool(job and (not job.get("done") or job.get("can_cancel_pc")))
    try:
        return jsonify(ok=True,message=system_control.request_reboot(data,busy))
    except ValueError as e:
        return jsonify(ok=False,message=str(e)),400
    except RuntimeError as e:
        return jsonify(ok=False,message=str(e)),409


@app.route("/api/system/guition-ota", methods=["GET"])
def api_guition_ota_get():
    return jsonify(guition_ota.service.status(cfg))


@app.route("/api/system/guition-ota", methods=["POST"])
def api_guition_ota_post():
    """OTA pelo navegador: token SEMPRE exigido aqui, mesmo com a exigência
    global desligada (a checagem é do guition_ota, não do command_token)."""
    upload = request.files.get("firmware")
    if upload is None:
        return jsonify(ok=False, message="Escolha o arquivo .bin do firmware."), 400
    data = upload.read(guition_ota.service.max_bytes + 1)
    try:
        job = guition_ota.service.start(
            data, upload.filename, request.headers.get("X-GameHub-Token", ""),
            cfg=cfg, md5_expected=request.form.get("md5", ""))
    except guition_ota.OtaError as e:
        return jsonify(ok=False, message=e.message), e.status
    return jsonify(ok=True, message="Envio OTA iniciado.", job=job), 202


@app.route("/api/pc", methods=["POST"])
def api_pc_post():
    data = request.get_json(force=True) or {}
    action = data.get("action", "")
    try:
        msg = pc.command(action, cfg, colors=lights.COLORS,
                         **{k: data[k] for k in ("on", "color", "bri") if k in data})
        return jsonify(ok=True, message=msg, pc=pc.status(cfg))
    except Exception as e:
        return jsonify(ok=False, message=str(e), pc=pc.status(cfg))


@app.route("/api/pc/hello", methods=["POST"])
def api_pc_hello():
    """O app do Windows chama isto a cada poucos segundos."""
    cmds = pc.hello(request.get_json(force=True) or {}, cfg)
    if pc.state.pop("mac_changed", False):
        with store.lock:
            store.save_config(cfg)
    return jsonify(commands=cmds, command=cmds[0] if cmds else None)


@app.route("/api/pc/monitors", methods=["POST"])
def api_pc_monitors():
    job=shutdown_all.status(cfg).get("job")
    if job and (not job.get("done") or job.get("can_cancel_pc")):
        return jsonify(ok=False,message="Aguarde a operação de energia em andamento."),409
    try:
        message=pc.monitor_command(request.get_json(silent=True))
        return jsonify(ok=True,message=message,pc=pc.status(cfg))
    except ValueError as e:
        return jsonify(ok=False,message=str(e)),400
    except RuntimeError as e:
        return jsonify(ok=False,message=str(e)),409


@app.route("/api/stats")
def api_stats():
    return jsonify(stats())


@app.route("/api/temperatures", methods=["GET"])
def api_temperatures():
    return jsonify(temperature_history.history(cfg.get("tv_home") or [], tuya.state["devices"]))


@app.route("/api/refresh", methods=["POST"])
def api_refresh():
    refresh_now.set()
    return jsonify(ok=True)


@app.route("/api/camera", methods=["GET"])
def api_camera_get():
    return jsonify(camera.status(cfg))


@app.route("/api/camera/config", methods=["POST"])
def api_camera_config():
    try:
        return jsonify(ok=True, settings=camera.configure(cfg, request.get_json(silent=True)))
    except ValueError as error:
        return jsonify(ok=False, message=str(error)), 400


@app.get("/api/camera/<int:channel>/live.mp4")
def api_camera_live(channel):
    from itertools import chain
    from flask import Response
    try:
        stream = camera.live_video(cfg, channel)
        first = next(stream)
    except (camera.CameraError, StopIteration) as exc:
        return jsonify(ok=False, message=str(exc) or "Vídeo indisponível."), 503
    response = Response(chain((first,), stream), mimetype="video/mp4",
                        headers={"Cache-Control":"no-store", "X-Accel-Buffering":"no"})
    response.call_on_close(stream.close)
    return response


@app.route("/api/camera/mosaic.jpg", methods=["GET"])
def api_camera_mosaic():
    try:
        at, image, busy, refresh_in, failed = camera.mosaic_snapshot(cfg)
        result = send_file(io.BytesIO(image), mimetype="image/jpeg", max_age=0)
        result.headers["Cache-Control"] = "no-store"
        result.headers["X-Snapshot-At"] = str(at)
        result.headers["X-Camera-Refreshing"] = "1" if busy else "0"
        result.headers["X-Camera-Refresh-In"] = str(refresh_in)
        result.headers["X-Camera-Failed"] = str(failed)
        return result
    except camera.CameraPending as error:
        result = jsonify(ok=False, loading=True, message=str(error))
        result.headers["X-Camera-Refreshing"] = "1"
        result.headers["X-Camera-Refresh-In"] = "2"
        return result, 503
    except camera.CameraError as error:
        return jsonify(ok=False, message=str(error)), 503


@app.route("/api/camera/<int:channel>.jpg", methods=["GET"])
def api_camera_snapshot(channel):
    try:
        at, image = camera.snapshot(channel, cfg)
        result = send_file(io.BytesIO(image), mimetype="image/jpeg", max_age=0)
        result.headers["Cache-Control"] = "no-store"
        result.headers["X-Snapshot-At"] = str(at)
        return result
    except camera.CameraError as error:
        return jsonify(ok=False, message=str(error)), 503


@app.route("/api/network", methods=["GET"])
def api_network_get():
    return jsonify(network_monitor.status(cfg))


@app.route("/api/network/config", methods=["GET", "POST"])
def api_network_config():
    if request.method == "GET":
        return jsonify(network_monitor.settings(cfg))
    try:
        settings = network_monitor.configure(cfg, request.get_json(silent=True))
        return jsonify(ok=True, settings=settings)
    except ValueError as error:
        return jsonify(ok=False, message=str(error)), 400


@app.route("/api/config", methods=["GET"])
def api_config_get():
    out = {}
    for k, v in cfg.items():
        out[k] = bool(v) if k in store.SECRET_FIELDS else v
    return jsonify(out)


@app.route("/api/config", methods=["POST"])
def api_config_post():
    data = request.get_json(force=True) or {}
    msg = ""
    with store.lock:
        for k in ("steam_key", "steam_id", "ra_user", "ra_key", "xbl_key", "sw1_ip", "mister_ip", "tuya_id", "tuya_secret", "city"):
            v = (data.get(k) or "").strip()
            if v or k not in store.SECRET_FIELDS:
                if k in data:
                    cfg[k] = v
        npsso = (data.get("psn_npsso") or "").strip()
        if npsso:
            import re
            m = re.search(r'"npsso"\s*:\s*"([^"]+)"', npsso)
            cfg["psn_npsso"] = m.group(1) if m else npsso
        link = (data.get("nx_link") or "").strip()
        if link:
            tok, err = fetchers.nx_finish_login(link)
            if tok:
                cfg["nx_session"] = tok
            msg = err
        if data.get("tuya_region") in tuya.REGIONS:
            cfg["tuya_region"] = data["tuya_region"]
        if "tarifa" in data:
            try:
                cfg["tarifa"] = max(0.0, float(str(data["tarifa"]).replace(",", ".") or 0))
            except ValueError:
                pass
        if data.get("refresh_min"):
            cfg["refresh_min"] = max(2, int(data["refresh_min"]))
        store.save_config(cfg)
    refresh_now.set()
    threading.Thread(target=tuya.refresh, args=(cfg,), daemon=True).start()
    threading.Thread(target=weather.refresh, args=(cfg.get("city"),), daemon=True).start()
    return jsonify(ok=not msg, message=msg or "Salvo! Os dados vão atualizar em instantes.")


# ---------------------------------------------------------------------------
#  Imagens: cópia reduzida guardada no cartão (o Pi 3B sofre com imagens
#  enormes, como os ícones do Xbox). Só busca em servidores das plataformas.
# ---------------------------------------------------------------------------

IMG_DIR = os.path.join(store.DATA_DIR, "img")
IMG_HOSTS = ("steamstatic.com", "steampowered.com", "retroachievements.org", "xboxlive.com",
             "s-microsoft.com", "playstation.com", "playstation.net", "nintendo.net", "tinfoil.media",
             "storage.googleapis.com", "akamaihd.net", "libretro.com")
_img_locks = {}


@app.route("/img")
def img_proxy():
    url = request.args.get("u", "")
    w = max(32, min(1600, int(request.args.get("w", "480") or 480)))
    force_jpg = request.args.get("fmt") == "jpg"     # painel Guition: sempre JPEG comum
    host = (urlparse(url).hostname or "").lower()
    if urlparse(url).scheme not in ("http", "https") or not any(host == h or host.endswith("." + h) for h in IMG_HOSTS):
        abort(404)
    os.makedirs(IMG_DIR, exist_ok=True)
    key = hashlib.sha1(f"{w}|{url}{'|jpg' if force_jpg else ''}".encode()).hexdigest()
    for ext, mime in ((".jpg", "image/jpeg"), (".png", "image/png")):
        path = os.path.join(IMG_DIR, key + ext)
        if os.path.exists(path):
            return send_file(path, mimetype=mime, max_age=7 * 86400)
    lk = _img_locks.setdefault(key, threading.Lock())
    with lk:
        try:
            r = fetchers.http.get(url, timeout=20, stream=True)
            if r.status_code != 200:
                abort(404)
            data = r.raw.read(15 * 1024 * 1024 + 1, decode_content=True)
            if len(data) > 15 * 1024 * 1024:
                abort(404)
            im = Image.open(io.BytesIO(data))
            im.draft("RGB", (w, w))                 # JPEG grande: decodifica já reduzido
            im.thumbnail((w, w), Image.LANCZOS)
            alpha = im.mode in ("RGBA", "LA", "P") and "transparency" in im.info or im.mode in ("RGBA", "LA")
            out = io.BytesIO()
            if alpha and force_jpg:                 # transparência vira o fundo escuro dos cartões
                bg = Image.new("RGB", im.size, (24, 29, 39))
                bg.paste(im.convert("RGBA"), mask=im.convert("RGBA").split()[3])
                im, alpha = bg, False
            if alpha:
                im.convert("RGBA").save(out, "PNG", optimize=True)
                ext, mime = ".png", "image/png"
            else:
                im.convert("RGB").save(out, "JPEG", quality=85, optimize=True)
                ext, mime = ".jpg", "image/jpeg"
            path = os.path.join(IMG_DIR, key + ext)
            with open(path + ".tmp", "wb") as f:
                f.write(out.getvalue())
            os.replace(path + ".tmp", path)
            return send_file(path, mimetype=mime, max_age=7 * 86400)
        except Exception as e:
            if getattr(e, "code", None) == 404:
                raise
            log.warning("imagem %s: %s", host, e)
            abort(404)
        finally:
            _img_locks.pop(key, None)


@app.route("/nintendo")
def nintendo_login():
    return redirect(fetchers.nx_login_url())


def tuya_loop():
    while True:
        tuya.refresh(cfg)
        if tuya.state["ok"]:
            tuya.refresh_remotes(cfg)
            tuya.home(cfg, cfg.get("tv_home") or [])
        time.sleep(tuya.STATUS_INTERVAL)


def temperature_import_loop():
    """A importação diária da nuvem faz até três chamadas por sensor. Fica fora do
    laço da Tuya para não atrasar a atualização da Casa."""
    while True:
        try:
            if tuya.state["ok"] and tuya.state["devices"] and time.time() >= tuya.cloud_retry_at(cfg):
                temperature_history.import_if_due(cfg, tuya.state["devices"], tuya._call)
        except Exception:
            log.exception("Não foi possível completar a importação de temperaturas.")
        time.sleep(300)


def _local_ip(host):
    """IP do Pi na rede da TV (o 127.0.0.1 não serve para a TV)."""
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect((host or "8.8.8.8", 80))
            return s.getsockname()[0]
    except OSError:
        return ""


def tv_casa_loop():
    """Reabre /casa na TV sozinho depois de reiniciar o Pi ou a TV.

    Age quando a TV está ligada e conectada e (a) ela acabou de ligar, (b) está
    na tela inicial — o que acontece depois de reiniciar a TV — ou (c) o
    navegador está na frente mas a página parou de consultar o Pi. Assim não
    briga com quem abriu Netflix ou YouTube de propósito."""
    while True:
        try:
            on = tv.state.get("on")
            if cfg.get("tv_casa", True) and tv.state["connected"] and on:
                app_id = tv.state.get("app") or ""
                browser = app_id == "com.phlox.tvwebbrowser"
                launcher = app_id in ("com.google.android.apps.tv.launcherx", "com.google.android.tvlauncher")
                fresh = time.time() - tv_casa["seen"] < 30
                # Na tela inicial a página não está visível, mesmo que o WebView
                # continue consultando em segundo plano.
                if tv_casa["last_on"] is False or launcher or (browser and not fresh):
                    url = f"http://{_local_ip(cfg.get('tv_host'))}:8080/casa"
                    tv.command("casa", {"url": url})
                    log.info("[TV] /casa reaberta em %s", url)
            tv_casa["last_on"] = on
        except Exception as e:
            log.warning("[TV] não foi possível reabrir /casa: %s", e)
        time.sleep(30)


def _scene_extras(name):
    """O que muda junto com a cena: LEDs do PC e o JBL PartyLight (em segundo plano)."""
    adaptive_lights.service.note_scene(name)   # Jogar/Filme/Noite pausam o adaptativo
    partylight.scene_async(cfg, name)
    pc.queue(pc.rgb_cmd(colors=lights.COLORS, **lights.SCENES[name]["pc"]))
    try:
        pixel_events.scene(name)
    except Exception:
        log.exception("Pixel Display: cena de iluminação")


lights.on_scene = _scene_extras


def main():
    try:
        ble_radio.configure(store.load_json("bluetooth-manager.json",{}))
    except ValueError as exc:
        log.error("Configuração Bluetooth recusada: %s",exc)
        ble_radio.configure({"adapter":"configuração inválida"})
    pixel_events.start(lambda: (state, cfg, scenes_doc))
    consoles.start(cfg)
    threading.Thread(target=network_monitor.loop, args=(lambda: cfg,), daemon=True).start()
    threading.Thread(target=fetch_loop, daemon=True).start()
    threading.Thread(target=fetchers.switch1_loop, args=(lambda: cfg.get("sw1_ip", ""),), daemon=True).start()
    threading.Thread(target=sw1_watch, daemon=True).start()
    threading.Thread(target=fetchers.mister_loop, args=(lambda: cfg.get("mister_ip", ""),), daemon=True).start()
    threading.Thread(target=mister_watch, daemon=True).start()
    threading.Thread(target=tuya_loop, daemon=True).start()
    threading.Thread(target=temperature_import_loop, daemon=True).start()
    tv.start(cfg)
    threading.Thread(target=tv_casa_loop, daemon=True).start()
    threading.Thread(target=weather_loop, daemon=True).start()
    threading.Thread(target=lights.loop, daemon=True, args=(
        lambda: cfg["lights"],
        lambda: any(p.get("now_playing") for p in state["profiles"].values()),
        lambda: cfg["display"]["rest_from"] if cfg["display"].get("rest_enabled") else None)).start()
    lights.party_refresh(cfg)
    threading.Thread(target=party_loop, daemon=True).start()
    threading.Thread(target=football.loop, daemon=True).start()
    threading.Thread(target=energy_estimate_loop, daemon=True).start()
    threading.Thread(target=adaptive_lights_loop, daemon=True).start()
    app.run(host="0.0.0.0", port=8080, threaded=True)


if __name__ == "__main__":
    main()
