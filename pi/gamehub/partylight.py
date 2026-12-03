# GameHub (Raspberry Pi) - JBL PartyLight Stick por Bluetooth LE
# SPDX-License-Identifier: GPL-3.0-or-later
#
# O Stick não tem rede nem API pública: fala BLE proprietário no serviço
# "excelpoint.com". Os quadros seguem o protocolo da família PartyBox
# (https://github.com/pauci/ha-jbl-partybox), conferido no aparelho real:
# leitura do aparelho e da cor, padrão "freeze" e troca de cor pelo Pi em 02/12.
#
# Usa um adaptador próprio (dongle CSR), separado do Realtek da fita WS2811:
# o Realtek é Wi-Fi + Bluetooth no mesmo chip e uma conexão extra nele derrubou
# a rede do Pi. Sem adaptador separado, o Stick simplesmente não é usado.
# O endereço BLE do Stick muda; a busca é sempre pelo nome. Ele atende um cliente
# por vez e ignora os primeiros ~2 s depois de conectar.

import asyncio
import glob
import logging
import os
import threading
import time

log = logging.getLogger("gamehub")

WRITE_UUID = "65786365-6c70-6f69-6e74-2e636f6d0002"
SYNC = 0xAA
CMD_SET_LIGHT = 0x33
TLV_LIGHT_MODE = 0x31
TLV_LIGHT_COLOR = 0x32
TLV_LIGHT_CUSTOM = 0x36
TLV_LIGHT_ON = 0x99
PATTERNS = {"rock": 0x01, "neon": 0x02, "club": 0x03, "flow": 0x04, "ripple": 0x05, "cross": 0x06,
            "flash": 0x07, "custom": 0x08, "loop": 0x09, "bounce": 0x0A, "trim": 0x0B, "switch": 0x0C,
            "freeze": 0x0D}
SETTLE_SECONDS = 2.5
REALTEK_VENDOR = "0bda"   # dongle Wi-Fi + Bluetooth da fita WS2811: nunca usar aqui

# Cenas do GameHub no Stick. Ele não tem brilho próprio: o brilho escala a cor.
SCENES = {
    "jogar":  {"on": True, "pattern": "club",   "rgb": (0, 180, 170),  "bri": 70},
    "filme":  {"on": True, "pattern": "freeze", "rgb": (30, 40, 255),  "bri": 12},
    "noite":  {"on": True, "pattern": "freeze", "rgb": (255, 140, 40), "bri": 8},
    "acesas": {"on": True, "pattern": "freeze", "rgb": (255, 140, 40), "bri": 100},
    "apagar": {"on": False},
}

state = {"configured": False, "ok": None, "adapter": "", "scene": "", "err": "", "at": 0, "busy": False,
         "on": False, "rgb": [255, 140, 40], "bri": 60, "pattern": "freeze"}
_lock = threading.Lock()


def encode(cmd, data=b""):
    return bytes([SYNC, cmd, len(data)]) + data


def _tlv_set(tag, value):
    return encode(CMD_SET_LIGHT, bytes([0, tag, len(value)]) + value)


def set_light_on(on):
    return _tlv_set(TLV_LIGHT_ON, bytes([1 if on else 0]))


def set_light_mode(mode):
    return _tlv_set(TLV_LIGHT_MODE, bytes([mode]))


def set_light_color(rgb):
    return encode(CMD_SET_LIGHT, bytes([0, TLV_LIGHT_CUSTOM, 1, 1, TLV_LIGHT_COLOR, 3, *rgb]))


def scale(rgb, percent):
    p = max(0, min(100, int(percent)))
    return tuple(max(0, min(255, round(c * p / 100))) for c in rgb)


def look_frames(look):
    """Quadros de um visual {on, pattern, rgb, bri}. Apagar = cor preta e acender = enviar a cor:
    o Stick recusa o comando 0x99 (ATT 0x0e) e isso abortava a cena inteira."""
    if not look["on"]:
        return [set_light_color((0, 0, 0))]
    return [set_light_mode(PATTERNS[look["pattern"]]), set_light_color(scale(look["rgb"], look["bri"]))]


def frames(name):
    return look_frames(SCENES[name])


def adapters(root="/sys/class/bluetooth"):
    """{hciN: fabricante USB} dos adaptadores presentes."""
    out = {}
    for path in sorted(glob.glob(os.path.join(root, "hci*"))):
        name = os.path.basename(path)
        if ":" in name:
            continue
        vendor = ""
        try:
            with open(os.path.join(os.path.realpath(os.path.join(path, "device")), "..", "idVendor")) as f:
                vendor = f.read().strip().lower()
        except OSError:
            pass
        out[name] = vendor
    return out


def pick_adapter(cfg, found=None):
    """Adaptador do Stick: o configurado, ou o primeiro que não seja o Realtek."""
    found = adapters() if found is None else found
    wanted = str(cfg.get("partylight_adapter", "")).strip()
    if wanted:
        return wanted if wanted in found else ""
    for name, vendor in found.items():
        if vendor and vendor != REALTEK_VENDOR:
            return name
    return ""


