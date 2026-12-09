# GameHub para Windows - JBL PartyLight Stick por Bluetooth LE
# SPDX-License-Identifier: GPL-3.0-or-later
#
# O Stick nao tem HTTP nem API publica: fala BLE proprietario no servico
# "excelpoint.com". Os frames abaixo seguem o protocolo documentado em
# https://github.com/pauci/ha-jbl-partybox e foram conferidos no aparelho real.
#
# O endereco BLE rotaciona, entao a busca e sempre por nome. O aparelho atende
# um cliente por vez e ignora os primeiros ~2 s depois de conectar.

import asyncio

from bleak import BleakClient, BleakScanner

SERVICE_UUID = "65786365-6c70-6f69-6e74-2e636f6d0000"
WRITE_UUID = "65786365-6c70-6f69-6e74-2e636f6d0002"
NOTIFY_UUID = "65786365-6c70-6f69-6e74-2e636f6d0001"

SYNC = 0xAA
CMD_REQ_DEV_INFO = 0x11
CMD_RET_DEV_INFO = 0x12
CMD_REQ_LIGHT = 0x31
CMD_RET_LIGHT = 0x32
CMD_SET_LIGHT = 0x33

TLV_DEV_PRODUCT = 0x31
TLV_DEV_MAC = 0x37
TLV_DEV_AURACAST = 0x3C
TLV_DEV_SERIAL = 0x40
TLV_DEV_FIRMWARE = 0x41

TLV_LIGHT_MODE = 0x31
TLV_LIGHT_COLOR = 0x32
TLV_LIGHT_CUSTOM = 0x36
TLV_LIGHT_MODES = 0x4A
TLV_LIGHT_ON = 0x99

PATTERNS = {
    0x01: "rock", 0x02: "neon", 0x03: "club", 0x04: "flow", 0x05: "ripple",
    0x06: "cross", 0x07: "flash", 0x08: "custom", 0x09: "loop", 0x0A: "bounce",
    0x0B: "trim", 0x0C: "switch", 0x0D: "freeze",
}
PATTERN_BY_NAME = {v: k for k, v in PATTERNS.items()}

SETTLE_SECONDS = 2.5
"""O aparelho descarta comandos logo apos conectar."""

# Cenas do GameHub traduzidas para o Stick. O brilho escala a cor, porque o
# aparelho nao tem brilho proprio. Seguem a mesma intencao de lights.py no Pi.
SCENES = {
    "jogar":  {"on": True, "pattern": "club",   "rgb": (0, 180, 170),   "bri": 70},
    "filme":  {"on": True, "pattern": "freeze", "rgb": (30, 40, 255),   "bri": 12},
    "noite":  {"on": True, "pattern": "freeze", "rgb": (255, 140, 40),  "bri": 8},
    "acesas": {"on": True, "pattern": "freeze", "rgb": (255, 140, 40),  "bri": 100},
    "apagar": {"on": False},
}


class PartylightError(Exception):
    pass


def encode(cmd, data=b""):
    return bytes([SYNC, cmd, len(data)]) + data


def decode(buf):
    """Separa uma notificacao em quadros (cmd, dados)."""
    frames = []
    i = 0
    while i + 3 <= len(buf) and buf[i] == SYNC:
        cmd = buf[i + 1]
        length = buf[i + 2]
        start = i + 3
        frames.append((cmd, bytes(buf[start:start + length])))
        i = start + length
    return frames


def parse_tlv(data):
    """TLVs das respostas vem precedidos do indice do dispositivo (00)."""
    out = {}
    i = 1 if data[:1] == b"\x00" else 0
    while i + 2 <= len(data):
        tag, length = data[i], data[i + 1]
        if i + 2 + length > len(data):
            break
        out[tag] = data[i + 2:i + 2 + length]
        i += 2 + length
    return out


def _tlv_set(cmd, tag, value):
    return encode(cmd, bytes([0, tag, len(value)]) + value)


def set_light_on(on):
    return _tlv_set(CMD_SET_LIGHT, TLV_LIGHT_ON, bytes([1 if on else 0]))


def set_light_mode(mode):
    return _tlv_set(CMD_SET_LIGHT, TLV_LIGHT_MODE, bytes([mode]))


def set_light_color(rgb):
    data = bytes([0, TLV_LIGHT_CUSTOM, 1, 1, TLV_LIGHT_COLOR, 3, *rgb])
    return encode(CMD_SET_LIGHT, data)


def scale(rgb, percent):
    """O Stick nao tem brilho proprio: o brilho escala a cor."""
    p = max(0, min(100, int(percent)))
    return tuple(max(0, min(255, round(c * p / 100))) for c in rgb)


def _alvo(device, adv):
    return "partylight" in ((device.name or adv.local_name or "").lower())


