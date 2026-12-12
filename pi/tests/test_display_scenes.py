# GameHub (Raspberry Pi) - testes das cenas de exibição
# SPDX-License-Identifier: GPL-3.0-or-later

import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import display_scenes as ds


class DefaultsTests(unittest.TestCase):
    def test_padrao_e_valido(self):
        ok, errors, doc = ds.validate(ds.default_config())
        self.assertTrue(ok, errors)
        self.assertEqual(set(doc["targets"]), {"guition", "hdmi"})

    def test_guition_tem_as_oito_telas(self):
        doc = ds.default_config()
        layouts = {s["layout"] for s in doc["targets"]["guition"]["scenes"]}
        self.assertEqual(layouts, set(ds.LAYOUTS))

    def test_hdmi_nao_recebe_telas_novas(self):
        doc = ds.default_config()
        for scene in doc["targets"]["hdmi"]["scenes"]:
            self.assertIn(scene["layout"], ds.HDMI_LAYOUTS)

    def test_hdmi_recusa_layout_da_guition(self):
        doc = ds.default_config()
        doc["targets"]["hdmi"]["scenes"][0]["layout"] = "spatial"
        ok, errors, _ = ds.validate(doc)
        self.assertFalse(ok)
        self.assertTrue(any("não existe em hdmi" in e for e in errors))


class ValidationTests(unittest.TestCase):
    def test_id_repetido(self):
        doc = ds.default_config()
        doc["targets"]["guition"]["scenes"][1]["id"] = "spatial"
        ok, errors, _ = ds.validate(doc)
        self.assertFalse(ok)
        self.assertTrue(any("repetido" in e for e in errors))

    def test_cena_padrao_inexistente(self):
        doc = ds.default_config()
        doc["targets"]["guition"]["default_scene"] = "nao_existe"
        ok, errors, _ = ds.validate(doc)
        self.assertFalse(ok)
        self.assertTrue(any("cena padrão" in e for e in errors))

    def test_idle_scene_inexistente(self):
        doc = ds.default_config()
        doc["targets"]["guition"]["scenes"][0]["idle_scene"] = "fantasma"
        ok, errors, _ = ds.validate(doc)
        self.assertFalse(ok)
        self.assertTrue(any("idle_scene" in e for e in errors))

    def test_widget_desconhecido(self):
        doc = ds.default_config()
        custom = next(s for s in doc["targets"]["guition"]["scenes"] if s["layout"] == "custom")
        custom["widgets"][0]["widget"] = "video"
        ok, errors, _ = ds.validate(doc)
        self.assertFalse(ok)
        self.assertTrue(any("desconhecido" in e for e in errors))

    def test_widget_sobreposto(self):
        doc = ds.default_config()
        custom = next(s for s in doc["targets"]["guition"]["scenes"] if s["layout"] == "custom")
        custom["widgets"][1].update(col=0, row=0)
        ok, errors, _ = ds.validate(doc)
        self.assertFalse(ok)
        self.assertTrue(any("sobrepõe" in e for e in errors))

    def test_widget_fora_da_grade(self):
        doc = ds.default_config()
        custom = next(s for s in doc["targets"]["guition"]["scenes"] if s["layout"] == "custom")
        custom["widgets"][0].update(col=10, w=4)
        ok, errors, _ = ds.validate(doc)
        self.assertFalse(ok)
        self.assertTrue(any("sai da grade" in e for e in errors))

    def test_brilho_limitado(self):
        doc = ds.default_config()
        doc["targets"]["guition"]["scenes"][0]["brightness"] = 500
        ok, _, normalized = ds.validate(doc)
        self.assertTrue(ok)
        self.assertEqual(normalized["targets"]["guition"]["scenes"][0]["brightness"], 100)


