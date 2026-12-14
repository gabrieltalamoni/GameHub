import ast
import threading
from unittest.mock import Mock
import asyncio
import types
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))

import partylight  # noqa: E402


def fake_sysfs(root, devices):
    """Cria /sys/class/bluetooth falso: {hciN: idVendor}."""
    for name, vendor in devices.items():
        usb = Path(root, "usb", name)
        (usb / "intf").mkdir(parents=True)
        (usb / "idVendor").write_text(vendor + "\n")
        Path(root, "class", name).mkdir(parents=True)
        os.symlink(usb / "intf", Path(root, "class", name, "device"), target_is_directory=True)
    Path(root, "class", "hci0:16").mkdir(parents=True, exist_ok=True)
    return str(Path(root, "class"))


class FramesTests(unittest.TestCase):
    def test_quadros_de_cor_e_padrao(self):
        self.assertEqual(partylight.set_light_color((1, 2, 3)).hex(), "aa3309003203010203360101")
        self.assertEqual(partylight.set_light_mode(0x0D).hex(), "aa33040031010d")

    def test_apagar_usa_preto_e_brilho_zero(self):
        self.assertEqual(partylight.frames("apagar"), [partylight.set_light_mode(0x0D),
                                                       partylight.set_light_color((0, 0, 0)),
                                                       partylight.set_brightness(0)])

    def test_brilho_nativo_preserva_rgb(self):
        f = partylight.frames("noite")
        self.assertEqual(f[-2], partylight.set_light_color((255, 140, 40)))
        self.assertEqual(f[-1].hex(), "aa330400450108")
        self.assertEqual(len(f), 3)

    def test_efeitos_e_opcoes(self):
        self.assertEqual(len(partylight.PATTERNS), 20)
        f = partylight.look_frames({"on": True, "pattern": "freeze", "rgb": (0, 255, 208),
                                    "bri": 20, "speed": 51, "rear": True, "sound": False,
                                    "auracast": False})
        self.assertEqual([x.hex() for x in f], [
            "aa33040031010d", "aa330900320300ffd0360101", "aa330400450114",
            "aa330400460133", "aa330400490101", "aa130400450100", "aa1304003c0100"])

    def test_alteracao_parcial_nao_reenvia_cor(self):
        look = {"on": True, "pattern": "freeze", "rgb": (255, 0, 195), "bri": 20,
                "_changed": {"bri"}}
        self.assertEqual(partylight.look_frames(look), [bytes.fromhex("aa330400450114")])

    def test_leitura_real_capturada(self):
        p = bytes.fromhex("0031010d3203ff00c3450114460133470200003601014a140818161702090a0b0c0d191a1b1011121f202122480100490100")
        d = partylight.decode_light(p)
        self.assertEqual((d["pattern"], d["rgb"], d["bri"], d["speed"], d["rear"]),
                         ("freeze", [255, 0, 195], 20, 51, False))
        self.assertEqual(set(d["supported_patterns"]), set(partylight.PATTERNS.values()))
        with self.assertRaises(ValueError):
            partylight.decode_light(b"\x00\x32\x03\xff")

    def test_identidade_sem_mac_fixo(self):
        adv = types.SimpleNamespace(manufacturer_data={0x0ECB: bytes.fromhex("09210100000006014A01020300000000")},
                                    local_name="JBL PartyLight Stick", rssi=-54)
        a = partylight.advert_identity(types.SimpleNamespace(address="A", name=None), adv)
        b = partylight.advert_identity(types.SimpleNamespace(address="B", name=None), adv)
        self.assertEqual(a["id"], "010203")
        self.assertEqual(a["id"], b["id"])
        self.assertNotEqual(a["address"], b["address"])

    def test_dispositivo_tlv(self):
        p = bytes.fromhex("003102210932010137060102030405063c010040105254303030302d4b4f3030303030303041030006014501014a020000")
        d = partylight.decode_device(p)
        self.assertEqual(d["firmware"], "0.6.1")
        self.assertEqual(d["stage_group"], "0000")
        self.assertTrue(d["sound"])
        self.assertFalse(d["auracast"])