class Partylight:
    def __init__(self, timeout=20.0):
        self.timeout = timeout
        self._client = None
        self._notify = []

    @property
    def connected(self):
        return self._client is not None and self._client.is_connected

    async def connect(self, tentativas=4):
        device = None
        for _ in range(tentativas):
            device = await BleakScanner.find_device_by_filter(_alvo, timeout=self.timeout)
            if device is not None:
                break
            await asyncio.sleep(2.0)
        if device is None:
            raise PartylightError("PartyLight Stick nao anunciou")
        ultimo = None
        for _ in range(3):
            client = BleakClient(device, timeout=40.0)
            try:
                await client.connect()
            except Exception as e:
                ultimo = e
                await asyncio.sleep(1.5)
                continue
            if not client.is_connected:
                ultimo = PartylightError("conexao nao estabelecida")
                await asyncio.sleep(1.5)
                continue
            self._client = client
            self._notify = []

            def on_notify(_sender, data):
                self._notify.append(bytes(data))

            await client.start_notify(NOTIFY_UUID, on_notify)
            await asyncio.sleep(SETTLE_SECONDS)
            return device.address
        raise PartylightError("nao foi possivel conectar: %s" % ultimo)

    async def disconnect(self):
        if self._client is None:
            return
        try:
            await self._client.stop_notify(NOTIFY_UUID)
        except Exception:
            pass
        try:
            await self._client.disconnect()
        except Exception:
            pass
        self._client = None

    async def _ask(self, frame, expect, timeout=6.0):
        if not self.connected:
            raise PartylightError("sem conexao")
        self._notify = []
        await self._client.write_gatt_char(WRITE_UUID, frame, response=True)
        loop = asyncio.get_running_loop()
        fim = loop.time() + timeout
        while loop.time() < fim:
            for raw in list(self._notify):
                for cmd, data in decode(raw):
                    if cmd == expect:
                        return data
            await asyncio.sleep(0.1)
        raise PartylightError("sem resposta para %s" % frame.hex())

    async def read_device(self):
        data = await self._ask(encode(CMD_REQ_DEV_INFO), CMD_RET_DEV_INFO)
        tlv = parse_tlv(data)
        return {
            "product_id": tlv.get(TLV_DEV_PRODUCT, b"").hex(),
            "mac": ":".join("%02x" % b for b in tlv.get(TLV_DEV_MAC, b"")),
            "serial": tlv.get(TLV_DEV_SERIAL, b"").decode("ascii", "replace"),
            "firmware": tlv.get(TLV_DEV_FIRMWARE, b"").decode("ascii", "replace"),
            "auracast": bool(tlv.get(TLV_DEV_AURACAST, b"\x00")[0]),
        }

    async def read_light(self):
        data = await self._ask(encode(CMD_REQ_LIGHT), CMD_RET_LIGHT)
        tlv = parse_tlv(data)
        cor = tlv.get(TLV_LIGHT_COLOR, b"")
        modos = tlv.get(TLV_LIGHT_MODES, b"")
        rgb = tuple(cor[:3]) if len(cor) >= 3 else None
        # O Stick nao reporta o TLV 0x99: "on" fica desconhecido em vez de
        # inventado. "lit" vem da cor, que e o que o aparelho informa.
        ligado = bool(tlv[TLV_LIGHT_ON][0]) if TLV_LIGHT_ON in tlv else None
        return {
            "on": ligado,
            "lit": None if rgb is None else rgb != (0, 0, 0),
            "pattern": PATTERNS.get(tlv.get(TLV_LIGHT_MODE, b"\x00")[0], "?"),
            "pattern_id": tlv.get(TLV_LIGHT_MODE, b"\x00")[0],
            "rgb": rgb,
            "custom": bool(tlv.get(TLV_LIGHT_CUSTOM, b"\x00")[0]),
            "patterns_available": [PATTERNS.get(m, hex(m)) for m in modos],
        }

    async def _send(self, frame):
        if not self.connected:
            raise PartylightError("sem conexao")
        await self._client.write_gatt_char(WRITE_UUID, frame, response=True)
        await asyncio.sleep(0.35)

    async def set_on(self, on):
        """Ligar usa o TLV 0x99; apagar usa preto, porque o Stick ignora 0x99=0."""
        if on:
            await self._send(set_light_on(True))
            atual = await self.read_light()
            if atual.get("rgb") == (0, 0, 0):
                await self.set_color((255, 255, 255), 100)
        else:
            await self.set_color((0, 0, 0), 100)

    async def set_color(self, rgb, brightness=100):
        await self._send(set_light_color(scale(rgb, brightness)))

    async def set_pattern(self, nome):
        if nome not in PATTERN_BY_NAME:
            raise PartylightError("padrao desconhecido: %s" % nome)
        await self._send(set_light_mode(PATTERN_BY_NAME[nome]))

    async def apply_scene(self, nome):
        """Aplica uma cena do GameHub. Devolve o que foi enviado."""
        if nome not in SCENES:
            raise PartylightError("cena desconhecida: %s" % nome)
        cena = SCENES[nome]
        if not cena["on"]:
            await self.set_on(False)
            return {"scene": nome, "on": False}
        await self._send(set_light_on(True))
        await self.set_pattern(cena["pattern"])
        await self.set_color(cena["rgb"], cena["bri"])
        return {"scene": nome, "on": True, "pattern": cena["pattern"],
                "rgb": scale(cena["rgb"], cena["bri"]), "bri": cena["bri"]}


async def apply_scene(nome, tentativas=4):
    """Conecta, aplica a cena e desconecta. Falha sem derrubar quem chamou."""
    luz = Partylight()
    try:
        await luz.connect(tentativas=tentativas)
        return await luz.apply_scene(nome)
    finally:
        await luz.disconnect()


async def _demo():
    luz = Partylight()
    try:
        addr = await luz.connect()
        print("conectado em", addr)
        print("aparelho:", await luz.read_device())
        print("luz antes:", await luz.read_light())
        await luz.set_pattern("freeze")
        await luz.set_color((198, 255, 0), 100)
        await asyncio.sleep(0.5)
        print("luz depois:", await luz.read_light())
    finally:
        await luz.disconnect()


if __name__ == "__main__":
    asyncio.run(_demo())
