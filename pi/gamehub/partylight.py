# GameHub - JBL PartyLight Stick, protocolo BLE validado em firmware 0.6.1.
# SPDX-License-Identifier: GPL-3.0-or-later
# Uma conexão GATT por vez: as barras próximas sincronizam cor, efeito e brilho.
# O endereço BLE é temporário; nunca gravá-lo como identidade permanente.

import ble_radio
import asyncio
import glob
import logging
import os
import threading
import time
from concurrent.futures import ThreadPoolExecutor

log = logging.getLogger("gamehub")

WRITE_UUID = "65786365-6c70-6f69-6e74-2e636f6d0002"
NOTIFY_UUID = "65786365-6c70-6f69-6e74-2e636f6d0001"
SYNC = 0xAA
CMD_SET_LIGHT = 0x33
PATTERNS = {
    "random": 0x08, "glitch": 0x18, "gravity": 0x16, "lightning": 0x17,
    "neon": 0x02, "loop": 0x09, "bounce": 0x0A, "trim": 0x0B,
    "switch": 0x0C, "freeze": 0x0D, "campfire": 0x19, "universe": 0x1A,
    "firefly": 0x1B, "sea": 0x10, "aurora": 0x11, "bloom": 0x12,
    "beer": 0x1F, "storm": 0x20, "float": 0x21, "sky": 0x22,
}
PATTERN_NAMES = dict(zip(PATTERNS, (
    "Aleatório", "Falha", "Gravidade", "Relâmpago", "Neon", "Repetição",
    "Salto", "Ajuste", "Mudança", "Congelar", "Fogueira", "Universo",
    "Vagalume", "Mar", "Aurora", "Florada", "Cerveja", "Tempestade", "Flutuar", "Céu")))
# Clientes antigos (Guition/Windows) ainda enviam club/custom.
ALIASES = {"club": "neon", "custom": "random", "rock": "neon", "flow": "sea",
           "ripple": "loop", "cross": "switch", "flash": "lightning"}
SETTLE_SECONDS = 2.5
REALTEK_VENDOR = "0bda"   # dongle Wi-Fi + Bluetooth da fita WS2811: nunca usar aqui

# Cenas preservadas; brilho nativo, sem modificar os canais RGB.
SCENES = {
    "jogar":  {"on": True, "pattern": "neon",   "rgb": (0, 180, 170),  "bri": 70},
    "filme":  {"on": True, "pattern": "freeze", "rgb": (30, 40, 255),  "bri": 12},
    "noite":  {"on": True, "pattern": "freeze", "rgb": (255, 140, 40), "bri": 8},
    "acesas": {"on": True, "pattern": "freeze", "rgb": (255, 140, 40), "bri": 100},
    "apagar": {"on": False},
}

state = {"configured": False, "ok": None, "adapter": "", "scene": "", "err": "", "at": 0, "busy": False,
         "on": False, "rgb": [255, 140, 40], "bri": 60, "pattern": "freeze", "speed": None, "rear": None, "sound": None, "auracast": None,
         "devices": [], "power_results": [], "scan_at": 0, "active": None, "observed": {}, "verified": None, "connected": False, "sync": "group"}
_lock = threading.Lock()


def encode(cmd, data=b""):
    return bytes([SYNC, cmd, len(data)]) + data


def _tlv_set(tag, value, cmd=CMD_SET_LIGHT):
    return encode(cmd, bytes([0, tag, len(value)]) + value)


def set_light_mode(mode):
    return _tlv_set(0x31, bytes([mode]))


def set_light_color(rgb):
    # Ordem capturada no JBL ONE.
    return encode(CMD_SET_LIGHT, bytes([0, 0x32, 3, *rgb, 0x36, 1, 1]))


def set_brightness(percent):
    return _tlv_set(0x45, bytes([percent]))


