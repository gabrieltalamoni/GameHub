# GameHub (Raspberry Pi) - fitas de LED do setup
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Mesa e teto: controladores Magic Home, pela rede local (TCP 5577).
# WS2811 (mesa direita): controlador SP110E, por Bluetooth (dongle USB).
# JBL PartyLight Stick: BLE proprietário, em partylight.py (adaptador separado).
# Brilho aqui é sempre 0-100.

import asyncio
import logging
import socket
import threading
import time

import partylight
import ble_radio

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

state = {"ceiling": {"configured": False, "ok": False, "on": False, "bri": 0, "err": "", "at": 0,
                     "stale": False, "fails": 0, "pending": False},
         "cob": {"ok": False, "on": False, "bri": 0, "err": "", "at": 0,
                 "stale": False, "fails": 0, "pending": False},
         "ws": {"ok": False, "on": False, "bri": 0, "rgb": [0, 0, 0], "err": "", "at": 0,
                "stale": False, "fails": 0, "pending": False},
         "partylight": {"configured": False, "ok": True, "on": False, "bri": 60, "rgb": [255, 140, 40],
                        "pattern": "freeze", "scene": "", "busy": False, "err": "",
                        "stale": False, "fails": 0, "pending": False}}
_cfg = {}
_party_cfg = {}

# Último estado conhecido: uma falha passageira (ex.: dongle ocupado, subtensão
# do Pi) não derruba o ok de imediato. Só vira "sem leitura" após FAIL_LIMIT
# falhas seguidas ou quando a última leitura boa passa de STALE_MAX_AGE.
FAIL_LIMIT = 3
STALE_MAX_AGE = 600          # 10 min
COALESCE_WINDOW = 0.35       # s; comandos rápidos p/ a mesma luz viram um só
WS_ATTEMPTS = 2              # antes: 3 tentativas com timeout de 20 s
WS_CONNECT_TIMEOUT = 8       # primeira conexão / sem leitura recente
WS_CONNECT_TIMEOUT_RECENT = 4  # já conectou há pouco: falhar mais rápido
WS_REPLY_TIMEOUT = 2
WS_RETRY_SLEEP = 0.8
WS_RESULT_TIMEOUT = 30       # teto do caminho síncrono (antes: 40)
POLL_QUIET_AFTER_COMMAND = 20  # s sem consultar após comando do usuário

_good = {}       # chave da luz -> último estado lido de verdade {on,bri,rgb,at}
_prev = {}       # chave -> estado anterior ao otimista, para reverter se falhar
_stats = {}      # tipo -> contadores de duração/resultado (sem dados sensíveis)
_stats_lock = threading.Lock()
_last_command_at = 0.0
_queues = {}     # chave da luz -> fila de comandos coalescidos (ver submit)


def _queue_busy(key):
    q = _queues.get(key)
    return bool(q and (q["running"] or q["pending"] is not None))


def _pct(v):
    return max(0, min(100, int(v)))


def _snapshot(st):
    snap = {"on": bool(st.get("on")), "bri": st.get("bri", 0), "at": st.get("at", 0)}
    if "rgb" in st:
        snap["rgb"] = list(st["rgb"])
    return snap


def _mark_ok(key, st, values):
    """Leitura/confirmação real: atualiza o cache e zera falhas."""
    st.update(values, ok=True, err="", at=int(time.time()),
              stale=False, fails=0, pending=False)
    _good[key] = _snapshot(st)
    _prev.pop(key, None)
    return st


def _mark_fail(key, st, err):
    """Falha: mantém o último estado conhecido (ok=True, stale=True) enquanto
    ele for recente e as falhas forem poucas; senão declara sem leitura."""
    if key not in _good and st.get("ok") and st.get("at") and not st.get("pending"):
        _good[key] = _snapshot(st)   # estado bom anterior a este mecanismo
    fails = int(st.get("fails") or 0) + 1
    good = _good.get(key)
    st["fails"] = fails
    st["pending"] = False
    st["last_err"] = err
    if good and fails < FAIL_LIMIT and time.time() - good["at"] <= STALE_MAX_AGE:
        st.update({k: good[k] for k in ("on", "bri", "rgb") if k in good},
                  ok=True, err="", at=good["at"], stale=True)
    else:
        prev = _prev.get(key)
        if prev and not good:
            st.update({k: prev[k] for k in ("on", "bri", "rgb") if k in prev})
        st.update(ok=False, err=err, stale=False)
    _prev.pop(key, None)
    return st


