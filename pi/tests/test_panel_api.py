"""Contrato da API compacta; executa a função real sem carregar serviços externos."""
import ast
import sys
import types
import threading
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import scene_events


class PanelAPITests(unittest.TestCase):
    def setUp(self):
        source = Path(__file__).resolve().parents[1] / "gamehub" / "app.py"
        tree = ast.parse(source.read_text(encoding="utf-8"))
        fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "api_panel")
        fn.decorator_list = []
        console_state = {
            "ps5": {"name": "PS5", "power": "on", "can_wake": True, "can_sleep": True,
                    "paired": True, "at": 1795109006.605715, "registration_key": "segredo"},
            "xbox": {"name": "Xbox", "power": "standby", "authenticated": True,
                     "can_wake": True, "can_sleep": False, "oauth_token": "segredo"},
        }
        self.namespace = {
            "store": types.SimpleNamespace(lock=threading.RLock()),
            "state": {"profiles": {}, "games": []},
            "weather": types.SimpleNamespace(state={}),
            "tuya": types.SimpleNamespace(state={"devices": []}, remotes_status=lambda cfg: {}),
            "lights": types.SimpleNamespace(state={"cob": {}, "ws": {}, "ceiling": {}}, COLORS={}, SCENES={}),
            "pc": types.SimpleNamespace(status=lambda cfg: {"online": True}),
            "tv": types.SimpleNamespace(status=lambda: {"paired": True}),
            "consoles": types.SimpleNamespace(status=lambda: console_state),
            "shutdown_all": types.SimpleNamespace(status=lambda cfg: {}),
            "temperature_history": types.SimpleNamespace(history=lambda ids,devices: {"days":15,"sensors":[]}),
            "energy_history": types.SimpleNamespace(history=lambda devices,tarifa: {"days":15,"devices":[]}),
            "system_control": types.SimpleNamespace(status=lambda: {"can_reboot":False}),
            "camera": types.SimpleNamespace(settings=lambda cfg: { "configured": False, "channels": [1]}),
            "partylight": types.SimpleNamespace(panel=lambda cfg: {"configured": True, "ok": True, "on": False}),
            "cfg": {}, "time": types.SimpleNamespace(time=lambda: 10),
            "lights_on": lambda: [], "jsonify": lambda data: data,
            "home_charts": lambda ids, devices: {"version": 1, "temperatures": {}, "energy_today": {}},
            "display_scenes": types.SimpleNamespace(
                panel_block=lambda doc, target, event=None: {"ok": True, "revision": 1,
                                                             "target": target, "current": "spatial",
                                                             "default": "spatial", "mode": "auto",
                                                             "event": event or "", "source": "auto",
                                                             "scenes": []}),
            "scenes_doc": {},
            "football": types.SimpleNamespace(
                panel_block=lambda: {"ok": False, "at": 0, "idade_min": None,
                                     "ao_vivo": [], "proximos": [], "recentes": [],
                                     "classificacao": {"liga": "", "codigo": "",
                                                       "linhas": []},
                                     "notificacao": None, "fonte": "",
                                     "live_ativo": False}),
            "energy_estimate": types.SimpleNamespace(
                service=types.SimpleNamespace(
                    panel_block=lambda: {"version": 1, "watts_now": 0,
                                         "today_kwh": 0, "month_kwh": 0,
                                         "playing": False, "session_kwh": 0})),
            "adaptive_lights": types.SimpleNamespace(
                service=types.SimpleNamespace(
                    panel_block=lambda lights: {"version": 1, "enabled": False,
                                                "observe_only": True,
                                                "mode": "desligado",
                                                "target_bri": 25,
                                                "target_temp_k": 2700,
                                                "night_mode": False,
                                                "paused": False})),
            "request": types.SimpleNamespace(headers={}, remote_addr="192.0.2.1"),
            "guition_ota": types.SimpleNamespace(
                service=types.SimpleNamespace(set_learned_host=lambda host: True)),
            "scene_events": scene_events,
            "scene_event_tracker": scene_events.EventTracker(),
            "scene_event_lock": threading.Lock(),
        }
        exec(compile(ast.Module(body=[fn], type_ignores=[]), str(source), "exec"), self.namespace)

    def test_dados_suficientes_para_controles(self):
        result = self.namespace["api_panel"]()
        self.assertEqual(result["console_controls_version"], 1)
        self.assertEqual(set(result["consoles"]), {"ps5", "xbox"})
        self.assertTrue(result["consoles"]["ps5"]["can_sleep"])
        self.assertFalse(result["consoles"]["xbox"]["can_sleep"])

    def test_nao_publica_credenciais_adicionadas_no_futuro(self):
        result = self.namespace["api_panel"]()
        self.assertNotIn("segredo", str(result))
        self.assertNotIn("oauth_token", result["consoles"]["xbox"])

    def test_horarios_inteiros_compativeis_com_arduinojson(self):
        result = self.namespace["api_panel"]()
        self.assertIs(type(result["consoles"]["ps5"]["at"]), int)
        self.assertEqual(result["consoles"]["ps5"]["at"], 1795109006)
        self.assertEqual(result["consoles"]["xbox"]["at"], 0)

    def test_preserva_formato_das_telas_antigas(self):
        result = self.namespace["api_panel"]()
        for key in ("home", "weather", "lights", "pc", "tv", "remotes", "recent", "playing", "tuya"):
            self.assertIn(key, result)

    def test_status_da_casa_nao_inventa_leitura_antes_da_primeira_coleta(self):
        result=self.namespace['api_panel']()
        self.assertEqual(result['home_status'],{'ok':False,'at':0})

    def test_minigraficos_publicados_como_extensao_compativel(self):
        result=self.namespace['api_panel']()
        self.assertEqual(result['home_charts']['version'],1)
        self.assertIn('temperatures',result['home_charts'])
        self.assertIn('energy_today',result['home_charts'])

    def test_partylight_controles_avancados_e_resumo_sem_enderecos(self):
        self.namespace["lights"].state["partylight"] = {
            "configured": True, "ok": False, "on": True, "speed": 40,
            "rear": False, "sound": True, "auracast": None,
            "devices": [{"address": "privado"}] * 2,
            "power_results": [{"ok": True, "address": "privado"}, {"ok": False}, {"missing": 2}],
        }
        p = self.namespace["api_panel"]()["lights"]["partylight"]
        self.assertEqual(p["controls_version"], 2)
        self.assertEqual((p["speed"], p["rear"], p["sound"], p["auracast"]), (40, False, True, None))
        self.assertEqual((p["detected"], p["power_total"], p["power_ok"], p["power_missing"]), (2, 2, 1, 2))
        self.assertNotIn("privado", str(p))

    def test_falha_tuya_preserva_horario_sem_confundir_com_pi_conectado(self):
        self.namespace['tuya'].state.update(ok=False,at=123)
        result=self.namespace['api_panel']()
        self.assertFalse(result['home_status']['ok'])
        self.assertEqual(result['home_status']['at'],123)
        self.namespace['tuya'].state['ok']=True
        self.assertTrue(self.namespace['api_panel']()['home_status']['ok'])

    def test_bloco_football_publicado_no_painel(self):
        bloco = self.namespace["api_panel"]()["football"]
        self.assertFalse(bloco["ok"])
        self.assertEqual(bloco["ao_vivo"], [])
        self.assertIsNone(bloco["notificacao"])

    def test_evento_jogar_publicado_apos_histerese(self):
        # PS5 ligado no estado simulado: a primeira leitura só arma o
        # candidato; o evento confirmado aparece após o tempo de entrada.
        self.assertEqual(self.namespace['api_panel']()['display_scenes']['event'], '')
        self.namespace['time'] = types.SimpleNamespace(time=lambda: 100)
        self.assertEqual(self.namespace['api_panel']()['display_scenes']['event'], 'jogar')


if __name__ == "__main__":
    unittest.main()
