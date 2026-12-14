# GameHub (Raspberry Pi) - configuração, estado e histórico
# SPDX-License-Identifier: GPL-3.0-or-later

import json
import os
import sqlite3
import threading
import time

DATA_DIR = os.environ.get("GAMEHUB_DATA", "/var/lib/gamehub")
CONFIG_PATH = os.path.join(DATA_DIR, "config.json")
DB_PATH = os.path.join(DATA_DIR, "history.db")

PLATFORMS = ["steam", "ra", "xbox", "psn", "sw1", "sw2", "mister"]
PLATFORM_NAMES = {
    "steam": "Steam", "ra": "RetroAchievements", "xbox": "Xbox",
    "psn": "PlayStation", "sw1": "Switch 1", "sw2": "Switch 2", "mister": "MiSTer FPGA",
}

DEFAULT_CONFIG = {
    "steam_key": "", "steam_id": "",
    "ra_user": "", "ra_key": "",
    "xbl_key": "",
    "psn_npsso": "",
    "sw1_ip": "",
    "mister_ip": "",   # IP ou nome do MiSTer (com o Zaparoo Core instalado)
    "nx_session": "",
    "tuya_id": "", "tuya_secret": "", "tuya_region": "us",
    "city": "",        # previsão do tempo na tela Casa
    "tarifa": 0,       # R$ por kWh (0 = não mostra o custo)
    "camera_host": "192.168.3.25", "camera_port": 80, "camera_username": "admin",
    "camera_password": "", "camera_channels": [1], "camera_paused": False,
    "network_host": "192.168.3.1", "network_password": "", "network_paused": False,
    "pc_mac": "B0:82:E2:4B:7F:9D",   # placa de rede do PC (Wake-on-LAN); o app do Windows atualiza sozinho
    "consoles": {},    # identidades e endereços; credenciais ficam em arquivos privados separados
    "tv_host": "192.168.3.172",   # TV do quarto (TCL Google TV)
    "guition_host": "",   # IP da Guition p/ OTA pelo navegador (vazio = aprender da placa)
    # Interruptores de vários botões vinculados entre si na Tuya (mesma ordem, mesmas luzes):
    # aparecem como um grupo só; o comando vai para o primeiro que estiver online.
    "switch_links": [{"name": "Interruptores da escada",
                      "ids": ["eb73cdbcad29760a47dyfu", "ebfb3e6134b9b08e60armc"]}],
    "gang_names": {},   # {id do interruptor: {"switch_1": "Luz da escada", ...}}
    "tv_paired": False,
    "tv_casa": True,   # reabre /casa na TV sozinho depois de reiniciar o Pi ou a TV
    "tv_home": [],     # ids dos sensores Tuya que aparecem no Painel da TV, na ordem
    "refresh_min": 5,
    "display": None,   # preenchido com DEFAULT_DISPLAY
    "lights": None,    # preenchido com DEFAULT_LIGHTS
}

# O que a TV mostra. Editado pelo controle no celular.
SCREENS = ["casa", "painel", "foco", "conquistas", "galeria", "semana", "relogio"]
PRESETS = {
    "casa":    {"mode": "fixed", "fixed": "casa", "focus_when_playing": True},
    "padrao":  {"mode": "rotate", "rotate": ["painel", "conquistas", "semana"], "interval": 30,
                "focus_when_playing": True},
    "painel":  {"mode": "fixed", "fixed": "painel", "focus_when_playing": False},
    "jogo":    {"mode": "fixed", "fixed": "foco", "focus_when_playing": True},
    "vitrine": {"mode": "rotate", "rotate": ["galeria", "conquistas", "foco"], "interval": 20,
                "focus_when_playing": True},
    "relogio": {"mode": "fixed", "fixed": "relogio", "focus_when_playing": False},
}
DEFAULT_DISPLAY = {"preset": "padrao", "mode": "rotate", "fixed": "painel",
                   "rotate": ["painel", "conquistas", "semana"], "interval": 30,
                   "focus_when_playing": True, "toasts": True,
                   "rest_enabled": True, "rest_from": 1, "rest_to": 7, "rest_idle_hours": 2}