# Conexão mantida por alguns minutos depois do último comando: o primeiro comando
# procura e conecta (5-10 s); os seguintes saem na hora. Depois do tempo ocioso o
# GameHub solta o Stick, que volta a aceitar o app da JBL.
KEEP_SECONDS = 180
_loop = None
_client = None
_idle = None


def _run(coro, timeout=90):
    """Executa no laço asyncio próprio do PartyLight (a conexão vive nele)."""
    global _loop
    if _loop is None:
        _loop = asyncio.new_event_loop()
        threading.Thread(target=_loop.run_forever, name="partylight", daemon=True).start()
    return asyncio.run_coroutine_threadsafe(coro, _loop).result(timeout)


async def _drop():
    global _client
    client, _client = _client, None
    if client is not None:
        try:
            await client.disconnect()
        except Exception:
            pass


async def _idle_drop():
    await asyncio.sleep(KEEP_SECONDS)
    await _drop()
    log.info("PartyLight: conexão liberada")


async def _connect(adapter):
    global _client
    if _client is not None and _client.is_connected:
        return _client
    await _drop()
    from bleak import BleakClient, BleakScanner
    device = await BleakScanner.find_device_by_filter(
        lambda d, adv: "partylight" in (d.name or adv.local_name or "").lower(), timeout=20, adapter=adapter)
    if device is None:
        raise OSError("PartyLight não anunciou")
    client = BleakClient(device, timeout=40, adapter=adapter)
    await client.connect()
    await asyncio.sleep(SETTLE_SECONDS)
    _client = client
    return client


async def _apply(look, adapter):
    global _idle
    if _idle is not None:
        _idle.cancel()
    try:
        client = await _connect(adapter)
        for frame in look_frames(look):
            await client.write_gatt_char(WRITE_UUID, frame, response=True)
            await asyncio.sleep(0.15)
    except Exception:
        await _drop()
        raise
    finally:
        _idle = asyncio.get_running_loop().create_task(_idle_drop())


def apply_look(cfg, look, label, tries=3):
    """Aplica um visual no Stick (bloqueia; chame numa thread). Nunca levanta erro."""
    if cfg.get("partylight") is False:
        return state
    adapter = pick_adapter(cfg)
    state.update(configured=bool(adapter), adapter=adapter)
    if not adapter:
        state.update(ok=False, err="Sem adaptador Bluetooth separado para o PartyLight")
        return state
    with _lock:
        state["busy"] = True
        last = None
        try:
            for attempt in range(tries):
                try:
                    _run(_apply(look, adapter))
                    state.update(ok=True, scene=label, err="", at=int(time.time()), on=look["on"])
                    if look["on"]:
                        state.update(rgb=list(look["rgb"]), bri=look["bri"], pattern=look["pattern"])
                    log.info("PartyLight: %s (%s)", label, adapter)
                    return state
                except Exception as e:
                    last = e
                    log.warning("PartyLight tentativa %d: %s", attempt + 1, e or type(e).__name__)
                    time.sleep(1)
            state.update(ok=False, err="PartyLight não respondeu no Bluetooth")
            log.warning("PartyLight: %s", last)
        finally:
            state["busy"] = False
    return state


def apply_scene(cfg, name, tries=3):
    if name not in SCENES:
        return state
    return apply_look(cfg, SCENES[name], "cena " + name, tries)


def scene_async(cfg, name):
    threading.Thread(target=apply_scene, args=(cfg, name), daemon=True).start()


def control_look(on=None, rgb=None, bri=None, pattern=None):
    """Visual pedido pelo controle manual, partindo do último estado conhecido."""
    look = {"on": state["on"] if on is None else bool(on), "rgb": tuple(state["rgb"]),
            "bri": state["bri"], "pattern": state["pattern"]}
    if rgb is not None:
        look["rgb"] = tuple(max(0, min(255, int(c))) for c in rgb)[:3]
    if bri is not None:
        look["bri"] = max(3, min(100, int(bri)))
    if pattern in PATTERNS:
        look["pattern"] = pattern
    return look


def control_async(cfg, **kw):
    look = control_look(**kw)
    state["busy"] = True   # a tela mostra "Enviando..." já na resposta
    threading.Thread(target=apply_look, args=(cfg, look, "controle"), daemon=True).start()
    return look


def status():
    return {k: state[k] for k in ("configured", "ok", "err", "busy", "on", "rgb", "bri", "pattern", "scene")}


def panel(cfg):
    """Resumo para a Guition: aparece quando há adaptador separado; ok só é falso após uma falha real."""
    st = status()
    st["configured"] = cfg.get("partylight") is not False and bool(pick_adapter(cfg))
    st["ok"] = st["ok"] is not False
    return st