def _apply_optimistic(key, st, settings):
    """Estado pretendido enquanto o comando não confirma: pending/stale,
    sem inventar leitura (ok continua como estava)."""
    if key not in _prev:
        _prev[key] = _snapshot(st)
    if "on" in settings:
        st["on"] = bool(settings["on"])
    if "bri" in settings:
        st["bri"] = _pct(settings["bri"])
    color = settings.get("color")
    if color is not None:
        rgb = COLORS.get(color) if isinstance(color, str) else color
        if rgb:
            st["rgb"] = [max(0, min(255, int(x))) for x in rgb]
    st["pending"] = True
    st["stale"] = True
    return st


def _record(kind, started, ok, err=""):
    ms = (time.monotonic() - started) * 1000
    with _stats_lock:
        s = _stats.setdefault(kind, {"count": 0, "ok": 0, "fail": 0, "total_ms": 0.0,
                                     "max_ms": 0.0, "last_ms": 0.0, "last_err": "",
                                     "last_at": 0})
        s["count"] += 1
        s["ok" if ok else "fail"] += 1
        s["total_ms"] += ms
        s["max_ms"] = max(s["max_ms"], ms)
        s["last_ms"] = round(ms, 1)
        s["last_at"] = int(time.time())
        if err:
            s["last_err"] = err
    (log.info if not kind.endswith("_poll") else log.debug)(
        "luz %s %s em %.0f ms", kind, "ok" if ok else "falhou", ms)
    return ms


def telemetry():
    """Duração/resultado agregados dos comandos de luz (sem MAC/IP)."""
    with _stats_lock:
        return {kind: {"count": s["count"], "ok": s["ok"], "fail": s["fail"],
                       "avg_ms": round(s["total_ms"] / s["count"], 1) if s["count"] else 0,
                       "max_ms": round(s["max_ms"], 1), "last_ms": s["last_ms"],
                       "last_err": s["last_err"], "last_at": s["last_at"]}
                for kind, s in sorted(_stats.items())}


def note_command():
    global _last_command_at
    _last_command_at = time.time()


def _poll_due():
    """O laço de fundo não disputa com o usuário: espera o silêncio após um
    comando e não enfileira atrás de comando em andamento."""
    if time.time() - _last_command_at < POLL_QUIET_AFTER_COMMAND:
        return False
    return not any(_queue_busy(key) for key in list(_queues))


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


def _magic(dev, address_key, lock, label, on=None, bri=None, poll=False):
    """Driver comum das duas fitas brancas. Nunca reaproveita o estado de outra.
    poll=True (laço de fundo) não enfileira atrás de um comando do usuário."""
    st = state[dev]
    if poll and not lock.acquire(blocking=False):
        return st
    if not poll:
        lock.acquire()
    started = time.monotonic()
    kind = dev + ("_poll" if poll else "")
    try:
        host = (_cfg.get(address_key) or "").strip()
        if dev == "ceiling":
            st["configured"] = bool(host)
            if not host:
                st.update(ok=False, on=False, bri=0, err="", at=0,
                          stale=False, fails=0, pending=False)
                _good.pop(dev, None)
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
                _mark_ok(dev, st, _cob_status(
                    s, expected_model=0x41 if dev == "ceiling" else None))
            _record(kind, started, True)
        except OSError as e:
            err = label + " não respondeu na rede"
            _mark_fail(dev, st, err)
            _record(kind, started, False, err)
            log.warning("%s: %s", label, e)
    finally:
        lock.release()
    return st


def cob(on=None, bri=None, poll=False):
    """Mantém a assinatura usada pelos clientes existentes."""
    return _magic("cob", "cob_ip", _cob_lock, "Fita da mesa", on, bri, poll=poll)


def ceiling(on=None, bri=None, poll=False):
    return _magic("ceiling", "ceiling_ip", _ceiling_lock, "LED do teto", on, bri, poll=poll)


# ---------------------------------------------------------------------------
#  WS2811 - SP110E (Bluetooth). Mantém a conexão aberta numa thread própria;
#  o dongle às vezes falha, então tudo tem repetição.
# ---------------------------------------------------------------------------

WS_CH = "0000ffe1-0000-1000-8000-00805f9b34fb"
_loop = asyncio.new_event_loop()
_ws = {}          # id da fita -> {"client", "reply", "lock"}
_ws_states = {}   # id da fita -> estado publicado