# Fitas de LED do setup. Editado pela aba Luzes no celular.
DEFAULT_LIGHTS = {"ceiling_ip": "", "cob_ip": "192.168.3.200", "ws_mac": "36:63:05:2D:38:B2",
                  "ws_devices": [{"id": "ws", "name": "Mesa · PC", "mac": "36:63:05:2D:38:B2"}],
                  "auto_play": False, "play_scene": "jogar", "auto_off": False}

# Campos que nunca voltam para a página (só "salvo" / "não salvo").
SECRET_FIELDS = {"steam_key", "ra_key", "xbl_key", "psn_npsso", "nx_session", "tuya_secret", "network_password", "camera_password"}

lock = threading.RLock()


def _write_private(path, text):
    tmp = path + ".tmp"
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as f:
        f.write(text)
    os.replace(tmp, path)


def load_config():
    os.makedirs(DATA_DIR, exist_ok=True)
    cfg = dict(DEFAULT_CONFIG)
    try:
        with open(CONFIG_PATH, encoding="utf-8") as f:
            cfg.update(json.load(f))
    except FileNotFoundError:
        pass
    cfg["display"] = {**DEFAULT_DISPLAY, **(cfg.get("display") or {})}
    cfg["lights"] = {**DEFAULT_LIGHTS, **(cfg.get("lights") or {})}
    return cfg


def save_config(cfg):
    with lock:
        _write_private(CONFIG_PATH, json.dumps(cfg, indent=2, ensure_ascii=False))


def load_json(name, default):
    try:
        with open(os.path.join(DATA_DIR, name), encoding="utf-8") as f:
            return json.load(f)
    except (FileNotFoundError, json.JSONDecodeError):
        return default


def save_json(name, data, private=False):
    path = os.path.join(DATA_DIR, name)
    text = json.dumps(data, ensure_ascii=False)
    if private:
        _write_private(path, text)
    else:
        tmp = path + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            f.write(text)
        os.replace(tmp, path)


# ---- Histórico (para a aba Estatísticas) ------------------------------------

def db():
    con = sqlite3.connect(DB_PATH, timeout=10)
    con.execute("""CREATE TABLE IF NOT EXISTS playtime (
        ts INTEGER, platform TEXT, title TEXT, minutes INTEGER)""")
    con.execute("""CREATE TABLE IF NOT EXISTS achievements (
        platform TEXT, game TEXT, title TEXT, unlocked INTEGER, points INTEGER,
        PRIMARY KEY (platform, game, title))""")
    con.execute("""CREATE TABLE IF NOT EXISTS daily (
        day TEXT, platform TEXT, title TEXT, minutes INTEGER,
        PRIMARY KEY (day, platform, title))""")
    return con


def record_history(games, achs, daily_rows=()):
    """Guarda o tempo total de cada jogo (para calcular horas por semana),
    todas as conquistas já vistas e os minutos por dia que a plataforma informa."""
    now = int(time.time())
    with lock, db() as con:
        for g in games:
            if g.get("play_min"):
                last = con.execute(
                    "SELECT minutes FROM playtime WHERE platform=? AND title=? ORDER BY ts DESC LIMIT 1",
                    (g["platform"], g["title"])).fetchone()
                if not last or last[0] != g["play_min"]:
                    con.execute("INSERT INTO playtime VALUES (?,?,?,?)",
                                (now, g["platform"], g["title"], g["play_min"]))
        for a in achs:
            if a.get("unlocked"):
                con.execute("INSERT OR IGNORE INTO achievements VALUES (?,?,?,?,?)",
                            (a["platform"], a.get("game_title", ""), a["title"], a["unlocked"], a.get("points", 0)))
        for day, pf, title, minutes in daily_rows:
            con.execute("INSERT OR REPLACE INTO daily VALUES (?,?,?,?)", (day, pf, title, minutes))