class ProtocolTests(unittest.IsolatedAsyncioTestCase):
    async def test_ack_e_fragmentacao(self):
        proto = partylight.Protocol()
        class Fake:
            async def write_gatt_char(self, uuid, data, response):
                self.assert_write = (uuid, response)
                proto.notify(None, bytes.fromhex("aa0002"))
                proto.notify(None, bytes.fromhex("3300"))
        f = Fake()
        await proto.request(f, bytes.fromhex("aa330400450114"))
        self.assertEqual(f.assert_write, (partylight.WRITE_UUID, False))

    async def test_ack_errado_nao_confirma(self):
        proto = partylight.Protocol()
        class Fake:
            async def write_gatt_char(self, *args, **kwargs):
                proto.notify(None, bytes.fromhex("aa0002ab00"))
                proto.notify(None, bytes.fromhex("aa00023301"))
        with self.assertRaises(OSError):
            await proto.request(Fake(), bytes.fromhex("aa330400450114"))

    async def test_sem_ack_nao_confirma(self):
        proto = partylight.Protocol()
        class Fake:
            async def write_gatt_char(self, *args, **kwargs):
                pass
        with self.assertRaises(asyncio.TimeoutError):
            await proto.request(Fake(), bytes.fromhex("aa330400450114"), timeout=0.01)


class AdapterTests(unittest.TestCase):
    def test_nunca_escolhe_o_realtek_da_fita(self):
        found = {"hci0": "0bda", "hci1": "0a12"}
        self.assertEqual(partylight.pick_adapter({}, found), "hci1")
        found = {"hci0": "0a12", "hci1": "0bda"}
        self.assertEqual(partylight.pick_adapter({}, found), "hci0")
        self.assertEqual(partylight.pick_adapter({}, {"hci0": "0bda"}), "")

    def test_adaptador_configurado_precisa_existir(self):
        self.assertEqual(partylight.pick_adapter({"partylight_adapter": "hci2"}, {"hci0": "0bda"}), "")
        self.assertEqual(partylight.pick_adapter({"partylight_adapter": "hci0"}, {"hci0": "0a12"}), "hci0")

    @unittest.skipIf(os.name == "nt", "links simbólicos de sysfs só no Linux")
    def test_le_fabricante_do_sysfs(self):
        with tempfile.TemporaryDirectory() as root:
            cls = fake_sysfs(root, {"hci0": "0bda", "hci1": "0a12"})
            self.assertEqual(partylight.adapters(cls), {"hci0": "0bda", "hci1": "0a12"})


class ApplyTests(unittest.TestCase):
    def setUp(self):
        partylight.state.update(ok=None, err="", scene="", busy=False, on=True, power_results=[])

    def test_sem_adaptador_separado_nao_conecta(self):
        with patch.object(partylight, "adapters", return_value={"hci0": "0bda"}), \
                patch.object(partylight, "_apply") as ap:
            st = partylight.apply_scene({}, "jogar")
        ap.assert_not_called()
        self.assertFalse(st["ok"])

    def test_desligado_nas_opcoes_ou_cena_desconhecida_nao_faz_nada(self):
        with patch.object(partylight, "_apply") as ap:
            partylight.apply_scene({"partylight": False}, "jogar")
            partylight.apply_scene({}, "festa")
        ap.assert_not_called()

    def test_repete_e_nunca_levanta_erro(self):
        calls = []

        async def fail(look, adapter, preferred=""):
            calls.append(adapter)
            raise OSError("caiu")
        with patch.object(partylight, "adapters", return_value={"hci1": "0a12"}), \
                patch.object(partylight, "_apply", fail), patch.object(partylight.time, "sleep"):
            st = partylight.apply_scene({}, "filme")
        self.assertEqual(calls, ["hci1"] * 3)
        self.assertFalse(st["ok"])

    def test_sucesso_registra_cena(self):
        async def ok(look, adapter, preferred=""):
            return None
        with patch.object(partylight, "adapters", return_value={"hci1": "0a12"}), patch.object(partylight, "_apply", ok):
            st = partylight.apply_scene({}, "acesas")
        self.assertTrue(st["ok"])
        self.assertEqual(st["scene"], "cena acesas")
        self.assertTrue(st["on"])

    def test_controle_parte_do_ultimo_estado(self):
        partylight.state.update(on=False, rgb=[1, 2, 3], bri=50, pattern="freeze")
        look = partylight.control_look(on=True, bri=500, pattern="festa")
        self.assertEqual(look, {"on": True, "rgb": (1, 2, 3), "bri": 100, "pattern": "freeze"})
        look = partylight.control_look(rgb=[300, -5, 9], pattern="club")
        self.assertEqual((look["rgb"], look["pattern"], look["on"]), ((255, 0, 9), "neon", False))

    def test_resumo_do_painel(self):
        with patch.object(partylight, "adapters", return_value={"hci0": "0bda", "hci1": "0a12"}):
            p = partylight.panel({})
            self.assertTrue(p["configured"])
            self.assertTrue(p["ok"])
            self.assertFalse(partylight.panel({"partylight": False})["configured"])
        with patch.object(partylight, "adapters", return_value={"hci0": "0bda"}):
            self.assertFalse(partylight.panel({})["configured"])