def _ws_devices():
    """Fitas WS2811 configuradas. Usa ws_devices e cai em ws_mac (uma só)."""
    devs = _cfg.get("ws_devices")
    out = []
    if isinstance(devs, list):
        for i, d in enumerate(devs):
            if not isinstance(d, dict):
                continue
            mac = str(d.get("mac") or "").strip()
            if not mac:
                continue
            out.append({"id": str(d.get("id") or "ws%d" % (i + 1)),
                        "name": str(d.get("name") or "PartyLight %d" % (i + 1)),
                        "mac": mac})
    if out:
        return out
    mac = str(_cfg.get("ws_mac") or "").strip()
    return [{"id": "ws", "name": "Mesa · PC", "mac": mac}] if mac else []


def _ws_state(dev_id):
    """Estado de uma fita. A primeira usa state['ws'] para o painel não mudar."""
    devs = _ws_devices()
    if devs and dev_id == devs[0]["id"]:
        return state["ws"]
    st = _ws_states.get(dev_id)
    if st is None:
        st = {"ok": False, "on": False, "bri": 0, "rgb": [0, 0, 0], "err": "", "at": 0,
              "stale": False, "fails": 0, "pending": False}
        _ws_states[dev_id] = st
    return st


def ws_list():
    """Lista das fitas com o estado de cada uma, para o painel e o app."""
    return [{"id": d["id"], "name": d["name"], "mac": d["mac"], **_ws_state(d["id"])}
            for d in _ws_devices()]


def panel_list():
    """Luzes do setup numa lista só, para a grade 4x2 da Guition e do site.

    Orientada pelos dados: cada luz nova cadastrada (ex.: mais uma fita em
    ws_devices) entra sozinha, com as capacidades do tipo dela. Não publica
    MAC nem endereço. Luz não configurada não entra; estado sem leitura vai
    com ok=False e quem desenha não comanda nada nesse caso. As luzes Tuya
    continuam na seção própria, fora desta grade.
    """
    def item(id_, kind, name, st, bri=True, color=False, effects=False, rgb=None):
        return {"id": id_, "kind": kind, "name": name, "configured": True,
                "ok": bool(st.get("ok")), "on": bool(st.get("on")),
                "bri": st.get("bri") if bri else None,
                "rgb": list(rgb) if rgb else None, "busy": bool(st.get("busy")),
                "stale": bool(st.get("stale")), "fails": int(st.get("fails") or 0),
                "pending": bool(st.get("pending")), "at": st.get("at") or 0,
                "caps": {"power": True, "bri": bri, "color": color, "effects": effects}}
    out = [item("cob", "cob", "Mesa · consoles", state["cob"], rgb=(255, 170, 90))]
    for d in ws_list():
        out.append(item(d["id"], "ws", d["name"], d, color=True, rgb=d.get("rgb") or (0, 0, 0)))
    ceiling = state["ceiling"]
    if ceiling.get("configured"):
        out.append(item("ceiling", "ceiling", "LED do teto", ceiling, rgb=(255, 224, 160)))
    party = state.get("partylight") or {}
    if party.get("configured"):
        out.append(item("partylight", "partylight", "PartyLight", party,
                        color=True, effects=True, rgb=party.get("rgb") or (255, 140, 40)))
    return out


async def _bluez_prepare(mac, adapter):
    """Antes de conectar: liga o adaptador (alguns dongles reiniciam e voltam
    desligados) e derruba uma conexão que tenha sobrado de outro processo, porque
    a fita conectada não aparece na busca."""
    from dbus_fast import BusType, Variant
    from dbus_fast.aio import MessageBus
    bus = await MessageBus(bus_type=BusType.SYSTEM).connect()
    try:
        intro = await bus.introspect("org.bluez", "/org/bluez")
        for node in intro.nodes:
            if node.name != adapter:
                continue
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


def _ws_connect_timeout(dev_id):
    """Já houve leitura boa recente: a fita costuma responder rápido, então
    um timeout menor falha cedo sem quebrar a reconexão legítima (2 tentativas)."""
    good = _good.get("ws:" + dev_id)
    if good and time.time() - good["at"] <= STALE_MAX_AGE:
        return WS_CONNECT_TIMEOUT_RECENT
    return WS_CONNECT_TIMEOUT