def look_frames(look):
    changed = look.get("_changed")
    result = []
    if not look["on"]:
        if changed is None or "on" in changed:
            # Algumas barras seguem acesas com preto e reportam RGB 0,0,0.
            # Brilho nativo zero apagou fisicamente a unidade testada.
            result = [set_light_mode(PATTERNS["freeze"]), set_light_color((0, 0, 0)),
                      set_brightness(0)]
    else:
        pattern = ALIASES.get(look["pattern"], look["pattern"])
        if changed is None or "pattern" in changed:
            result.append(set_light_mode(PATTERNS[pattern]))
        if changed is None or "rgb" in changed:
            result.append(set_light_color(look["rgb"]))
        if changed is None or "bri" in changed:
            result.append(set_brightness(look["bri"]))
    if look.get("speed") is not None:
        result.append(_tlv_set(0x46, bytes([look["speed"]])))
    if look.get("rear") is not None:
        result.append(_tlv_set(0x49, bytes([int(look["rear"])])))
    if look.get("sound") is not None:
        result.append(_tlv_set(0x45, bytes([int(look["sound"])]), 0x13))
    if look.get("auracast") is not None:
        result.append(_tlv_set(0x3C, bytes([int(look["auracast"])]), 0x13))
    return result


def frames(name):
    return look_frames(SCENES[name])


def parse_tlvs(payload):
    if not payload or payload[0] != 0:
        raise ValueError("Resposta JBL sem status de sucesso")
    fields, i = {}, 1
    while i < len(payload):
        if i + 2 > len(payload):
            raise ValueError("TLV incompleto")
        tag, n = payload[i:i+2]
        i += 2
        if i + n > len(payload):
            raise ValueError("TLV truncado")
        fields[tag] = payload[i:i+n]
        i += n
    return fields


def decode_light(payload):
    fields = parse_tlvs(payload)
    out = {}
    for tag, name in ((0x45, "bri"), (0x46, "speed"), (0x49, "rear")):
        if len(fields.get(tag, b"")) == 1:
            out[name] = bool(fields[tag][0]) if name == "rear" else fields[tag][0]
    if len(fields.get(0x32, b"")) == 3:
        out["rgb"] = list(fields[0x32])
    if len(fields.get(0x31, b"")) == 1:
        out["pattern"] = next((k for k, v in PATTERNS.items() if v == fields[0x31][0]), None)
    if 0x4A in fields:
        out["supported_patterns"] = list(fields[0x4A])
    return out


def decode_device(payload):
    fields = parse_tlvs(payload)
    out = {}
    if 0x40 in fields:
        out["serial"] = fields[0x40].decode("ascii", errors="replace")
    if len(fields.get(0x41, b"")) == 3:
        out["firmware"] = ".".join(str(x) for x in fields[0x41])
    if len(fields.get(0x4A, b"")) == 2:
        out["stage_group"] = fields[0x4A].hex()
    for t, name in ((0x45, "sound"), (0x3C, "auracast")):
        if len(fields.get(t, b"")) == 1:
            out[name] = bool(fields[t][0])
    return out


def advert_identity(device, adv):
    m = adv.manufacturer_data.get(0x0ECB, b"")
    name = adv.local_name or device.name or ""
    if not (m.startswith(b"\x09\x21") or "partylight stick" in name.lower()):
        return None
    # Candidato a identificador persistente, não é o MAC BLE.
    key = m[9:12].hex() if len(m) >= 12 and m.startswith(b"\x09\x21") else ""
    return {"id": key, "address": device.address, "name": name, "rssi": adv.rssi}


class Protocol:
    def __init__(self):
        self.buffer = bytearray()
        self.queue = asyncio.Queue()

    def notify(self, _sender, data):
        self.buffer.extend(data)
        while self.buffer:
            if self.buffer[0] != SYNC:
                del self.buffer[0]
                continue
            if len(self.buffer) < 3 or len(self.buffer) < 3 + self.buffer[2]:
                break
            size = 3 + self.buffer[2]
            frame = bytes(self.buffer[:size])
            del self.buffer[:size]
            self.queue.put_nowait(frame)

    async def request(self, client, frame, reply=0, timeout=4):
        while not self.queue.empty():
            self.queue.get_nowait()
        await client.write_gatt_char(WRITE_UUID, frame, response=False)
        end = asyncio.get_running_loop().time() + timeout
        while True:
            packet = await asyncio.wait_for(self.queue.get(), max(0, end - asyncio.get_running_loop().time()))
            if packet[1] == 0 and len(packet) == 5 and packet[3] == frame[1]:
                if packet[4] != 0:
                    raise OSError("JBL recusou comando %02X: %02X" % (frame[1], packet[4]))
                if reply == 0:
                    return packet[3:]
            elif reply and packet[1] == reply:
                return packet[3:]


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
    if found is None and ble_radio.configured():
        try:
            radios=ble_radio.inventory()
            hint=pick_adapter(cfg,{n:v["vendor"] for n,v in radios.items()})
            return ble_radio.resolve("jbl",hint,radios)[1]
        except ConnectionError:
            return ""
    found = adapters() if found is None else found
    wanted = str(cfg.get("partylight_adapter", "")).strip()
    if wanted:
        return wanted if wanted in found and found[wanted] != REALTEK_VENDOR else ""
    for name, vendor in found.items():
        if vendor and vendor not in (REALTEK_VENDOR, "33fa"):
            return name
    return ""


