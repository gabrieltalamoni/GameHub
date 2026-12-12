# GameHub (Raspberry Pi) - testes dos gatilhos de evento das cenas
# SPDX-License-Identifier: GPL-3.0-or-later

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import display_scenes as ds
import scene_events as se


class DetectTests(unittest.TestCase):
    def test_jogando_agora_vira_jogar(self):
        self.assertEqual(se.detect({"playing": True}), "jogar")

    def test_console_ligado_vira_jogar(self):
        self.assertEqual(se.detect({"console_on": True}), "jogar")

    def test_tv_com_app_de_video_vira_filme(self):
        self.assertEqual(se.detect({"tv_on": True, "tv_app": "com.netflix.ninja"}), "filme")
        self.assertEqual(se.detect({"tv_on": True, "tv_app_name": "Prime Video"}), "filme")

    def test_tv_na_tela_inicial_nao_e_filme(self):
        self.assertIsNone(se.detect({"tv_on": True, "tv_app": "com.google.android.tvlauncher",
                                     "tv_app_name": "Tela inicial"}))

    def test_tv_desligada_nao_e_filme(self):
        self.assertIsNone(se.detect({"tv_on": False, "tv_app": "com.netflix.ninja"}))

    def test_jogar_vence_filme(self):
        self.assertEqual(se.detect({"console_on": True, "tv_on": True,
                                    "tv_app": "com.netflix.ninja"}), "jogar")

    def test_sem_sinal_sem_evento(self):
        self.assertIsNone(se.detect({}))


class TrackerTests(unittest.TestCase):
    def setUp(self):
        self.tracker = se.EventTracker(enter_seconds=20, exit_seconds=90)

    def test_entra_apos_estabilizar(self):
        self.assertIsNone(self.tracker.update("jogar", 0))
        self.assertIsNone(self.tracker.update("jogar", 19))
        self.assertEqual(self.tracker.update("jogar", 20), "jogar")

    def test_oscilacao_na_entrada_nao_troca(self):
        for t in range(0, 200, 10):
            self.assertIsNone(self.tracker.update("filme" if t % 20 == 0 else None, t))

    def test_saida_exige_ausencia_longa(self):
        self.tracker.update("filme", 0)
        self.assertEqual(self.tracker.update("filme", 20), "filme")
        self.assertEqual(self.tracker.update(None, 30), "filme")
        self.assertEqual(self.tracker.update(None, 119), "filme")
        self.assertIsNone(self.tracker.update(None, 120))

    def test_ausencia_curta_nao_sai(self):
        self.tracker.update("jogar", 0)
        self.tracker.update("jogar", 20)
        self.assertEqual(self.tracker.update(None, 30), "jogar")
        self.assertEqual(self.tracker.update("jogar", 60), "jogar")
        # A ausência recomeça do zero depois que o sinal volta.
        self.assertEqual(self.tracker.update(None, 70), "jogar")
        self.assertEqual(self.tracker.update(None, 159), "jogar")
        self.assertIsNone(self.tracker.update(None, 160))

    def test_troca_de_evento_mantem_o_atual_ate_confirmar(self):
        self.tracker.update("jogar", 0)
        self.tracker.update("jogar", 20)
        self.assertEqual(self.tracker.update("filme", 30), "jogar")
        self.assertEqual(self.tracker.update("filme", 49), "jogar")
        self.assertEqual(self.tracker.update("filme", 50), "filme")


class PanelBlockEventTests(unittest.TestCase):
    def setUp(self):
        self.doc = ds.default_config()

    def test_evento_jogar_exibe_gaming_com_selo(self):
        block = ds.panel_block(self.doc, "guition", event="jogar", now=1000)
        self.assertEqual(block["current"], "gaming")
        self.assertEqual(block["source"], "evento")
        self.assertEqual(block["event"], "jogar")

    def test_evento_filme_exibe_cinema(self):
        block = ds.panel_block(self.doc, "guition", event="filme", now=1000)
        self.assertEqual(block["current"], "cinema")
        self.assertEqual(block["source"], "evento")

    def test_fim_do_evento_volta_ao_padrao(self):
        block = ds.panel_block(self.doc, "guition", event=None, now=1000)
        self.assertEqual(block["current"], "spatial")
        self.assertEqual(block["source"], "auto")
        self.assertEqual(block["event"], "")

    def test_manual_vence_evento_durante_a_validade(self):
        _, _, _, doc = ds.select(self.doc, "guition", "energy", now=1000, manual_minutes=5)
        block = ds.panel_block(doc, "guition", event="jogar", now=1100)
        self.assertEqual(block["current"], "energy")
        self.assertEqual(block["source"], "manual")
        # Expirada a validade, o evento volta a mandar.
        block = ds.panel_block(doc, "guition", event="jogar", now=1000 + 301)
        self.assertEqual(block["current"], "gaming")
        self.assertEqual(block["source"], "evento")

    def test_voltar_ao_automatico_libera_o_evento(self):
        _, _, _, doc = ds.select(self.doc, "guition", "energy", now=1000)
        _, _, doc = ds.set_mode(doc, "guition", "auto")
        block = ds.panel_block(doc, "guition", event="filme", now=1001)
        self.assertEqual(block["current"], "cinema")


if __name__ == "__main__":
    unittest.main()