async def _ws_connect(dev, adapter):
    from bleak import BleakClient
    slot = _ws.setdefault(dev["id"], {"client": None, "reply": None, "lock": None})
    c = slot["client"]
    if c and c.is_connected:
        return c
    if c:
        try:
            await c.disconnect()
        except Exception:
            pass
    try:
        await _bluez_prepare(dev["mac"], adapter)
    except Exception as e:
        log.warning("Bluetooth: %s", e)
    # Fica no dongle Realtek: o adaptador extra (PartyLight) pode virar hci0 após reiniciar.
    # O MAC vem do dispositivo (várias fitas), não mais do ws_mac global.
    def disconnected(client):
        if slot["client"] is client:
            ble_radio.record("sp110e:"+dev["id"],"queda")
    c = BleakClient(dev["mac"], timeout=_ws_connect_timeout(dev["id"]), adapter=adapter, disconnected_callback=disconnected)
    started = time.monotonic()
    slot["client"] = c
    await c.connect()
    ble_radio.record("sp110e:"+dev["id"],"conexão",seconds=time.monotonic()-started)

    def on_reply(_, data):
        f = slot["reply"]
        if f and not f.done() and len(data) >= 11:
            f.set_result(bytes(data))
    await c.start_notify(WS_CH, on_reply)
    slot["client"] = c
    log.info("WS2811 %s conectada", dev["name"])
    return c


async def _ws_do(dev, cmds, adapter):
    slot = _ws.setdefault(dev["id"], {"client": None, "reply": None, "lock": None})
    for attempt in range(WS_ATTEMPTS):
        try:
            if attempt: ble_radio.record("sp110e:"+dev["id"],"retentativa")
            c = await _ws_connect(dev, adapter)
            while cmds:
                await c.write_gatt_char(WS_CH, bytes(cmds[0]), response=True)
                cmds = cmds[1:]                # só sai da fila o que a fita confirmou
                await asyncio.sleep(.12)       # o controlador ignora rajadas
            slot["reply"] = _loop.create_future()
            await c.write_gatt_char(WS_CH, bytes([0, 0, 0, 0x10]), response=True)
            r = await asyncio.wait_for(slot["reply"], WS_REPLY_TIMEOUT)
            return {"on": r[0] == 1, "bri": round(r[3] * 100 / 255), "rgb": [r[8], r[9], r[10]]}
        except Exception as e:
            log.warning("WS2811 %s tentativa %d: %s", dev["name"], attempt + 1, e or type(e).__name__)
            old, slot["client"] = slot["client"], None
            if old:
                try:
                    await old.disconnect()
                except Exception:
                    pass
            if attempt + 1 < WS_ATTEMPTS:
                await asyncio.sleep(WS_RETRY_SLEEP)
    raise OSError("sem resposta")


async def _ws_locked(dev, cmds, scene_priority=None):
    radios = partylight.adapters()
    hint = next((n for n,v in radios.items() if v == partylight.REALTEK_VENDOR), next(iter(radios),"hci0"))
    device = "sp110e:"+dev["id"]
    power = any(frame[-1] in (0xAA,0xAB) for frame in cmds)
    replace = str(cmds[0][-1]) if len(cmds)==1 and not power else ""
    priority = ble_radio.POWER if power else ble_radio.MANUAL if cmds else ble_radio.BACKGROUND
    if scene_priority is not None and not any(frame[-1]==0xAB for frame in cmds):
        priority=scene_priority
    async with ble_radio.turn(hint,device=device,operation="energia" if power else "ajuste" if cmds else "consulta",
                              priority=priority,replace=replace,barrier=power,timeout=32) as adapter:
        try:
            return await _ws_do(dev, cmds, adapter)
        finally:
            # Limita as sessões persistentes à primeira fita e ao JBL homologados.
            first = (_ws_devices() or [dev])[0]["id"]
            slot = _ws.get(dev["id"],{})
            async def close():
                ble_radio.forget_session(device)
                client, slot["client"] = slot.get("client"), None
                if client is not None:
                    await client.disconnect()
            if slot.get("client") and (not ble_radio.persistent() or dev["id"]!=first or not ble_radio.hold_session(close)):
                await close()