# Conexão mantida por alguns minutos depois do último comando: o primeiro comando
# procura e conecta (5-10 s); os seguintes saem na hora. Depois do tempo ocioso o
# GameHub solta o Stick, que volta a aceitar o app da JBL.
KEEP_SECONDS = 180
_loop = None
_client = None
_idle = None
_protocol = None
_client_adapter = None
_executor = ThreadPoolExecutor(max_workers=1, thread_name_prefix="partylight-actions")
_pending_lock = threading.RLock()
_pending = 0


_jobs = []
_draining = False


def _submit(fn, *args, replace="", barrier=False, priority=ble_radio.NORMAL):
    """Ordena intenções JBL antes de montar uma transação de protocolo."""
    global _pending,_draining
    with _pending_lock:
        for job in list(_jobs):
            if job["replace"] and (barrier or job["replace"]==replace):
                _jobs.remove(job)
                _pending-=1
        if len(_jobs)>=32:
            state.update(err="Fila JBL cheia",ok=False)
            return
        _jobs.append(dict(fn=fn,args=args,replace=replace,priority=priority,at=time.monotonic()))
        _pending+=1
        if not _draining:
            _draining=True
            _executor.submit(_drain_jobs)


def _drain_jobs():
    global _pending,_draining
    while True:
        with _pending_lock:
            if not _jobs:
                _draining=False
                state["busy"]=False
                return
            now=time.monotonic()
            job=min(_jobs,key=lambda j:(max(0,j["priority"]-int((now-j["at"])/ble_radio.AGING_SECONDS)),j["at"]))
            _jobs.remove(job)
        try:
            if now-job["at"]>=90:
                state.update(ok=False,err="Prazo de fila JBL excedido")
            else:
                job["fn"](*job["args"])
        except Exception:
            log.exception("Falha na operação JBL")
            state.update(ok=False,err="Resultado JBL não confirmado")
        finally:
            with _pending_lock:
                _pending-=1


def _run(coro, timeout=90):
    """Executa no laço asyncio próprio do PartyLight (a conexão vive nele)."""
    global _loop
    if _loop is None:
        _loop = asyncio.new_event_loop()
        threading.Thread(target=_loop.run_forever, name="partylight", daemon=True).start()
    future = asyncio.run_coroutine_threadsafe(coro, _loop)
    try:
        return future.result(timeout)
    except TimeoutError:
        future.cancel()
        raise


async def _drop():
    global _client, _protocol, _client_adapter
    client, _client = _client, None
    _protocol, _client_adapter = None, None
    state["connected"] = False
    ble_radio.forget_session("jbl")
    if client is not None:
        try:
            await client.disconnect()
        except Exception:
            pass


async def _idle_drop(adapter):
    await asyncio.sleep(KEEP_SECONDS)
    async with ble_radio.turn(adapter,device="jbl",operation="liberar sessão",priority=ble_radio.BACKGROUND):
        await _drop()
    log.info("PartyLight: conexão liberada")


async def _discover(adapter, preferred=""):
    from bleak import BleakScanner
    found = await BleakScanner.discover(timeout=5, return_adv=True, adapter=adapter)
    candidates = [(device, ident) for device, adv in found.values()
                  if (ident := advert_identity(device, adv)) is not None]
    candidates.sort(key=lambda x: (x[1]["id"] == preferred if preferred else False,
                                   (x[1]["rssi"] if x[1]["rssi"] is not None else -127)), reverse=True)
    # O mesmo identificador anunciado pode aparecer com dois MACs durante uma rotação.
    unique, seen = [], set()
    for device, ident in candidates:
        key = ident["id"] or ident["address"]
        if key not in seen:
            unique.append((device, ident))
            seen.add(key)
    state["devices"] = [ident for _, ident in unique]
    state["scan_at"] = int(time.time())
    return unique


