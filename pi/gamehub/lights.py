# GameHub (Raspberry Pi) - fitas de LED do setup
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Mesa e teto: controladores Magic Home, pela rede local (TCP 5577).
# WS2811 (mesa direita): controlador SP110E, por Bluetooth (dongle USB).
# Brilho aqui é sempre 0-100.

import asyncio
import logging
import socket
import threading
import time

log = logging.getLogger("gamehub")

COLORS = {"teal": (0, 180, 170), "indigo": (30, 40, 255), "quente": (255, 140, 40),
          "magenta": (255, 0, 255), "ambar": (255, 90, 0), "roxo": (140, 0, 255)}
SCENES = {
    "jogar":  {"cob": {"on": True, "bri": 70}, "ws": {"on": True, "bri": 45, "color": "teal"},
               "pc": {"on": True, "bri": 60, "color": "teal"}, "ceiling": {"on": True, "bri": 35}},
    "filme":  {"cob": {"on": True, "bri": 12}, "ws": {"on": True, "bri": 20, "color": "indigo"},
               "pc": {"on": True, "bri": 25, "color": "indigo"}, "ceiling": {"on": True, "bri": 8}},
    "noite":  {"cob": {"on": False},           "ws": {"on": True, "bri": 8, "color": "quente"},
               "pc": {"on": True, "bri": 10, "color": "quente"}, "ceiling": {"on": True, "bri": 3}},
    "acesas": {"cob": {"on": True, "bri": 100}, "ws": {"on": True, "bri": 60, "color": "quente"},
               "pc": {"on": True, "bri": 70, "color": "quente"}, "ceiling": {"on": True, "bri": 100}},
    "apagar": {"cob": {"on": False},           "ws": {"on": False}, "pc": {"on": False}, "ceiling": {"on": False}},
}

state = {"ceiling": {"configured": False, "ok": False, "on": False, "bri": 0, "err": "", "at": 0},
         "cob": {"ok": False, "on": False, "bri": 0, "err": "", "at": 0},
         "ws": {"ok": False, "on": False, "bri": 0, "rgb": [0, 0, 0], "err": "", "at": 0}}
_cfg = {}


def _pct(v):
    return max(0, min(100, int(v)))


# ---------------------------------------------------------------------------
#  COB - Magic Home (rede local)
# ---------------------------------------------------------------------------

_cob_lock = threading.Lock()
_ceiling_lock = threading.Lock()


def _cob_tx(s, payload):
    b = bytes(payload)
    s.sendall(b + bytes([sum(b) & 255]))


def _cob_status(s, expected_model=None):
    """Pede o estado e acha a resposta de 14 bytes (com soma conferida).
    Antes, descarta respostas antigas: os comandos anteriores também respondem
    com um estado, que pode ser o de antes da mudança."""
    s.settimeout(.25)
    try:
        while s.recv(256):
            pass
    except socket.timeout:
        pass
    s.settimeout(1.5)
    _cob_tx(s, [0x81, 0x8A, 0x8B])
    data, end = b"", time.time() + 2
    while time.time() < end:
        try:
            data += s.recv(64)
        except socket.timeout:
            break
        frames = [data[i:i + 14] for i in range(len(data) - 13)
                  if data[i] == 0x81 and sum(data[i:i + 13]) & 255 == data[i + 13]]
        if frames:
            st = frames[-1]
            if expected_model is not None and st[1] != expected_model:
                raise OSError("modelo de controlador diferente do cadastrado")
            return {"on": st[2] == 0x23, "bri": round(st[6] * 100 / 255)}
    raise OSError("sem resposta")


def _magic(dev, address_key, lock, label, on=None, bri=None):
    """Driver comum das duas fitas brancas. Nunca reaproveita o estado de outra."""
    st = state[dev]
    with lock:
        host = (_cfg.get(address_key) or "").strip()
        if dev == "ceiling":
            st["configured"] = bool(host)
            if not host:
                st.update(ok=False, on=False, bri=0, err="", at=0)
                return st
            if host == (_cfg.get("cob_ip") or "").strip():
                st.update(ok=False, err="O teto não pode usar o endereço da mesa")
                return st
        try:
            with socket.create_connection((host, 5577), 3) as s:
                s.settimeout(1.5)
                # O modelo do teto foi identificado antes do cadastro. Se o IP
                # passar a apontar para outro modelo, não enviar comandos.
                if dev == "ceiling" and (on is not None or bri is not None):
                    _cob_status(s, expected_model=0x41)
                if bri is not None:
                    lvl = max(3, round(_pct(bri) * 255 / 100))
                    _cob_tx(s, [0x31, lvl, 0, 0, 0, 0x00, 0x0F])
                    time.sleep(.15)
                if on is not None:
                    _cob_tx(s, [0x71, 0x23 if on else 0x24, 0x0F])
                    time.sleep(.15)
                st.update(_cob_status(s, expected_model=0x41 if dev == "ceiling" else None),
                          ok=True, err="", at=int(time.time()))
        except OSError as e:
            st.update(ok=False, err=label + " não respondeu na rede")
            log.warning("%s: %s", label, e)
    return st