class ApiTests(unittest.TestCase):
    def test_rota_unica_repassa_opcoes_e_rgb(self):
        source = Path(__file__).resolve().parents[1] / "gamehub" / "app.py"
        tree = ast.parse(source.read_text())
        fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "api_lights_post")
        fn.decorator_list = []
        data = {"dev": "partylight", "color": [0, 255, 208], "speed": 32,
                "rear": True, "sound": False, "auracast": False}
        config = {"lights": {}, "partylight": True}
        party, apply = Mock(), Mock()
        namespace = {
            "request": types.SimpleNamespace(get_json=lambda **kw: data),
            "cfg": config, "lights": types.SimpleNamespace(SCENES={}, party=party, apply=apply,
                                                          note_command=Mock()),
            "store": types.SimpleNamespace(lock=threading.Lock()), "lights_out": lambda: {},
            "jsonify": lambda d: d,
            "adaptive_lights": types.SimpleNamespace(service=Mock()),
        }
        exec(compile(ast.Module(body=[fn], type_ignores=[]), str(source), "exec"), namespace)
        namespace["api_lights_post"]()
        party.assert_called_once_with(cfg=config, color=[0, 255, 208], speed=32,
                                      rear=True, sound=False, auracast=False)
        apply.assert_not_called()

    def test_rota_refresh_sem_comando_de_cor(self):
        source = Path(__file__).resolve().parents[1] / "gamehub" / "app.py"
        tree = ast.parse(source.read_text())
        fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "api_lights_post")
        fn.decorator_list = []
        config, party = {"lights": {}}, Mock()
        namespace = {"request": types.SimpleNamespace(get_json=lambda **kw: {"dev": "partylight", "refresh": True}),
                     "cfg": config, "lights": types.SimpleNamespace(SCENES={}, party=party, note_command=Mock()),
                     "store": types.SimpleNamespace(lock=threading.Lock()), "lights_out": lambda: {},
                     "jsonify": lambda d: d}
        exec(compile(ast.Module(body=[fn], type_ignores=[]), str(source), "exec"), namespace)
        namespace["api_lights_post"]()
        party.assert_called_once_with(cfg=config, refresh=True)