async def _connect_target(adapter, device, ident, read_info=True):
    global _client, _protocol, _client_adapter
    from bleak import BleakClient
    closing_client = lambda client: ble_radio.record("jbl","queda") if client is _client else None
    client = BleakClient(device, timeout=15, adapter=adapter, disconnected_callback=closing_client)
    try:
        started=time.monotonic()
        await client.connect()
        ble_radio.record("jbl","conexão",seconds=time.monotonic()-started)
        proto = Protocol()
        await client.start_notify(NOTIFY_UUID, proto.notify)
        await asyncio.sleep(SETTLE_SECONDS)
        _client, _protocol, _client_adapter = client, proto, adapter
        state["active"] = ident.copy()
        state["connected"] = True
        if read_info:
            state.update(sound=None, auracast=None)
            try:
                info = decode_device(await proto.request(client, encode(0x11), 0x12))
                state["active"].update(info)
                for k in ("sound", "auracast"):
                    if k in info:
                        state[k] = info[k]
            except (OSError, ValueError, asyncio.TimeoutError):
                log.warning("PartyLight: informações do produto indisponíveis")
        return client
    except BaseException:
        try:
            await client.disconnect()
        except Exception:
            pass
        raise


async def _connect(adapter, preferred="", allowed=()):
    if _client is not None and _client.is_connected and _client_adapter == adapter and (
            not allowed or (state.get("active") or {}).get("id") in allowed):
        return _client
    await _drop()
    candidates = await _discover(adapter, preferred)
    if allowed:
        candidates = [(d, i) for d, i in candidates if i["id"] in allowed]
    state["active"] = None
    if not candidates:
        raise OSError("Nenhum PartyLight Stick anunciou")
    last = None
    for device, ident in candidates[:4]:
        try:
            return await _connect_target(adapter, device, ident)
        except Exception as e:
            last = e
    raise OSError("Não foi possível conectar a nenhuma barra") from last


async def _power_all(look, adapter, preferred="", allowed=(), expected=0):
    async with ble_radio.turn(adapter,device="jbl",operation="energia do grupo",priority=ble_radio.POWER,barrier=True) as adapter:
        result=await _power_all_owned(look, adapter, preferred, allowed, expected)
        if not result:
            ble_radio.mark_partial()
        return result