def ws(on=None, bri=None, color=None, dev=None, poll=False, scene_priority=None):
    """Controla uma fita. Sem dev, usa a primeira configurada.
    poll=True cede se já há comando em andamento para a fita."""
    devs = _ws_devices()
    if not devs:
        st = _ws_state("ws")
        st.update(ok=False, err="Nenhuma fita WS2811 configurada")
        return st
    if poll and _queue_busy("ws:" + (dev or devs[0]["id"])):
        return _ws_state(dev or devs[0]["id"])
    target = next((d for d in devs if d["id"] == dev), devs[0]) if dev else devs[0]
    st = _ws_state(target["id"])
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
    started = time.monotonic()
    kind = "ws" + ("_poll" if poll else "")
    try:
        future = asyncio.run_coroutine_threadsafe(_ws_locked(target, cmds, scene_priority), _loop)
        try:
            r = future.result(WS_RESULT_TIMEOUT)
        except TimeoutError:
            future.cancel()
            raise
        _mark_ok("ws:" + target["id"], st, r)
        _record(kind, started, True)
    except ble_radio.Superseded:
        return st
    except Exception as e:
        err = "%s não respondeu no Bluetooth" % target["name"]
        _mark_fail("ws:" + target["id"], st, err)
        _record(kind, started, False, err)
        log.warning("WS2811 %s: %s", target["name"], e or type(e).__name__)
    return st


# ---------------------------------------------------------------------------
#  Cenas, regras automáticas e laço de fundo
# ---------------------------------------------------------------------------

def apply(cob_set=None, ws_set=None, ceiling_set=None, ws_dev=None, party_set=None):
    """Executa os controladores de rede em paralelo, sem esperar pelo Bluetooth."""
    threads = []
    for function, settings in ((cob, cob_set), (ceiling, ceiling_set)):
        if settings:
            thread = threading.Thread(target=function, kwargs=settings)
            threads.append(thread)
            thread.start()
    if party_set:
        thread = threading.Thread(target=party, kwargs=party_set)
        threads.append(thread)
        thread.start()
    try:
        if ws_set:
            if ws_dev:
                ws(dev=ws_dev, **ws_set)
            else:
                ws(**ws_set)
    finally:
        for thread in threads:
            thread.join()
    return state


on_scene = None      # o app.py liga aqui o que mais muda junto com a cena (LEDs do PC)


# ---------------------------------------------------------------------------
#  Comandos em segundo plano com coalescência: a rota responde "aceito" na
#  hora e só o último valor de uma rajada (bri/on/color) vai ao dispositivo.
# ---------------------------------------------------------------------------

def _flush(key):
    q = _queues[key]
    while True:
        with q["lock"]:
            settings, q["pending"] = q["pending"], None
            if settings is None:
                q["running"] = False
                q["timer"] = None
                return
        try:
            q["fn"](settings)
        except Exception:
            log.exception("luz %s: comando em segundo plano", key)


def submit(key, fn, settings, st=None):
    """Aceita um comando sem bloquear: agrupa rajadas por COALESCE_WINDOW e,
    se já há um em andamento, substitui o pendente ainda não enviado pelo
    valor mais novo. Retorna o aceite (confirmed=False até ler de volta)."""
    note_command()
    if st is not None:
        _apply_optimistic(key, st, settings)
    q = _queues.setdefault(key, {"pending": None, "running": False,
                                 "timer": None, "lock": threading.Lock(), "fn": fn})
    with q["lock"]:
        q["fn"] = fn
        q["pending"] = {**(q["pending"] or {}), **settings}
        if not q["running"] and q["timer"] is None:
            q["running"] = True
            q["timer"] = threading.Timer(COALESCE_WINDOW, _flush, args=(key,))
            q["timer"].daemon = True
            q["timer"].start()
    return {"accepted": True, "confirmed": False}


def submit_magic(dev, settings):
    return submit(dev, lambda s: _magic(
        dev, "cob_ip" if dev == "cob" else "ceiling_ip",
        _cob_lock if dev == "cob" else _ceiling_lock,
        "Fita da mesa" if dev == "cob" else "LED do teto", **s),
        settings, st=state[dev])


def submit_ws(settings, dev=None):
    devs = _ws_devices()
    target = next((d for d in devs if d["id"] == dev), devs[0]) if devs else None
    if target is None:
        return {"accepted": False, "confirmed": False}
    return submit("ws:" + target["id"],
                  lambda s: ws(dev=target["id"], **s),
                  settings, st=_ws_state(target["id"]))


def apply_async(cob_set=None, ws_set=None, ceiling_set=None, ws_dev=None, party_set=None):
    """Versão aceito-rápido de apply(): cada luz na sua fila, em paralelo."""
    accepted = False
    if cob_set:
        accepted = submit_magic("cob", cob_set)["accepted"] or accepted
    if ceiling_set:
        accepted = submit_magic("ceiling", ceiling_set)["accepted"] or accepted
    if ws_set:
        accepted = submit_ws(ws_set, dev=ws_dev)["accepted"] or accepted
    if party_set:
        party(**party_set)   # já é assíncrono por dentro (control_async)
        accepted = True
    return {"accepted": accepted, "confirmed": False}