def cob(on=None, bri=None):
    """Mantém a assinatura usada pelos clientes existentes."""
    return _magic("cob", "cob_ip", _cob_lock, "Fita da mesa", on, bri)


def ceiling(on=None, bri=None):
    return _magic("ceiling", "ceiling_ip", _ceiling_lock, "LED do teto", on, bri)


# ---------------------------------------------------------------------------
#  WS2811 - SP110E (Bluetooth). Mantém a conexão aberta numa thread própria;
#  o dongle às vezes falha, então tudo tem repetição.
# ---------------------------------------------------------------------------

WS_CH = "0000ffe1-0000-1000-8000-00805f9b34fb"
_loop = asyncio.new_event_loop()
_ws = {"client": None, "reply": None, "lock": None}


async def _bluez_prepare(mac):
    """Antes de conectar: liga o adaptador (alguns dongles reiniciam e voltam
    desligados) e derruba uma conexão que tenha sobrado de outro processo, porque
    a fita conectada não aparece na busca."""
    from dbus_fast import BusType, Variant
    from dbus_fast.aio import MessageBus
    bus = await MessageBus(bus_type=BusType.SYSTEM).connect()
    try:
        intro = await bus.introspect("org.bluez", "/org/bluez")
        for node in intro.nodes:
            path = f"/org/bluez/{node.name}"
            node_intro = await bus.introspect("org.bluez", path)
            if not any(i.name == "org.bluez.Adapter1" for i in node_intro.interfaces):
                continue
            props = bus.get_proxy_object("org.bluez", path, node_intro).get_interface("org.freedesktop.DBus.Properties")
            if not (await props.call_get("org.bluez.Adapter1", "Powered")).value:
                await props.call_set("org.bluez.Adapter1", "Powered", Variant("b", True))
                log.info("Bluetooth %s religado", node.name)
            dev = f"{path}/dev_{mac.upper().replace(':', '_')}"
            if not any(n.name == dev.rsplit("/", 1)[1] for n in node_intro.nodes):
                continue
            dev_intro = await bus.introspect("org.bluez", dev)
            dobj = bus.get_proxy_object("org.bluez", dev, dev_intro)
            if (await dobj.get_interface("org.freedesktop.DBus.Properties").call_get("org.bluez.Device1", "Connected")).value:
                await dobj.get_interface("org.bluez.Device1").call_disconnect()
                log.info("WS2811: conexão antiga derrubada")
                await asyncio.sleep(1.5)
    finally:
        bus.disconnect()


async def _ws_connect():
    from bleak import BleakClient
    c = _ws["client"]
    if c and c.is_connected:
        return c
    if c:
        try:
            await c.disconnect()
        except Exception:
            pass
    try:
        await _bluez_prepare(_cfg.get("ws_mac", ""))
    except Exception as e:
        log.warning("Bluetooth: %s", e)
    # Usa o fabricante USB, pois hci0/hci1 podem trocar de ordem após reiniciar.
    # No mini PC, ws_adapter_vendor permite dividir o CSR com o PartyLight.
    # Sem CSR, volta ao Realtek para preservar o controle da fita.
    import partylight
    adapter = pick_ws_adapter(_cfg, partylight.adapters())
    c = BleakClient(_cfg.get("ws_mac", ""), timeout=20, **({"adapter": adapter} if adapter else {}))
    await c.connect()

    def on_reply(_, data):
        f = _ws["reply"]
        if f and not f.done() and len(data) >= 11:
            f.set_result(bytes(data))
    await c.start_notify(WS_CH, on_reply)
    _ws["client"] = c
    log.info("WS2811 conectada")
    return c


def pick_ws_adapter(cfg, found):
    """Seleciona a fita por fabricante USB, independente da ordem hci."""
    import partylight
    wanted = str(cfg.get("ws_adapter_vendor") or partylight.REALTEK_VENDOR).strip().lower()
    for vendor_id in (wanted, partylight.REALTEK_VENDOR):
        adapter = next((name for name, vendor in found.items() if vendor == vendor_id), "")
        if adapter:
            return adapter
    return ""