async def _power_all_owned(look, adapter, preferred="", allowed=(), expected=0):
    """Preto não se propaga de forma confiável: endereçar uma barra por vez.
    Não mantém múltiplas conexões nem retransmite a cena a cada consulta HTTP.
    """
    global _idle
    if _idle is not None:
        _idle.cancel()
    await _drop()
    previous = {item["id"] for item in state.get("devices", []) if item.get("id")}
    state.update(power_results=[], observed={}, verified=None)
    # Uma busca de 5 s pode ver só parte do grupo. Unir anúncios por identidade
    # antes de começar a apagar, inclusive os vistos em buscas anteriores.
    target = max(expected, len(allowed), len(previous))
    # O ID do anúncio ajuda a encontrar candidatos, mas só o serial lido via
    # GATT identifica definitivamente uma barra. Não eliminar MACs rotativos
    # de buscas diferentes antes dessa leitura.
    by_address = {}
    for _ in range(3):
        for device, ident in await _discover(adapter, preferred):
            if not allowed or ident["id"] in allowed:
                by_address[ident["address"]] = (device, ident)
        if len(by_address) >= target and by_address:
            break
    candidates = list(by_address.values())
    state["devices"] = [ident for _, ident in candidates]
    if not candidates:
        raise OSError("Nenhum PartyLight Stick do grupo anunciou")
    results = []
    try:
        # _changed não se aplica à transição de energia de todo o grupo.
        direct = {k: v for k, v in look.items() if k != "_changed"}
        if not direct["on"]:
            # Apagamento é visual (não desligamento elétrico); garantir frente e traseira.
            direct["rear"] = False
        elif direct.get("rear") is None and state.get("rear") is not None:
            direct["rear"] = state["rear"]
        frames = look_frames(direct)
        seen = set()
        for device, ident in candidates:
            result = {"id": ident["id"], "address": ident["address"], "ok": False, "verified": None,
                      "requested_on":look["on"], "attempted_frames":0, "acked_frames":0, "physical":None}
            serial = ""
            duplicate = False
            # Uma barra que estoura o tempo não pode ficar acesa enquanto as
            # outras apagam: tentar de novo, sozinha, antes de desistir.
            for attempt in range(3):
                result["attempts"]=attempt+1
                if attempt: ble_radio.record("jbl","retentativa")
                try:
                    client = await _connect_target(adapter, device, ident, read_info=False)
                    # O endereço BLE rotaciona a cada liga/desliga. Confirmar a
                    # identidade pelo serial antes de comandar: sem isso o mesmo
                    # stick recebe o comando várias vezes e os outros ficam acesos.
                    serial = ""
                    try:
                        info = decode_device(await _protocol.request(client, encode(0x11), 0x12))
                        serial = info.get("serial") or ""
                        result["serial"] = serial
                    except (OSError, ValueError, asyncio.TimeoutError):
                        raise OSError("Serial não pôde ser lido; comando não enviado")
                    if not serial:
                        raise OSError("Serial ausente; comando não enviado")
                    if serial and serial in seen:
                        # Outro MAC da mesma barra; já recebeu o comando.
                        duplicate = True
                        await _drop()
                        break
                    for frame in frames:
                        result["attempted_frames"]+=1
                        await _protocol.request(client, frame)
                        result["acked_frames"]+=1
                        await asyncio.sleep(0.15)
                    result["ok"] = True
                    if serial:
                        seen.add(serial)
                    result.pop("err", None)
                    try:
                        observed = decode_light(await _protocol.request(client, encode(0x31), 0x32))
                        result["observed"] = observed
                        desired = list(direct["rgb"]) if direct["on"] else [0, 0, 0]
                        reported = observed.get("rgb") == desired
                        if not direct["on"]:
                            reported &= observed.get("rear") is False
                        elif direct.get("rear") is not None:
                            reported &= observed.get("rear") == direct["rear"]
                        # O grupo replica o estado GATT entre barras. A leitura
                        # não prova que esta unidade apagou fisicamente.
                        result["reported"] = reported
                        if not reported:
                            result["ok"] = False
                            result["err"] = "Estado reportado diferente"
                    except (OSError, ValueError, asyncio.TimeoutError):
                        result["err"] = "ACK recebido; leitura não disponível"
                    break
                except Exception as e:
                    result["err"] = str(e) or type(e).__name__
                    await _drop()
                    if attempt < 2:
                        # O endereço BLE do stick rotaciona: o que veio do scan
                        # pode não existir mais. Renovar antes de tentar de novo.
                        await asyncio.sleep(1.0)
                        try:
                            fresh = await _discover(adapter, preferred)
                            for dev2, id2 in fresh:
                                if id2["id"] == ident["id"]:
                                    device, ident = dev2, id2
                                    result["address"] = id2["address"]
                                    break
                        except Exception:
                            pass
            if duplicate:
                continue
            results.append(result)
            state["power_results"] = list(results)
            await _drop()
        missing = max(0, target - len(results)) if target else 0
        if missing:
            results.append({"ok": False, "verified": None, "missing": missing,
                            "err": "Barras esperadas não encontradas"})
        state["power_results"] = list(results)
        # Só declarar sucesso do grupo se todas as barras detectadas responderam.
        state["verified"] = None  # depende de confirmação visual do grupo
        return all(r["ok"] for r in results)
    finally:
        await _drop()


async def _apply(look, adapter, preferred="", allowed=()):
    async with ble_radio.turn(adapter,device="jbl",operation="ajuste",priority=ble_radio.MANUAL) as adapter:
        return await _apply_owned(look, adapter, preferred, allowed)


