"""Luz adaptativa: padrão seguro, curva, pausas e anti-oscilação.

O envio é sempre um mock: nenhum dispositivo real é acionado."""
import sys
import tempfile
import unittest
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import adaptive_lights as al


def ts(text):
    return datetime.fromisoformat(text).replace(tzinfo=timezone.utc).timestamp()


# São Paulo = UTC-3: 15:00 UTC = 12:00 local; 03:00 UTC = 00:00 local.
MEIO_DIA = ts("2026-12-13T15:00:00")
MEIA_NOITE = ts("2026-12-13T03:00:00")
NOITE = ts("2026-12-14T02:00:00")          # 23:00 local


def lights(bri=50, on=True, ok=True):
    return [
        {"id": "cob", "kind": "cob", "name": "Mesa · consoles", "ok": ok,
         "on": on, "bri": bri, "rgb": [255, 170, 90],
         "caps": {"power": True, "bri": True, "color": False}},
        {"id": "ws", "kind": "ws", "name": "Mesa · PC", "ok": ok,
         "on": on, "bri": bri, "rgb": [0, 180, 170],
         "caps": {"power": True, "bri": True, "color": True}},
        {"id": "ceiling", "kind": "ceiling", "name": "LED do teto", "ok": ok,
         "on": on, "bri": bri, "rgb": [255, 224, 160],
         "caps": {"power": True, "bri": True, "color": False}},
        {"id": "partylight", "kind": "partylight", "name": "PartyLight",
         "ok": ok, "on": on, "bri": bri, "rgb": [255, 140, 40],
         "caps": {"power": True, "bri": True, "color": True, "effects": True}},
    ]


class AdaptiveLightsTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.path = str(Path(self.folder.name) / "adaptive-lights.json")
        self.svc = al.AdaptiveLights(self.path)
        self.sent = []
        self.command = lambda light_id, settings: self.sent.append((light_id, settings))

    def tearDown(self):
        self.folder.cleanup()

    def ativar(self, **extra):
        self.svc.update_config({"enabled": True, "observe_only": False, **extra})

    def test_padrao_desligado_e_observacao_nao_envia(self):
        cfg = self.svc.config()
        self.assertFalse(cfg["enabled"])
        self.assertTrue(cfg["observe_only"])
        result = self.svc.tick(lights(), self.command, now=MEIO_DIA)
        self.assertEqual(result["mode"], "desligado")
        self.assertEqual(self.sent, [])
        self.svc.update_config({"enabled": True})   # observação continua
        result = self.svc.tick(lights(), self.command, now=MEIO_DIA)
        self.assertEqual(result["mode"], "observação")
        self.assertEqual(self.sent, [])
        self.assertTrue(any(d["action"] == "observar" for d in result["lights"]))

    def test_curva_por_horarios_configurados_rotulada(self):
        dia = self.svc.targets(MEIO_DIA)
        noite = self.svc.targets(MEIA_NOITE)
        self.assertIn("horários configurados", dia["source"])
        self.assertEqual(dia["bri"], 80)
        self.assertEqual(dia["temp_k"], 4500)
        self.assertLessEqual(noite["bri"], 20)      # modo noturno limita
        self.assertTrue(noite["night_mode"])

    def test_curva_solar_com_coordenadas(self):
        self.svc.update_config({"latitude": -23.55, "longitude": -46.63})
        dia = self.svc.targets(MEIO_DIA)
        noite = self.svc.targets(MEIA_NOITE)
        self.assertEqual(dia["source"], "curva solar")
        self.assertGreater(dia["elevation"], 30)
        self.assertLess(noite["elevation"], 0)
        self.assertGreater(dia["factor"], noite["factor"])

    def test_ativo_ajusta_com_passo_maximo_sem_ligar_apagar(self):
        self.ativar()
        result = self.svc.tick(lights(bri=50), self.command, now=MEIO_DIA)
        enviados = dict(self.sent)
        self.assertIn("cob", enviados)
        self.assertEqual(enviados["cob"], {"bri": 60})       # passo máx. 10 rumo a 80
        self.assertNotIn("on", enviados["cob"])
        self.assertNotIn("partylight", enviados)             # fora por padrão (BLE)
        self.assertTrue(result["sent"])

    def test_cob_e_teto_so_brilho_ws_aproximacao_rgb_identificada(self):
        self.ativar()
        result = self.svc.evaluate(lights(), now=MEIO_DIA)
        por_id = {d["id"]: d for d in result["lights"]}
        for light_id in ("cob", "ceiling"):
            self.assertIsNone(por_id[light_id]["target_temp_k"])
            self.assertFalse(por_id[light_id]["caps"]["temp_real"])
        self.assertTrue(por_id["ws"]["temp_aproximacao_rgb"])
        self.assertIsNotNone(por_id["ws"]["target_rgb"])
        self.svc.tick(lights(), self.command, now=MEIO_DIA)
        ws_settings = dict(self.sent)["ws"]
        self.assertIn("color", ws_settings)

    def test_luz_apagada_ou_sem_leitura_nao_comanda(self):
        self.ativar()
        self.svc.tick(lights(on=False), self.command, now=MEIO_DIA)
        self.svc.tick(lights(ok=False), self.command, now=MEIO_DIA)
        self.assertEqual(self.sent, [])

    def test_pausa_manual_cena_e_retomada(self):
        self.ativar()
        self.svc.note_manual(["cob"], now=MEIO_DIA)
        self.svc.tick(lights(), self.command, now=MEIO_DIA + 60)
        self.assertNotIn("cob", dict(self.sent))
        self.sent.clear()
        self.assertTrue(self.svc.note_scene("jogar", now=MEIO_DIA))
        self.assertFalse(self.svc.note_scene("acesas", now=MEIO_DIA))
        result = self.svc.tick(lights(), self.command, now=MEIO_DIA + 120)
        self.assertEqual(self.sent, [])
        self.assertTrue(all("pausado" in d["reason"] or d["id"] == "partylight"
                            for d in result["lights"]))
        self.svc.resume()
        self.svc.tick(lights(), self.command, now=MEIO_DIA + 180)
        self.assertTrue(self.sent)

    def test_anti_oscilacao_faixa_morta_e_intervalo(self):
        self.ativar()
        self.svc.tick(lights(bri=78), self.command, now=MEIO_DIA)   # alvo 80, faixa 3
        cob = [s for i, s in self.sent if i == "cob"]
        self.assertEqual(cob, [])
        self.sent.clear()
        self.svc.tick(lights(bri=50), self.command, now=MEIO_DIA)
        self.assertTrue(self.sent)
        self.sent.clear()
        self.svc.tick(lights(bri=60), self.command, now=MEIO_DIA + 60)
        self.assertEqual(self.sent, [])                              # intervalo mínimo
        self.svc.tick(lights(bri=60), self.command, now=MEIO_DIA + 601)
        self.assertTrue(self.sent)

    def test_modo_noturno_limita_brilho_e_temperatura(self):
        self.ativar()
        alvo = self.svc.targets(NOITE)
        self.assertTrue(alvo["night_mode"])
        self.assertLessEqual(alvo["bri"], 20)
        self.assertLessEqual(alvo["temp_k"], 2700)

    def test_config_individual_limites_e_desativar(self):
        self.ativar(lights={"cob": {"enabled": False},
                            "ws": {"min_bri": 70, "max_bri": 75}})
        result = self.svc.evaluate(lights(), now=MEIA_NOITE)
        por_id = {d["id"]: d for d in result["lights"]}
        self.assertEqual(por_id["cob"]["reason"], "luz fora do adaptativo")
        self.assertGreaterEqual(por_id["ws"]["target_bri"], 70)

    def test_validacao(self):
        for payload in (None, {"enabled": "sim"}, {"day_bri": 0},
                        {"day_bri": 101}, {"sunrise": "25:00"},
                        {"latitude": -100}, {"min_bri": 90, "max_bri": 10},
                        {"night_mode": {"start": "tarde"}},
                        {"lights": {"cob": {"min_bri": 90, "max_bri": 10}}}):
            with self.assertRaises(ValueError, msg=str(payload)):
                self.svc.update_config(payload)
        with self.assertRaises(ValueError):
            self.svc.pause(0)

    def test_persistencia_fora_do_git(self):
        self.ativar(day_bri=70)
        outro = al.AdaptiveLights(self.path)
        self.assertEqual(outro.config()["day_bri"], 70)
        self.assertTrue(outro.config()["enabled"])

    def test_bloco_painel(self):
        bloco = self.svc.panel_block(lights(), now=MEIO_DIA)
        self.assertEqual(bloco["mode"], "desligado")
        self.assertEqual(bloco["target_bri"], 80)
        self.assertFalse(bloco["paused"])


if __name__ == "__main__":
    unittest.main()