def scene_async(name, automatic=False):
    """Cena sem bloquear a rota. None se a cena não existe."""
    s = SCENES.get(name)
    if not s:
        return None
    if on_scene:
        try:
            on_scene(name)
        except Exception as e:
            log.warning("cena %s: %s", name, e)
    accepted = False
    if s.get("cob"):
        accepted = submit_magic("cob", s["cob"])["accepted"] or accepted
    if s.get("ceiling"):
        accepted = submit_magic("ceiling", s["ceiling"])["accepted"] or accepted
    if s.get("ws"):
        settings = dict(s["ws"], scene_priority=ble_radio.NORMAL) if automatic else s["ws"]
        for d in _ws_devices():
            accepted = submit_ws(settings, dev=d["id"])["accepted"] or accepted
    return {"accepted": accepted, "confirmed": False}


def party(on=None, bri=None, color=None, pattern=None, speed=None, rear=None,
          sound=None, auracast=None, refresh=False, cfg=None):
    """Controle do grupo de PartyLight; preserva o contrato da Guition."""
    config = _party_cfg if cfg is None else cfg
    st = state["partylight"]
    if not partylight.panel(config)["configured"]:
        st.update(configured=False, ok=False, err="Sem adaptador Bluetooth compatível para o PartyLight")
        return st
    try:
        if refresh:
            partylight.refresh_async(config)
        else:
            partylight.control_async(config, on=on, bri=bri,
                                     rgb=COLORS.get(color) if isinstance(color, str) else color,
                                     pattern=pattern, speed=speed, rear=rear, sound=sound, auracast=auracast)
        st.update(partylight.panel(config))
    except (TypeError, ValueError) as e:
        st.update(ok=False, err="Parâmetro PartyLight inválido")
        log.warning("PartyLight: %s", e)
    return st


def party_refresh(cfg=None):
    """Atualiza o resumo sem abrir BLE; usa a configuração raiz nas cenas."""
    global _party_cfg
    if cfg is not None:
        _party_cfg = cfg
    try:
        state["partylight"].update(partylight.panel(_party_cfg))
        st = state["partylight"]
        # Sem anúncio novo, mantém o último estado e marca stale em vez de
        # derrubar o ok: quem decide "sem leitura" é a falha real do grupo.
        st["stale"] = bool(st.get("ok") and st.get("at")
                           and time.time() - st["at"] > STALE_MAX_AGE)
        st.setdefault("fails", 0)
        st.setdefault("pending", False)
    except Exception as e:
        log.warning("PartyLight status: %s", e or type(e).__name__)
    return state["partylight"]


def scene(name, automatic=False):
    s = SCENES.get(name)
    if s and on_scene:
        try:
            on_scene(name)
        except Exception as e:
            log.warning("cena %s: %s", name, e)
    if not s:
        return state
    if automatic and s.get("ws"):
        s={**s,"ws":{**s["ws"],"scene_priority":ble_radio.NORMAL}}
    # A cena vale para todas as fitas WS2811 configuradas.
    devs = _ws_devices()
    if s.get("ws") and len(devs) > 1:
        threads = [threading.Thread(target=ws, kwargs={"dev": d["id"], **s["ws"]}) for d in devs[1:]]
        for t in threads:
            t.start()
        try:
            ws(dev=devs[0]["id"], **s["ws"])
        finally:
            for t in threads:
                t.join()
        return apply(s["cob"], None, s.get("ceiling"))
    return apply(s["cob"], s["ws"], s.get("ceiling"))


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
                scene_async(_cfg.get("play_scene", "jogar"), automatic=True)
            was_playing = playing
            hour = get_rest_hour()
            today = time.strftime("%Y-%m-%d")
            if _cfg.get("auto_off") and hour is not None and time.localtime().tm_hour == hour and off_day != today:
                off_day = today
                log.info("luzes: horário de descanso → apagar")
                scene_async("apagar", automatic=True)
            if time.time() - last_poll > 60 and _poll_due():
                last_poll = time.time()
                cob(poll=True)
                ceiling(poll=True)
                for d in (_ws_devices() or [{"id": "ws"}]):
                    ws(dev=d["id"], poll=True)
        except Exception:
            log.exception("luzes")
        time.sleep(15)