class RulesTests(unittest.TestCase):
    def setUp(self):
        self.doc = ds.default_config()

    def test_padrao_sem_regras(self):
        self.assertEqual(ds.resolve(self.doc, "guition", now=1000), "spatial")

    def test_manual_prevalece(self):
        ok, _, _, doc = ds.select(self.doc, "guition", "energy", now=1000)
        self.assertTrue(ok)
        self.assertEqual(ds.resolve(doc, "guition", now=1001), "energy")

    def test_manual_expira(self):
        ok, _, _, doc = ds.select(self.doc, "guition", "energy", now=1000, manual_minutes=5)
        self.assertTrue(ok)
        self.assertEqual(ds.resolve(doc, "guition", now=1000 + 299), "energy")
        self.assertEqual(ds.resolve(doc, "guition", now=1000 + 301), "spatial")

    def test_modo_auto_limpa_manual(self):
        _, _, _, doc = ds.select(self.doc, "guition", "energy", now=1000)
        ok, _, doc = ds.set_mode(doc, "guition", "auto")
        self.assertTrue(ok)
        self.assertEqual(doc["targets"]["guition"]["manual_until"], 0)
        self.assertEqual(ds.resolve(doc, "guition", now=1001), "spatial")

    def test_gatilho_filme(self):
        self.assertEqual(ds.resolve(self.doc, "guition", now=1000, event="filme"), "cinema")

    def test_gatilho_desconhecido_nao_muda(self):
        self.assertEqual(ds.resolve(self.doc, "guition", now=1000, event="nada"), "spatial")

    def test_inatividade_entra_em_ambient(self):
        self.assertEqual(ds.resolve(self.doc, "guition", now=1000, idle_seconds=299), "spatial")
        self.assertEqual(ds.resolve(self.doc, "guition", now=1000, idle_seconds=300), "ambient")

    def test_prioridade_e_desempate(self):
        doc = copy.deepcopy(self.doc)
        for scene in doc["targets"]["guition"]["scenes"]:
            scene["schedule"] = {"enabled": True, "from": 0, "to": 0}
        # security tem prioridade 30; energy e spatial empatam em 10 e o id decide.
        self.assertEqual(ds.resolve(doc, "guition", now=1000), "security")

    def test_janela_atravessa_meia_noite(self):
        doc = copy.deepcopy(self.doc)
        energy = next(s for s in doc["targets"]["guition"]["scenes"] if s["id"] == "energy")
        energy["schedule"] = {"enabled": True, "from": 22, "to": 6}
        energy["priority"] = 90
        night = 1000
        # 23h local
        import time as _t
        stamp = _t.mktime((2026, 12, 3, 23, 0, 0, 0, 0, -1))
        self.assertEqual(ds.resolve(doc, "guition", now=int(stamp)), "energy")
        noon = _t.mktime((2026, 12, 3, 12, 0, 0, 0, 0, -1))
        self.assertEqual(ds.resolve(doc, "guition", now=int(noon)), "spatial")
        self.assertIsInstance(night, int)


class SelectTests(unittest.TestCase):
    def test_selecao_incrementa_revisao_e_guarda_anterior(self):
        doc = ds.default_config()
        before = doc["revision"]
        ok, _, scene, out = ds.select(doc, "guition", "gaming", now=1000)
        self.assertTrue(ok)
        self.assertEqual(scene["id"], "gaming")
        self.assertEqual(out["revision"], before + 1)
        self.assertEqual(out["targets"]["guition"]["last"], "spatial")
        self.assertEqual(doc["revision"], before)  # não muta a entrada

    def test_cena_desabilitada_recusada(self):
        doc = ds.default_config()
        doc["targets"]["guition"]["scenes"][0]["enabled"] = False
        ok, error, _, _ = ds.select(doc, "guition", "spatial")
        self.assertFalse(ok)
        self.assertIn("desabilitada", error)

    def test_alvo_desconhecido(self):
        ok, error, _, _ = ds.select(ds.default_config(), "tv", "spatial")
        self.assertFalse(ok)
        self.assertIn("alvo", error)

    def test_selecao_repetida_nao_alterna(self):
        doc = ds.default_config()
        _, _, _, doc = ds.select(doc, "guition", "energy", now=1000)
        _, _, _, doc = ds.select(doc, "guition", "energy", now=1001)
        self.assertEqual(doc["targets"]["guition"]["current"], "energy")
        self.assertEqual(doc["targets"]["guition"]["last"], "spatial")


