"""Grade de luzes: lista unificada publicada pelo Pi, só com mocks de estado."""
import copy
import importlib.util
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1] / "gamehub"
sys.path.insert(0, str(ROOT))
spec = importlib.util.spec_from_file_location("list_lights", ROOT / "lights.py")
lights = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lights)


class LightsListTests(unittest.TestCase):
    def setUp(self):
        self.old_cfg = copy.deepcopy(lights._cfg)
        self.old_state = copy.deepcopy(lights.state)
        lights._cfg.clear()
        lights.state["cob"].update(ok=True, on=True, bri=70, err="")
        lights.state["ws"].update(ok=True, on=True, bri=45, rgb=[0, 180, 170], err="")
        lights.state["ceiling"].update(configured=False, ok=False, on=False, bri=0, err="")
        lights.state["partylight"].update(configured=False, ok=False, on=False, bri=60,
                                          rgb=[255, 140, 40], busy=False, err="")

    def tearDown(self):
        lights._cfg.clear()
        lights._cfg.update(self.old_cfg)
        lights.state.clear()
        lights.state.update(self.old_state)
        lights._ws_states.clear()

    def test_luzes_atuais_sem_teto_e_sem_party(self):
        out = lights.panel_list()
        self.assertEqual([i["id"] for i in out], ["cob"])
        # Sem fita WS configurada, ela não entra; cob entra sempre.
        self.assertFalse(out[0]["caps"]["color"])
        self.assertTrue(out[0]["caps"]["bri"])

    def test_sete_luzes_com_fitas_novas_cadastradas(self):
        lights._cfg["ws_devices"] = [
            {"id": "ws", "name": "Mesa · PC", "mac": "AA:BB:CC:DD:EE:01"},
            {"id": "sala", "name": "Sala", "mac": "AA:BB:CC:DD:EE:02"},
            {"id": "quarto", "name": "Quarto", "mac": "AA:BB:CC:DD:EE:03"},
            {"id": "escritorio", "name": "Escritório", "mac": "AA:BB:CC:DD:EE:04"},
        ]
        lights.state["ceiling"].update(configured=True, ok=True, on=False, bri=35)
        lights.state["partylight"].update(configured=True, ok=True, on=True, busy=False)
        out = lights.panel_list()
        self.assertEqual(len(out), 7)  # cob + 4 fitas + teto + PartyLight
        self.assertEqual([i["name"] for i in out],
                         ["Mesa · consoles", "Mesa · PC", "Sala", "Quarto",
                          "Escritório", "LED do teto", "PartyLight"])
        fitas = [i for i in out if i["kind"] == "ws"]
        self.assertTrue(all(i["caps"]["color"] and not i["caps"]["effects"] for i in fitas))
        self.assertTrue(out[-1]["caps"]["effects"])
        self.assertNotIn("AA:BB", str(out))  # MAC nunca é publicado

    def test_estado_desconhecido_vai_sem_ok(self):
        lights._cfg["ws_mac"] = "AA:BB:CC:DD:EE:01"
        lights.state["ws"].update(ok=False, on=True)
        out = {i["id"]: i for i in lights.panel_list()}
        self.assertFalse(out["ws"]["ok"])  # quem desenha não comanda sem leitura

    def test_comando_ws_por_id_continua_aceito(self):
        # A grade manda dev=ws + ws_id; apply() já roteia para a fita certa.
        with patch.object(lights, "ws") as ws:
            lights.apply(ws_set={"on": True}, ws_dev="sala")
        ws.assert_called_once_with(dev="sala", on=True)


if __name__ == "__main__":
    unittest.main()
