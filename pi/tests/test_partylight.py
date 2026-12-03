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
        self.assertEqual(partylight.set_light_color((1, 2, 3)).hex(), "aa3309003601013203010203")
        self.assertEqual(partylight.set_light_mode(0x0D).hex(), "aa33040031010d")

    def test_apagar_usa_preto(self):
        self.assertEqual(partylight.frames("apagar"), [partylight.set_light_color((0, 0, 0))])

    def test_brilho_escala_a_cor(self):
        f = partylight.frames("noite")
        self.assertEqual(f[-1], partylight.set_light_color(partylight.scale((255, 140, 40), 8)))
        self.assertEqual(len(f), 2)
        self.assertNotIn(partylight.set_light_on(True), f)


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
        partylight.state.update(ok=None, err="", scene="", busy=False)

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

        async def fail(look, adapter):
            calls.append(adapter)
            raise OSError("caiu")
        with patch.object(partylight, "adapters", return_value={"hci1": "0a12"}), \
                patch.object(partylight, "_apply", fail), patch.object(partylight.time, "sleep"):
            st = partylight.apply_scene({}, "filme")
        self.assertEqual(calls, ["hci1"] * 3)
        self.assertFalse(st["ok"])

    def test_sucesso_registra_cena(self):
        async def ok(look, adapter):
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
        self.assertEqual((look["rgb"], look["pattern"], look["on"]), ((255, 0, 9), "club", False))

    def test_resumo_do_painel(self):
        with patch.object(partylight, "adapters", return_value={"hci0": "0bda", "hci1": "0a12"}):
            p = partylight.panel({})
            self.assertTrue(p["configured"])
            self.assertTrue(p["ok"])
            self.assertFalse(partylight.panel({"partylight": False})["configured"])
        with patch.object(partylight, "adapters", return_value={"hci0": "0bda"}):
            self.assertFalse(partylight.panel({})["configured"])


class KeepConnectionTests(unittest.TestCase):
    def test_reaproveita_conexao_aberta_sem_nova_busca(self):
        class Fake:
            is_connected = True
            def __init__(self): self.writes, self.closed = [], False
            async def write_gatt_char(self, uuid, data, response=True): self.writes.append(bytes(data))
            async def disconnect(self): self.closed = True
        fake = Fake()
        partylight._client = fake
        try:
            with patch.object(partylight, "KEEP_SECONDS", 0.05):
                partylight._run(partylight._apply(partylight.SCENES["noite"], "hci1"))
                partylight._run(partylight._apply(partylight.SCENES["apagar"], "hci1"))
                self.assertEqual(fake.writes, partylight.frames("noite") + partylight.frames("apagar"))
                partylight._run(__import__("asyncio").sleep(0.2))
            self.assertTrue(fake.closed)
            self.assertIsNone(partylight._client)
        finally:
            partylight._client = None


if __name__ == "__main__":
    unittest.main()