class PanelBlockTests(unittest.TestCase):
    def test_bloco_compacto(self):
        block = ds.panel_block(ds.default_config())
        self.assertTrue(block["ok"])
        self.assertEqual(block["current"], "spatial")
        self.assertEqual(len(block["scenes"]), 8)
        self.assertEqual(set(block["scenes"][0]),
                         {"id", "name", "layout", "enabled", "brightness", "widgets"})
        # Widgets só no Personalizado: a Guition desenha/edita a composição.
        by_id = {s["id"]: s for s in block["scenes"]}
        self.assertEqual(by_id["spatial"]["widgets"], [])
        self.assertEqual([w["widget"] for w in by_id["custom"]["widgets"]],
                         ["clock", "weather", "power_now", "windows", "light_consoles"])
        # A Guition aplica o brilho da cena atual no backlight.
        by_id = {s["id"]: s for s in block["scenes"]}
        self.assertEqual(by_id["spatial"]["brightness"], 80)
        self.assertEqual(by_id["ambient"]["brightness"], 35)


class UpdateWidgetsTests(unittest.TestCase):
    def widgets(self):
        return [{"id": "relogio", "widget": "clock", "col": 0, "row": 0, "w": 6, "h": 2},
                {"id": "consumo", "widget": "energy_today", "col": 6, "row": 0, "w": 6, "h": 2}]

    def test_salva_e_sobe_revisao(self):
        doc = ds.default_config()
        status, error, out = ds.update_widgets(doc, "guition", "custom", self.widgets(), doc["revision"])
        self.assertEqual((status, error), ("ok", ""))
        self.assertEqual(out["revision"], doc["revision"] + 1)
        custom = [s for s in out["targets"]["guition"]["scenes"] if s["id"] == "custom"][0]
        self.assertEqual(custom["widgets"], self.widgets())
        # Documento original intacto e resultado continua válido.
        self.assertNotEqual(doc["targets"]["guition"]["scenes"][-1]["widgets"], self.widgets())
        self.assertTrue(ds.validate(out)[0])

    def test_conflito_de_revisao_nao_sobrescreve(self):
        doc = ds.default_config()
        status, error, out = ds.update_widgets(doc, "guition", "custom", self.widgets(), doc["revision"] - 1)
        self.assertEqual(status, "conflict")
        self.assertIs(out, doc)

    def test_sobreposicao_e_fora_da_grade_recusados(self):
        doc = ds.default_config()
        bad = self.widgets(); bad[1].update(col=0)
        status, error, _ = ds.update_widgets(doc, "guition", "custom", bad, doc["revision"])
        self.assertEqual(status, "invalid"); self.assertIn("sobrepõe", error)
        bad = self.widgets(); bad[0].update(col=10, w=4)
        status, error, _ = ds.update_widgets(doc, "guition", "custom", bad, doc["revision"])
        self.assertEqual(status, "invalid"); self.assertIn("sai da grade", error)

    def test_so_personalizado_e_ao_menos_um(self):
        doc = ds.default_config()
        status, _, _ = ds.update_widgets(doc, "guition", "spatial", self.widgets(), doc["revision"])
        self.assertEqual(status, "invalid")
        status, _, _ = ds.update_widgets(doc, "guition", "custom", [], doc["revision"])
        self.assertEqual(status, "invalid")
        status, _, _ = ds.update_widgets(doc, "guition", "custom", self.widgets(), "x")
        self.assertEqual(status, "invalid")


if __name__ == "__main__":
    unittest.main()
