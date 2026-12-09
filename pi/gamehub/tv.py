# GameHub (Raspberry Pi) - TV do quarto (TCL Google TV) pelo protocolo do
# controle remoto do Google TV (o mesmo do app Google TV no celular).
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Na primeira vez a TV mostra um código de 6 dígitos para parear; o certificado
# fica em DATA_DIR e depois não pede mais. Biblioteca: vendor/androidtvremote2
# (Apache-2.0).

import asyncio
import logging
import os
import sys
import threading
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "vendor"))

import store  # noqa: E402

log = logging.getLogger("gamehub")

CERT = os.path.join(store.DATA_DIR, "tv_cert.pem")
KEY = os.path.join(store.DATA_DIR, "tv_key.pem")

# Nome amigável dos apps mais comuns (o protocolo devolve o nome do pacote)
APP_NAMES = {
    "com.google.android.youtube.tv": "YouTube", "com.google.android.youtube.tvkids": "YouTube Kids",
    "com.netflix.ninja": "Netflix", "com.amazon.amazonvideo.livingroom": "Prime Video",
    "com.disney.disneyplus": "Disney+", "com.wbd.stream": "Max", "com.hbo.hbonow": "Max",
    "com.globo.globotv": "Globoplay", "com.spotify.tv.android": "Spotify", "tv.twitch.android.app": "Twitch",
    "com.valvesoftware.steamlink": "Steam Link", "com.plexapp.android": "Plex", "com.apple.atve.androidtv.appletv": "Apple TV",
    "com.google.android.apps.tv.launcherx": "Tela inicial", "com.google.android.tvlauncher": "Tela inicial",
    "com.tcl.tvinput": "Entrada de TV", "com.tcl.tv": "TV", "com.android.tv.settings": "Configurações",
    "com.google.android.katniss": "Assistente", "com.nvidia.geforcenow": "GeForce NOW", "com.microsoft.xcloud": "Xbox Cloud",
}
# Atalhos de apps mostrados no painel/celular: (nome, link ou pacote)
LAUNCH = [("YouTube", "https://www.youtube.com"), ("Netflix", "https://www.netflix.com/title"),
          ("Prime Video", "com.amazon.amazonvideo.livingroom"), ("Disney+", "com.disney.disneyplus"),
          ("Globoplay", "com.globo.globotv"), ("Spotify", "com.spotify.tv.android")]
# Entradas da TCL: o código é fixo; o nome mostrado pode ser trocado no celular (cfg "tv_input_names").
INPUTS = [("HDMI 1", "TV_INPUT_HDMI_1"), ("HDMI 2", "TV_INPUT_HDMI_2"), ("HDMI 3", "TV_INPUT_HDMI_3"),
          ("HDMI 4", "TV_INPUT_HDMI_4"), ("Antena", "TV")]


def _inputs():
    """[(nome mostrado, código)] com os nomes que você escolheu."""
    names = _cfg.get("tv_input_names") or {}
    return [(names.get(code) or default, code) for default, code in INPUTS]
KEYS = {"up": "DPAD_UP", "down": "DPAD_DOWN", "left": "DPAD_LEFT", "right": "DPAD_RIGHT", "ok": "DPAD_CENTER",
        "back": "BACK", "home": "HOME", "power": "POWER", "vol_up": "VOLUME_UP", "vol_down": "VOLUME_DOWN",
        "mute": "VOLUME_MUTE", "play": "MEDIA_PLAY_PAUSE", "inputs": "TV_INPUT", "settings": "SETTINGS"}

state = {"configured": False, "paired": False, "connected": False, "on": None, "app": "", "app_name": "",
         "volume": None, "name": "", "model": "", "pairing": False, "err": "", "host": ""}
_loop = asyncio.new_event_loop()
_remote = {"r": None}
_cfg = {}     # a mesma configuração do app.py (não uma cópia), ligada em start()


def _app_name(pkg):
    return APP_NAMES.get(pkg or "", (pkg or "").split(".")[-1].capitalize() if pkg else "")


def _save_paired(v):
    with store.lock:
        _cfg["tv_paired"] = v
        store.save_config(_cfg)


async def _new_remote():
    from androidtvremote2 import AndroidTVRemote
    r = AndroidTVRemote("GameHub", CERT, KEY, _cfg.get("tv_host", ""), loop=_loop)
    await r.async_generate_cert_if_missing()
    r.add_is_on_updated_callback(lambda v: state.update(on=v))
    r.add_current_app_updated_callback(lambda a: state.update(app=a, app_name=_app_name(a)))
    r.add_volume_info_updated_callback(lambda v: state.update(volume=dict(v)))
    r.add_is_available_updated_callback(lambda v: state.update(connected=v))
    _remote["r"] = r
    return r


async def _connect():
    from androidtvremote2 import CannotConnect, InvalidAuth
    r = _remote["r"] or await _new_remote()
    try:
        await r.async_connect()
    except InvalidAuth:
        state.update(paired=False, connected=False, err="A TV pediu um novo pareamento")
        _save_paired(False)
        return False
    except (CannotConnect, OSError) as e:
        state.update(connected=False, err="TV desligada da tomada ou fora da rede")
        log.info("[TV] sem conexão: %s", e)
        return False
    info = r.device_info or {}
    state.update(connected=True, err="", paired=True, on=r.is_on, app=r.current_app or "",
                 app_name=_app_name(r.current_app), volume=dict(r.volume_info) if r.volume_info else None,
                 name=_cfg.get("tv_name", "TV do quarto"),
                 model=f"{info.get('manufacturer', '')} {info.get('model', '')}".strip())
    r.keep_reconnecting(lambda: state.update(paired=False, err="A TV pediu um novo pareamento"))
    log.info("[TV] conectada: %s", state["model"])
    return True


