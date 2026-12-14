"""Estimativa de energia: integração, dupla contagem, sessões e validação.

Nenhum dispositivo real é acionado: estados são dicionários simulados."""
import sys
import tempfile
import unittest
from datetime import datetime, timezone
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import energy_estimate as ee
import energy_history
import store


def ts(text):
    return datetime.fromisoformat(text).replace(tzinfo=timezone.utc).timestamp()


# 2026-12-13 15:00 UTC = 12:00 em São Paulo.
T0 = ts("2026-12-13T15:00:00")


def pc_state(on=True, gaming=False, reliable=True):
    return {"pc": {"name": "PC", "kind": "pc", "on": on if reliable else None,
                   "reliable": reliable, "gaming": gaming}}


class EnergyEstimateTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.path = str(Path(self.folder.name) / "energy-estimate.json")
        self.svc = ee.EnergyEstimate(self.path)

    def tearDown(self):
        self.folder.cleanup()

    def test_perfil_padrao_generico_a_calibrar(self):
        snap = self.svc.snapshot(pc_state(), tarifa=1.0, now=T0)
        dev = snap["estimated"]["devices"][0]
        self.assertEqual(dev["watts_on"], 150)
        self.assertFalse(dev["calibrated"])
        self.assertEqual(dev["room"], "Setup")
        self.assertIn("a calibrar", snap["estimated"]["note"])

    def test_integra_kwh_com_dt_limitado(self):
        self.svc.sample(pc_state(), now=T0)
        self.svc.sample(pc_state(), now=T0 + 3600)     # 1 h, mas teto de 900 s
        snap = self.svc.snapshot(pc_state(), tarifa=2.0, now=T0 + 3600)
        esperado = 150 * ee.MAX_DT / 3600000           # 0,0375 kWh
        self.assertAlmostEqual(snap["estimated"]["today_kwh"], esperado, places=4)
        self.assertAlmostEqual(snap["estimated"]["today_cost"], esperado * 2, places=2)
        self.assertAlmostEqual(snap["estimated"]["month_kwh"], esperado, places=4)

    def test_primeira_amostra_nao_integra(self):
        self.svc.sample(pc_state(), now=T0)
        snap = self.svc.snapshot(pc_state(), now=T0)
        self.assertEqual(snap["estimated"]["today_kwh"], 0)
        self.assertEqual(snap["estimated"]["watts_now"], 150)

    def test_estado_desconhecido_nao_integra_nem_inventa_zero(self):
        self.svc.sample(pc_state(), now=T0)
        self.svc.sample(pc_state(reliable=False), now=T0 + 600)
        self.svc.sample(pc_state(), now=T0 + 1200)
        snap = self.svc.snapshot(pc_state(reliable=False), now=T0 + 1200)
        self.assertEqual(snap["estimated"]["today_kwh"], 0)
        self.assertIsNone(snap["estimated"]["devices"][0]["watts_now"])

    def test_sem_dupla_contagem_com_tomada_medida(self):
        self.svc.ensure_profiles(pc_state())
        self.svc.update_profiles({"profiles": [{"id": "pc", "measured_by": "plug1"}]})
        self.svc.sample(pc_state(), measured_ids={"plug1"}, now=T0)
        self.svc.sample(pc_state(), measured_ids={"plug1"}, now=T0 + 600)
        snap = self.svc.snapshot(pc_state(), measured_ids={"plug1"}, now=T0 + 600)
        self.assertEqual(snap["estimated"]["today_kwh"], 0)
        self.assertTrue(snap["estimated"]["devices"][0]["excluded_measured"])
        # Tomada some da medição: volta a estimar (sem retroagir).
        self.svc.sample(pc_state(), measured_ids=set(), now=T0 + 1200)
        self.svc.sample(pc_state(), measured_ids=set(), now=T0 + 1800)
        snap = self.svc.snapshot(pc_state(), measured_ids=set(), now=T0 + 1800)
        self.assertGreater(snap["estimated"]["today_kwh"], 0)

    def test_medido_e_estimado_separados(self):
        measured = {"today_kwh": 1.0, "month_kwh": 10.0, "today_cost": 1.0,
                    "month_cost": 10.0, "has_data": True, "devices": []}
        snap = self.svc.snapshot(pc_state(), measured=measured, tarifa=1.0, now=T0)
        self.assertEqual(snap["measured"]["today_kwh"], 1.0)
        self.assertEqual(snap["estimated"]["today_kwh"], 0)
        self.assertNotIn("total_kwh", snap)

    def test_brilho_escala_luz_e_jogando_usa_perfil_gaming(self):
        states = {"cob": {"name": "Mesa", "kind": "cob", "on": True,
                          "reliable": True, "bri": 50}}
        snap = self.svc.snapshot(states, now=T0)
        self.assertAlmostEqual(snap["estimated"]["watts_now"], 15 * 0.55, delta=0.1)
        snap = self.svc.snapshot(pc_state(gaming=True), now=T0)
        pc = next(d for d in snap["estimated"]["devices"] if d["id"] == "pc")
        self.assertEqual(pc["watts_now"], 350)

    def test_sessao_de_jogo_atual_e_ultima(self):
        self.svc.sample(pc_state(gaming=True), playing=True, now=T0)
        self.svc.sample(pc_state(gaming=True), playing=True, now=T0 + 600)
        snap = self.svc.snapshot(pc_state(gaming=True), tarifa=1.0, now=T0 + 600)
        atual = snap["estimated"]["session"]["current"]
        self.assertTrue(snap["estimated"]["session"]["playing"])
        self.assertAlmostEqual(atual["kwh"], 350 * 600 / 3600000, places=4)
        self.svc.sample(pc_state(), playing=False, now=T0 + 900)
        snap = self.svc.snapshot(pc_state(), tarifa=1.0, now=T0 + 900)
        self.assertIsNone(snap["estimated"]["session"]["current"])
        ultima = snap["estimated"]["session"]["last"]
        self.assertEqual(ultima["seconds"], 900)
        self.assertGreater(ultima["kwh"], 0)

    def test_ambientes_agregam(self):
        states = {**pc_state(),
                  "tuya:x": {"name": "Luz sala", "kind": "tuya_light", "on": True,
                             "reliable": True, "bri": 100}}
        snap = self.svc.snapshot(states, now=T0)
        rooms = {r["room"]: r for r in snap["estimated"]["rooms"]}
        self.assertEqual(rooms["Setup"]["watts_now"], 150)
        self.assertEqual(rooms["Casa"]["watts_now"], 9)

    def test_edicao_valida_e_marca_calibrado(self):
        self.svc.ensure_profiles(pc_state())
        out = self.svc.update_profiles({"profiles": [
            {"id": "pc", "watts_on": 200, "room": "Escritório", "enabled": False}]})
        self.assertTrue(out[0]["calibrated"])
        snap = self.svc.snapshot(pc_state(), now=T0)
        self.assertEqual(snap["estimated"]["watts_now"], 0)   # desativado
        # Persistiu fora do Git, no arquivo injetado.
        outro = ee.EnergyEstimate(self.path)
        dev = outro.snapshot(pc_state(), now=T0)["estimated"]["devices"][0]
        self.assertEqual(dev["watts_on"], 200)
        self.assertEqual(dev["room"], "Escritório")

    def test_validacao_recusa_valores_invalidos(self):
        for payload in (None, {}, {"profiles": []},
                        {"profiles": [{"id": "pc", "watts_on": -1}]},
                        {"profiles": [{"id": "pc", "watts_on": "muito"}]},
                        {"profiles": [{"id": "pc", "watts_on": True}]},
                        {"profiles": [{"id": "pc", "enabled": "sim"}]},
                        {"profiles": [{"id": "", "watts_on": 10}]},
                        {"profiles": [{"id": "pc", "room": ""}]}):
            with self.assertRaises(ValueError, msg=str(payload)):
                self.svc.update_profiles(payload)

    def test_bloco_painel_compacto(self):
        self.svc.sample(pc_state(gaming=True), playing=True, now=T0)
        bloco = self.svc.panel_block(now=T0)
        self.assertEqual(bloco["watts_now"], 350)
        self.assertTrue(bloco["playing"])
        self.assertIn("today_kwh", bloco)


class PeriodTotalsTests(unittest.TestCase):
    def test_hoje_e_mes_medidos(self):
        with tempfile.TemporaryDirectory() as folder:
            with patch.object(store, "DB_PATH", str(Path(folder) / "history.db")):
                energy_history._last_write, energy_history._last_day = 0.0, ""
                plugs = [{"id": "a", "name": "Tomada PC", "meter": {"w": 100},
                          "online": True}]
                energy_history.record_totals("2026-12-01", {"a": 2.0}, plugs,
                                             now=T0, force=True)
                energy_history.record_totals("2026-12-13", {"a": 1.5}, plugs,
                                             now=T0, force=True)
                out = energy_history.period_totals(plugs, tarifa=1.0, now=T0)
                self.assertEqual(out["today_kwh"], 1.5)
                self.assertEqual(out["month_kwh"], 3.5)
                self.assertEqual(out["month_cost"], 3.5)
                self.assertTrue(out["today_has_data"])


if __name__ == "__main__":
    unittest.main()