async def _apply_owned(look, adapter, preferred="", allowed=()):
    global _idle
    if _idle is not None:
        _idle.cancel()
    try:
        client = await _connect(adapter, preferred, allowed)
        for frame in look_frames(look):
            await _protocol.request(client, frame)
            await asyncio.sleep(0.15)
        # Não confundir ACK com alteração visual; leitura confirma estado reportado.
        state["observed"] = {}
        state["verified"] = None
        try:
            state["observed"] = decode_light(await _protocol.request(client, encode(0x31), 0x32))
            expected = {k: list(look[k]) if k == "rgb" else look[k]
                        for k in ("rgb", "bri", "pattern", "speed", "rear")
                        if k in look and (look.get("_changed") is None or k in look["_changed"])}
            if not look["on"]:
                expected = {"rgb": [0, 0, 0]} if look.get("_changed") is None or "on" in look["_changed"] else {}
            if any(k in look for k in ("sound", "auracast")):
                info = decode_device(await _protocol.request(client, encode(0x11), 0x12))
                state["active"].update(info)
                for k in ("sound", "auracast"):
                    if k in info:
                        state["observed"][k] = info[k]
                    if k in look:
                        expected[k] = look[k]
            if expected:
                state["verified"] = all(state["observed"].get(k) == v for k, v in expected.items())
        except (OSError, ValueError, asyncio.TimeoutError):
            log.warning("PartyLight: comandos aceitos, leitura do estado indisponível")
    except Exception:
        await _drop()
        raise
    finally:
        if not ble_radio.performance_allowed(adapter) or not ble_radio.hold_session(_drop):
            await _drop()
        else:
            _idle = asyncio.get_running_loop().create_task(_idle_drop(adapter))


def apply_look(cfg, look, label, tries=3):
    """Aplica um visual no Stick (bloqueia; chame numa thread). Nunca levanta erro."""
    if cfg.get("partylight") is False:
        return state
    state["requested"]={k:v for k,v in look.items() if k!="_changed"}
    adapter = pick_adapter(cfg)
    state.update(configured=bool(adapter), adapter=adapter)
    if not adapter:
        state.update(ok=False, err="Sem adaptador Bluetooth compatível para o PartyLight", busy=False)
        return state
    with _lock:
        state["busy"] = True
        last = None
        try:
            for attempt in range(tries):
                try:
                    preferred = str(cfg.get("partylight_preferred_id", "")).lower()
                    power_off = not look["on"] and (look.get("_changed") is None or "on" in look["_changed"])
                    power_on = look["on"] and (not state["on"] or any(
                        r.get("ok") is False for r in state["power_results"]))
                    ids = cfg.get("partylight_ids") or []
                    allowed = tuple(str(k).lower() for k in ids) if isinstance(ids, list) else ()
                    if power_off or power_on:
                        expected = max(0, int(cfg.get("partylight_expected_count") or 0))
                        success = _run(_power_all(look, adapter, preferred, allowed, expected),
                                       timeout=180)
                        if not success:
                            state.update(ok=False, on=look["on"], err="PartyLight: operação parcial; consulte o resultado de cada barra",
                                         at=int(time.time()), scene=label)
                            return state
                    else:
                        _run(_apply(look, adapter, preferred, allowed) if allowed else _apply(look, adapter, preferred))
                    state.update(ok=True, scene=label, err="", at=int(time.time()), on=look["on"])
                    if look["on"]:
                        state.update(rgb=list(look["rgb"]), bri=look["bri"], pattern=look["pattern"])
                    for key in ("speed", "rear", "sound", "auracast"):
                        if look.get(key) is not None:
                            state[key] = look[key]
                    log.info("PartyLight: %s (%s)", label, adapter)
                    return state
                except Exception as e:
                    last = e
                    log.warning("PartyLight tentativa %d: %s", attempt + 1, e or type(e).__name__)
                    if power_off or power_on:
                        break  # o grupo já faz retentativas por serial
                    time.sleep(2**attempt)
            state.update(ok=False, observed={}, verified=None, err="PartyLight não respondeu ou recusou o comando Bluetooth")
            log.warning("PartyLight: %s", last)
        finally:
            state["busy"] = False
    return state


def apply_scene(cfg, name, tries=3):
    if name not in SCENES:
        return state
    return apply_look(cfg, SCENES[name], "cena " + name, tries)


def scene_async(cfg, name):
    _submit(apply_scene, cfg, name, barrier=True,priority=ble_radio.POWER if name=="apagar" else ble_radio.NORMAL)