async def _main():
    while True:
        state.update(configured=bool(_cfg.get("tv_host")), host=_cfg.get("tv_host", ""),
                     paired=bool(_cfg.get("tv_paired")))
        if state["configured"] and state["paired"] and not state["connected"] and not state["pairing"]:
            await _connect()
        await asyncio.sleep(30)


def start(cfg):
    global _cfg
    _cfg = cfg
    threading.Thread(target=lambda: (asyncio.set_event_loop(_loop), _loop.run_until_complete(_main())),
                     daemon=True).start()


def _run(coro, timeout=20):
    return asyncio.run_coroutine_threadsafe(coro, _loop).result(timeout)


async def _pair_start():
    r = _remote["r"] or await _new_remote()
    if r:
        r.disconnect()
    state.update(pairing=True, err="")
    await r.async_start_pairing()


async def _pair_finish(pin):
    r = _remote["r"]
    await r.async_finish_pairing(pin.strip().upper())
    state.update(pairing=False)
    _save_paired(True)
    await _connect()


async def _send(fn):
    fn(_remote["r"])


# A TCL ignora SLEEP/WAKEUP em alguns estados. A tecla discreta vai primeiro; só se a
# própria TV continuar informando o estado oposto depois de alguns segundos é que vai
# POWER (que alterna). Sem estado informado, POWER nunca é enviado.
CONFIRM_WAIT = 6


def _confirm_power(want_on):
    def check():
        time.sleep(CONFIRM_WAIT)
        if state.get("connected") and state.get("on") is (not want_on) and _remote["r"]:
            log.info("[TV] %s ignorado, enviando POWER", "WAKEUP" if want_on else "SLEEP")
            try:
                _run(_send(lambda r: r.send_key_command("POWER")))
            except Exception as e:
                log.warning("[TV] POWER: %s", e)
    threading.Thread(target=check, daemon=True).start()


def command(action, data):
    """Comandos vindos do celular/painel. Devolve uma mensagem curta."""
    if action == "pair_start":
        _run(_pair_start())
        return "A TV está mostrando um código de 6 caracteres. Digite aqui."
    if action == "pair_finish":
        try:
            _run(_pair_finish(data.get("pin", "")), 30)
        except Exception as e:
            state.update(pairing=False, err="Código errado ou expirado, tente de novo")
            log.warning("[TV] pareamento: %s", e)
            raise RuntimeError(state["err"])
        return "TV pareada!"
    if action == "input_names":   # renomear entradas (não precisa da TV ligada)
        valid = {code for _, code in INPUTS}
        names = {c: str(n).strip()[:24] for c, n in (data.get("names") or {}).items() if c in valid and str(n).strip()}
        with store.lock:
            _cfg["tv_input_names"] = names
            store.save_config(_cfg)
        return "Nomes das entradas salvos"
    if not state["connected"] or not _remote["r"]:
        raise RuntimeError(state["err"] or "TV não conectada")
    if action == "on":
        if state.get("on") is True:
            return "A TV já está ligada."
        _run(_send(lambda r: r.send_key_command("WAKEUP")))
        _confirm_power(True)
        return "Pedido de ligar enviado à TV."
    if action == "off":
        if state.get("on") is False:
            return "A TV já está desligada."
        _run(_send(lambda r: r.send_key_command("SLEEP")))
        _confirm_power(False)
        return "Pedido de desligamento enviado à TV."
    if action == "key" and data.get("key") in KEYS:
        _run(_send(lambda r: r.send_key_command(KEYS[data["key"]])))
        return "Tecla enviada à TCL."
    if action == "input":   # pelo nome mostrado ou pelo código da entrada
        codes = {c for _, c in INPUTS}
        code = dict(_inputs()).get(data.get("name", "")) or (data.get("code") if data.get("code") in codes else None)
        if not code:
            raise ValueError("Entrada desconhecida")
        _run(_send(lambda r: r.send_key_command(code)))
        return f"Entrada solicitada: {data.get('name') or code}. Confira na TCL."
    if action == "app":
        link = dict(LAUNCH).get(data.get("name", ""), data.get("link", ""))
        if not link:
            raise ValueError("App desconhecido")
        _run(_send(lambda r: r.send_launch_app_command(link)))
        return f"Abrindo {data.get('name') or link}"
    if action in ("casa", "gamehub"):   # abre a tela enxuta da casa no navegador da TV
        url = str(data.get("url") or "").strip()
        if not url.startswith(("http://", "https://")):
            raise ValueError("Endereço da tela da casa inválido")
        _run(_send(lambda r: r.send_launch_app_command(url)))
        return "Abertura do GameHub solicitada à TCL." if action == "gamehub" else "Abrindo a tela da casa na TV"
    raise ValueError("Comando desconhecido")


def status():
    return {**state, "apps": [n for n, _ in LAUNCH], "inputs": [n for n, _ in _inputs()], "input_codes": [c for _, c in _inputs()], "t": int(time.time())}