class PowerTests(unittest.IsolatedAsyncioTestCase):
    async def test_reune_barras_de_buscas_parciais_antes_de_apagar(self):
        from unittest.mock import AsyncMock

        devices = [(str(i), {"id": str(i), "address": "addr" + str(i)}) for i in range(4)]
        seen = []

        class Proto:
            async def request(self, client, frame, reply=0):
                if frame[1] == 0x31:
                    return bytes.fromhex("003203000000490100")
                if frame[1] == 0x11:
                    serial = ("SN" + str(client)).encode()
                    return bytes([0, 0x40, len(serial)]) + serial
                seen.append(client)

        async def connect(adapter, dev, ident, read_info=True):
            partylight._protocol = Proto()
            return dev

        scans = [devices[:2], devices[1:3], devices[2:]]
        with patch.object(partylight, "_discover", AsyncMock(side_effect=scans)) as discover, \
                patch.object(partylight, "_connect_target", side_effect=connect), \
                patch.object(partylight, "_drop", AsyncMock()), \
                patch.object(partylight.asyncio, "sleep", AsyncMock()):
            ok = await partylight._power_all({"on": False}, "hci0", expected=4)
        self.assertTrue(ok)
        self.assertEqual(discover.await_count, 3)
        self.assertEqual(set(seen), {"0", "1", "2", "3"})

    async def test_mac_rotativo_nao_conta_duas_vezes_o_mesmo_serial(self):
        from unittest.mock import AsyncMock

        devices = [(str(i), {"id": str(i), "address": "addr" + str(i)}) for i in range(4)]
        commanded = []

        class Proto:
            async def request(self, client, frame, reply=0):
                if frame[1] == 0x11:
                    serial = ("SN0" if client == "1" else "SN" + client).encode()
                    return bytes([0, 0x40, len(serial)]) + serial
                if frame[1] == 0x31:
                    return bytes.fromhex("003203000000490100")
                commanded.append(client)

        async def connect(adapter, dev, ident, read_info=True):
            partylight._protocol = Proto()
            return dev

        with patch.object(partylight, "_discover", AsyncMock(return_value=devices)), \
                patch.object(partylight, "_connect_target", side_effect=connect), \
                patch.object(partylight, "_drop", AsyncMock()), \
                patch.object(partylight.asyncio, "sleep", AsyncMock()):
            ok = await partylight._power_all({"on": False}, "hci0", expected=4)
        self.assertFalse(ok)
        self.assertNotIn("1", commanded)
        self.assertEqual(partylight.state["power_results"][-1]["missing"], 1)

    async def test_apaga_cada_barra_diretamente(self):
        from unittest.mock import AsyncMock
        devices = [(str(i), {"id": str(i), "address": "addr" + str(i)}) for i in range(4)]
        frames = {}
        class Proto:
            async def request(self, client, frame, reply=0):
                if frame[1] == 0x31:
                    return bytes.fromhex("003203000000490100")
                if frame[1] == 0x11:
                    # Serial fixo por barra: é por ele que a identidade é confirmada.
                    sn = ("SN" + str(client)).encode()
                    return bytes([0, 0x40, len(sn)]) + sn
                frames.setdefault(client, []).append(frame.hex())
        async def connect(adapter, dev, ident, read_info=True):
            partylight._protocol = Proto()
            return dev
        with patch.object(partylight, "_discover", AsyncMock(return_value=devices)), \
                patch.object(partylight, "_connect_target", side_effect=connect), \
                patch.object(partylight, "_drop", AsyncMock()), \
                patch.object(partylight.asyncio, "sleep", AsyncMock()):
            ok = await partylight._power_all({"on": False}, "hci0", expected=4)
        self.assertTrue(ok)
        self.assertEqual(len(frames), 4)
        for writes in frames.values():
            self.assertEqual(writes, ["aa33040031010d", "aa3309003203000000360101",
                                      "aa330400450100", "aa330400490100"])
        self.assertTrue(all(r["reported"] for r in partylight.state["power_results"]))
        self.assertTrue(all(r["verified"] is None for r in partylight.state["power_results"]))
        self.assertIsNone(partylight.state["verified"])

    async def test_falha_nao_interrompe_outras_barras(self):
        from unittest.mock import AsyncMock
        devices = [(str(i), {"id": str(i), "address": "addr" + str(i)}) for i in range(3)]
        touched = []
        class Proto:
            async def request(self, client, frame, reply=0):
                if frame[1] == 0x11:
                    serial = ("SN" + str(client)).encode()
                    return bytes([0, 0x40, len(serial)]) + serial
                return bytes.fromhex("003203000000490100")
        async def connect(adapter, dev, ident, read_info=True):
            touched.append(dev)
            if dev == "1":
                raise OSError("fora de alcance")
            partylight._protocol = Proto()
            return dev
        with patch.object(partylight, "_discover", AsyncMock(return_value=devices)), \
                patch.object(partylight, "_connect_target", side_effect=connect), \
                patch.object(partylight, "_drop", AsyncMock()), \
                patch.object(partylight.asyncio, "sleep", AsyncMock()):
            ok = await partylight._power_all({"on": False}, "hci0", expected=4)
        self.assertFalse(ok)
        # A barra que falha é tentada de novo sozinha antes de desistir, para não
        # ficar acesa enquanto as outras apagam.
        self.assertEqual(touched, ["0", "1", "1", "1", "2"])
        self.assertEqual(partylight.state["power_results"][-1]["missing"], 1)

    def test_desligamento_usa_operacao_de_grupo(self):
        from unittest.mock import AsyncMock
        partylight.state.update(on=True, power_results=[])
        with patch.object(partylight, "adapters", return_value={"hci0": "0a12"}), \
                patch.object(partylight, "_power_all", AsyncMock(return_value=True)) as ap:
            st = partylight.apply_scene({"partylight_expected_count": 4}, "apagar")
        ap.assert_awaited_once_with({"on": False}, "hci0", "", (), 4)
        self.assertFalse(st["on"])


class KeepConnectionTests(unittest.TestCase):
    def test_reaproveita_conexao_aberta_sem_nova_busca(self):
        class Fake:
            is_connected = True
            def __init__(self): self.writes, self.closed = [], False
            async def write_gatt_char(self, uuid, data, response=False):
                if data[1] == 0x31:
                    proto.notify(None, bytes.fromhex("aa320400450114"))
                else:
                    self.writes.append(bytes(data))
                    proto.notify(None, bytes([0xaa, 0, 2, data[1], 0]))
            async def disconnect(self): self.closed = True
        proto = partylight.Protocol()
        fake = Fake()
        partylight._client, partylight._protocol = fake, proto
        partylight._client_adapter = "hci1"
        try:
            with patch.object(partylight, "KEEP_SECONDS", 0.05):
                partylight._run(partylight._apply(partylight.SCENES["noite"], "hci1"))
                partylight._run(partylight._apply(partylight.SCENES["apagar"], "hci1"))
                self.assertEqual(fake.writes, partylight.frames("noite") + partylight.frames("apagar"))
                partylight._run(asyncio.sleep(0.2))
            self.assertTrue(fake.closed)
            self.assertIsNone(partylight._client)
        finally:
            partylight._client = None


if __name__ == "__main__":
    unittest.main()