def control_look(on=None, rgb=None, bri=None, pattern=None, speed=None, rear=None,
                 sound=None, auracast=None):
    """Visual pedido; parâmetros opcionais só são escritos se solicitados."""
    look = {"on": state["on"] if on is None else bool(on), "rgb": tuple(state["rgb"]),
            "bri": state["bri"], "pattern": state["pattern"]}
    if isinstance(rgb, (tuple, list)) and len(rgb) == 3:
        look["rgb"] = tuple(max(0, min(255, int(c))) for c in rgb)
    if bri is not None:
        look["bri"] = max(3, min(100, int(bri)))
    if isinstance(pattern, str):
        pattern = ALIASES.get(pattern, pattern)
        if pattern in PATTERNS:
            look["pattern"] = pattern
    if speed is not None:
        look["speed"] = max(0, min(100, int(speed)))
    for k, value in (("rear", rear), ("sound", sound), ("auracast", auracast)):
        if value is not None:
            look[k] = bool(value)
    return look


def control_async(cfg, **kw):
    look = control_look(**kw)  # valida antes de enfileirar
    if cfg.get("partylight") is False:
        return look
    state["busy"] = True
    def work():
        # Recalcula após as ações anteriores; ajustes rápidos não perdem parâmetros.
        current = control_look(**kw)
        if current["on"] == state["on"] and not (kw.get("on") is True and not any(v is not None for k, v in kw.items() if k != "on")):
            current["_changed"] = {k for k, v in kw.items() if v is not None}
            if current["on"]:
                current["_changed"].discard("on")
        apply_look(cfg, current, "controle")
    fields=tuple(sorted(k for k,v in kw.items() if v is not None))
    _submit(work,replace=fields if "on" not in fields else "",barrier="on" in fields,
            priority=ble_radio.POWER if fields==("on",) or kw.get("on") is False else ble_radio.MANUAL)
    return look


async def _inspect(adapter, preferred):
    async with ble_radio.turn(adapter,device="jbl",operation="consulta",priority=ble_radio.BACKGROUND) as adapter:
        return await _inspect_owned(adapter, preferred)


async def _inspect_owned(adapter, preferred):
    global _idle
    if _idle is not None:
        _idle.cancel()
    try:
        await _drop()
        client = await _connect(adapter, preferred)
        state["observed"] = decode_light(await _protocol.request(client, encode(0x31), 0x32))
        obs = state["observed"]
        state["verified"] = None
        if "rgb" in obs:
            # Uma barra só não decide o estado do grupo: depois de uma operação
            # parcial, a leitura de uma barra acesa não pode reverter o "apagado".
            partial = any(not r.get("ok") for r in (state.get("power_results") or []))
            if not partial:
                state["on"] = any(obs["rgb"])
                if state["on"]:
                    state["rgb"] = obs["rgb"]
        for k in ("bri", "pattern", "speed", "rear"):
            if obs.get(k) is not None and (k != "pattern" or state["on"]):
                state[k] = obs[k]
    finally:
        if not ble_radio.performance_allowed(adapter) or not ble_radio.hold_session(_drop):
            await _drop()
        else:
            _idle = asyncio.get_running_loop().create_task(_idle_drop(adapter))


def refresh_async(cfg):
    if cfg.get("partylight") is False:
        return
    state["busy"] = True
    def work():
        with _lock:
            try:
                adapter = pick_adapter(cfg)
                if not adapter:
                    raise OSError("Sem adaptador Bluetooth compatível")
                _run(_inspect(adapter, str(cfg.get("partylight_preferred_id", "")).lower()))
                state.update(ok=True, err="", at=int(time.time()), adapter=adapter)
            except Exception as e:
                state.update(ok=False, err="Não foi possível consultar as barras", observed={}, verified=None)
                log.warning("PartyLight consulta: %s", e or type(e).__name__)
            finally:
                state["busy"] = False
    _submit(work, replace="consulta",priority=ble_radio.BACKGROUND)


def status():
    with _pending_lock:
        busy = bool(_pending or state["busy"])
    return {**state, "busy": busy, "patterns": PATTERN_NAMES.copy()}


def panel(cfg):
    """Resumo para a Guition: aparece quando há adaptador separado; ok só é falso após uma falha real."""
    st = status()
    st["configured"] = cfg.get("partylight") is not False and bool(pick_adapter(cfg))
    st["ok"] = st["ok"] is not False
    return st