async def _ws_do(cmds):
    for attempt in range(3):
        try:
            c = await _ws_connect()
            while cmds:
                await c.write_gatt_char(WS_CH, bytes(cmds[0]), response=True)
                cmds = cmds[1:]                # só sai da fila o que a fita confirmou
                await asyncio.sleep(.12)       # o controlador ignora rajadas
            _ws["reply"] = _loop.create_future()
            await c.write_gatt_char(WS_CH, bytes([0, 0, 0, 0x10]), response=True)
            r = await asyncio.wait_for(_ws["reply"], 3)
            return {"on": r[0] == 1, "bri": round(r[3] * 100 / 255), "rgb": [r[8], r[9], r[10]]}
        except Exception as e:
            log.warning("WS2811 tentativa %d: %s", attempt + 1, e or type(e).__name__)
            old, _ws["client"] = _ws["client"], None
            if old:
                try:
                    await old.disconnect()
                except Exception:
                    pass
            await asyncio.sleep(2)
    raise OSError("sem resposta")


async def _ws_locked(cmds):
    if _ws["lock"] is None:
        _ws["lock"] = asyncio.Lock()
    async with _ws["lock"]:
        return await _ws_do(cmds)


def ws(on=None, bri=None, color=None):
    st = state["ws"]
    cmds = []
    if color is not None:
        rgb = COLORS.get(color) if isinstance(color, str) else color
        if rgb:
            cmds.append([*(max(0, min(255, int(x))) for x in rgb), 0x1E])
    if bri is not None:
        cmds.append([max(3, round(_pct(bri) * 255 / 100)), 0, 0, 0x2A])
    # Apagada, a fita ignora cor e brilho: liga primeiro, desliga por último.
    if on:
        cmds.insert(0, [0, 0, 0, 0xAA])
    elif on is not None:
        cmds.append([0, 0, 0, 0xAB])
    try:
        r = asyncio.run_coroutine_threadsafe(_ws_locked(cmds), _loop).result(40)
        st.update(r, ok=True, err="", at=int(time.time()))
    except Exception as e:
        st.update(ok=False, err="Fita do PC não respondeu no Bluetooth")
        log.warning("WS2811: %s", e or type(e).__name__)
    return st


# ---------------------------------------------------------------------------
#  Cenas, regras automáticas e laço de fundo
# ---------------------------------------------------------------------------

def apply(cob_set=None, ws_set=None, ceiling_set=None):
    """Executa os controladores de rede em paralelo, sem esperar pelo Bluetooth."""
    threads = []
    for function, settings in ((cob, cob_set), (ceiling, ceiling_set)):
        if settings:
            thread = threading.Thread(target=function, kwargs=settings)
            threads.append(thread)
            thread.start()
    try:
        if ws_set:
            ws(**ws_set)
    finally:
        for thread in threads:
            thread.join()
    return state


on_scene = None      # o app.py liga aqui o que mais muda junto com a cena (LEDs do PC)


def scene(name):
    s = SCENES.get(name)
    if s and on_scene:
        try:
            on_scene(name)
        except Exception as e:
            log.warning("cena %s: %s", name, e)
    return apply(s["cob"], s["ws"], s.get("ceiling")) if s else state


def loop(get_cfg, get_playing, get_rest_hour):
    """Mantém o estado atualizado e cuida de 'acender ao jogar' e 'apagar no descanso'."""
    _cfg.update(get_cfg())
    threading.Thread(target=_loop.run_forever, daemon=True).start()
    was_playing, off_day, last_poll = get_playing(), "", 0
    while True:
        _cfg.update(get_cfg())
        try:
            playing = get_playing()
            if _cfg.get("auto_play") and playing and not was_playing:
                log.info("luzes: começou a jogar → cena %s", _cfg.get("play_scene"))
                scene(_cfg.get("play_scene", "jogar"))
            was_playing = playing
            hour = get_rest_hour()
            today = time.strftime("%Y-%m-%d")
            if _cfg.get("auto_off") and hour is not None and time.localtime().tm_hour == hour and off_day != today:
                off_day = today
                log.info("luzes: horário de descanso → apagar")
                scene("apagar")
            if time.time() - last_poll > 60:
                last_poll = time.time()
                cob()
                ceiling()
                ws()
        except Exception:
            log.exception("luzes")
        time.sleep(15)
