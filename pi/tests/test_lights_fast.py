"""Lentidão de comando de luz (servidor): cache/stale, aceite rápido,
coalescência, timeout menor e poll que cede. Só mocks, sem dispositivo."""
import ast
import copy
import sys
import threading
import time
import types
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[1] / "gamehub"
sys.path.insert(0, str(ROOT))
import lights  # noqa: E402


def wait_until(pred, timeout=3):
    end = time.time() + timeout
    while time.time() < end:
        if pred():
            return True
        time.sleep(0.01)
    return pred()


class FastLightsTests(unittest.TestCase):
    def setUp(self):
        self.old_cfg = copy.deepcopy(lights._cfg)
        self.old_state = copy.deepcopy(lights.state)
        lights._cfg.clear()
        lights._cfg.update(cob_ip="192.0.2.10", ceiling_ip="192.0.2.11",
                           ws_mac="AA:BB:CC:DD:EE:01")
        lights._good.clear()
        lights._prev.clear()
        lights._queues.clear()
        lights._stats.clear()
        lights._last_command_at = 0
        for key in ("cob", "ceiling", "ws"):
            lights.state[key].update(ok=False, on=False, bri=0, err="", at=0,
                                     stale=False, fails=0, pending=False)
        lights.state["ws"]["rgb"] = [0, 0, 0]
        lights.state["ceiling"]["configured"] = True

    def tearDown(self):
        lights._cfg.clear()
        lights._cfg.update(self.old_cfg)
        lights.state.clear()
        lights.state.update(self.old_state)
        lights._good.clear()
        lights._prev.clear()
        lights._queues.clear()
        lights._ws_states.clear()

    # -- último estado conhecido -------------------------------------------
    def test_uma_falha_mantem_ok_stale_e_tres_derrubam(self):
        st = lights.state["cob"]
        lights._mark_ok("cob", st, {"on": True, "bri": 70})
        at = st["at"]
        lights._mark_fail("cob", st, "não respondeu")
        self.assertTrue(st["ok"])               # não vira "sem leitura" já
        self.assertTrue(st["stale"])
        self.assertEqual((st["fails"], st["on"], st["bri"], st["at"]), (1, True, 70, at))
        lights._mark_fail("cob", st, "não respondeu")
        self.assertTrue(st["ok"])
        lights._mark_fail("cob", st, "não respondeu")
        self.assertFalse(st["ok"])              # 3 falhas seguidas: sem leitura
        self.assertEqual(st["err"], "não respondeu")

    def test_sem_leitura_nunca_houve_e_cache_velho(self):
        st = lights.state["ws"]
        lights._mark_fail("ws:ws", st, "sem resposta")
        self.assertFalse(st["ok"])              # nunca leu: como antes
        lights._mark_ok("ws:ws", st, {"on": True, "bri": 45, "rgb": [0, 180, 170]})
        lights._good["ws:ws"]["at"] = int(time.time()) - lights.STALE_MAX_AGE - 1
        st["fails"] = 0
        lights._mark_fail("ws:ws", st, "sem resposta")
        self.assertFalse(st["ok"])              # cache velho demais não segura

    def test_falha_de_rede_mantem_estado_da_mesa(self):
        lights._mark_ok("cob", lights.state["cob"], {"on": True, "bri": 70})
        with patch.object(lights.socket, "create_connection",
                          side_effect=OSError("timed out")):
            result = lights.cob(on=False)
        self.assertTrue(result["ok"])
        self.assertTrue(result["stale"])
        self.assertEqual((result["on"], result["bri"]), (True, 70))

    def test_panel_list_publica_stale_fails_pending(self):
        lights._mark_ok("ws:ws", lights.state["ws"],
                        {"on": True, "bri": 45, "rgb": [0, 180, 170]})
        lights._mark_fail("ws:ws", lights.state["ws"], "x")
        item = {i["id"]: i for i in lights.panel_list()}["ws"]
        self.assertTrue(item["ok"] and item["stale"])
        self.assertEqual(item["fails"], 1)
        self.assertIn("pending", item)
        self.assertIn("at", item)

    # -- BLE mais rápido ----------------------------------------------------
    def test_timeout_ble_menor_com_leitura_recente(self):
        self.assertEqual(lights._ws_connect_timeout("ws"), lights.WS_CONNECT_TIMEOUT)
        self.assertLessEqual(lights.WS_CONNECT_TIMEOUT, 8)   # antes: 20
        lights._mark_ok("ws:ws", lights.state["ws"],
                        {"on": True, "bri": 45, "rgb": [0, 0, 0]})
        self.assertEqual(lights._ws_connect_timeout("ws"),
                         lights.WS_CONNECT_TIMEOUT_RECENT)
        self.assertLess(lights.WS_CONNECT_TIMEOUT_RECENT, lights.WS_CONNECT_TIMEOUT)
        self.assertEqual(lights.WS_ATTEMPTS, 2)              # antes: 3
        self.assertLess(lights.WS_RESULT_TIMEOUT, 40)        # antes: 40

    def test_ws_do_duas_tentativas_e_desiste(self):
        import asyncio
        attempts = []

        async def fail_connect(dev, adapter):
            attempts.append(1)
            raise OSError("não encontrado")

        dev = {"id": "ws", "name": "Mesa · PC", "mac": "AA:BB:CC:DD:EE:01"}
        with patch.object(lights, "_ws_connect", side_effect=fail_connect), \
                patch.object(lights, "WS_RETRY_SLEEP", 0.01):
            with self.assertRaises(OSError):
                asyncio.run(lights._ws_do(dev, [], "hci0"))
        self.assertEqual(len(attempts), 2)

    # -- aceite rápido + otimista + reversão --------------------------------
    def _fake_future(self, result=None, error=None):
        def run(coro, loop):
            coro.close()
            fut = Mock()
            if error:
                fut.result.side_effect = error
            else:
                fut.result.return_value = result
            return fut
        return run

    def test_submit_ws_aceita_rapido_e_confirma_depois(self):
        lights._mark_ok("ws:ws", lights.state["ws"],
                        {"on": False, "bri": 10, "rgb": [0, 0, 0]})
        started = time.monotonic()
        with patch.object(lights.asyncio, "run_coroutine_threadsafe",
                          side_effect=self._fake_future(
                              {"on": True, "bri": 80, "rgb": [255, 140, 40]})):
            result = lights.submit_ws({"on": True, "bri": 80, "color": "quente"})
            elapsed = time.monotonic() - started
            self.assertLess(elapsed, 0.2)       # não espera o BLE
            self.assertEqual(result, {"accepted": True, "confirmed": False})
            st = lights.state["ws"]             # otimista na hora
            self.assertTrue(st["pending"] and st["stale"])
            self.assertEqual((st["on"], st["bri"], st["rgb"]),
                             (True, 80, [255, 140, 40]))
            self.assertTrue(wait_until(lambda: not lights.state["ws"]["pending"]))
        st = lights.state["ws"]
        self.assertTrue(st["ok"] and not st["stale"])
        self.assertEqual(st["fails"], 0)

    def test_submit_ws_falha_reverte_para_ultimo_bom(self):
        lights._mark_ok("ws:ws", lights.state["ws"],
                        {"on": True, "bri": 45, "rgb": [0, 180, 170]})
        with patch.object(lights.asyncio, "run_coroutine_threadsafe",
                          side_effect=self._fake_future(error=OSError("sem resposta"))):
            lights.submit_ws({"on": False, "bri": 5})
            self.assertTrue(wait_until(lambda: not lights.state["ws"]["pending"]))
        st = lights.state["ws"]
        self.assertTrue(st["ok"] and st["stale"])       # cache segura
        self.assertEqual((st["on"], st["bri"]), (True, 45))  # reverteu
        self.assertEqual(st["fails"], 1)

    def test_apply_async_nao_bloqueia_com_ble_lento(self):
        release = threading.Event()
        with patch.object(lights, "ws", side_effect=lambda **kw: release.wait(2)):
            started = time.monotonic()
            result = lights.apply_async(ws_set={"bri": 30})
            self.assertLess(time.monotonic() - started, 0.2)
            self.assertTrue(result["accepted"] and not result["confirmed"])
            release.set()
            self.assertTrue(wait_until(lambda: not lights._queue_busy("ws:ws")))

    # -- coalescência ---------------------------------------------------------
    def test_rajada_de_brilho_vira_um_envio_com_ultimo_valor(self):
        sent, done = [], threading.Event()

        def fn(settings):
            sent.append(settings)
            done.set()

        with patch.object(lights, "COALESCE_WINDOW", 0.05):
            for bri in (10, 20, 30, 40, 90):
                lights.submit("ws:ws", fn, {"bri": bri})
            self.assertTrue(done.wait(2))
            time.sleep(0.15)
        self.assertEqual(sent, [{"bri": 90}])

    def test_pendente_substituido_enquanto_comando_roda(self):
        sent, started, release = [], threading.Event(), threading.Event()

        def fn(settings):
            sent.append(settings)
            started.set()
            release.wait(2)

        with patch.object(lights, "COALESCE_WINDOW", 0.01):
            lights.submit("ws:ws", fn, {"bri": 10})
            self.assertTrue(started.wait(2))
            for bri in (20, 30, 40):
                lights.submit("ws:ws", fn, {"bri": bri})
            release.set()
            self.assertTrue(wait_until(lambda: not lights._queue_busy("ws:ws")))
        self.assertEqual(sent, [{"bri": 10}, {"bri": 40}])

    # -- poll cede + telemetria ----------------------------------------------
    def test_poll_cede_apos_comando_e_com_fila_ocupada(self):
        self.assertTrue(lights._poll_due())
        lights.note_command()
        self.assertFalse(lights._poll_due())
        lights._last_command_at = time.time() - lights.POLL_QUIET_AFTER_COMMAND - 1
        self.assertTrue(lights._poll_due())
        lights._queues["ws:ws"] = {"pending": {"bri": 1}, "running": True,
                                   "timer": None, "lock": threading.Lock(),
                                   "fn": lambda s: None}
        self.assertFalse(lights._poll_due())

    def test_poll_de_rede_nao_enfileira_atras_de_comando(self):
        lights._cob_lock.acquire()
        try:
            started = time.monotonic()
            lights.cob(poll=True)
            self.assertLess(time.monotonic() - started, 0.2)
        finally:
            lights._cob_lock.release()

    def test_telemetria_agregada_sem_dados_sensiveis(self):
        with patch.object(lights.socket, "create_connection",
                          side_effect=OSError("timed out")):
            lights.cob(on=True)
        tel = lights.telemetry()
        self.assertEqual(tel["cob"]["count"], 1)
        self.assertEqual(tel["cob"]["fail"], 1)
        self.assertIn("avg_ms", tel["cob"])
        self.assertNotIn("192.0.2", str(tel))


class RouteTests(unittest.TestCase):
    """Contrato da rota: aceito rápido p/ ws/cena, confirmado p/ cob."""

    def _route(self, data, lights_mock):
        source = ROOT / "app.py"
        tree = ast.parse(source.read_text(encoding="utf-8"))
        fn = next(n for n in tree.body
                  if isinstance(n, ast.FunctionDef) and n.name == "api_lights_post")
        fn.decorator_list = []
        lights_mock.SCENES = lights.SCENES
        namespace = {
            "request": types.SimpleNamespace(get_json=lambda **kw: data),
            "cfg": {"lights": {}}, "lights": lights_mock,
            "store": types.SimpleNamespace(lock=threading.Lock()),
            "lights_out": lambda: {"lights_list": []},
            "jsonify": lambda d: d,
            "tuya": Mock(), "pc": Mock(),
            "adaptive_lights": types.SimpleNamespace(service=Mock()),
        }
        exec(compile(ast.Module(body=[fn], type_ignores=[]), str(source), "exec"),
             namespace)
        return namespace["api_lights_post"]()

    def test_dev_ws_responde_aceito_sem_confirmar(self):
        mock = Mock()
        mock.apply_async.return_value = {"accepted": True, "confirmed": False}
        out = self._route({"dev": "ws", "bri": 50}, mock)
        self.assertTrue(out["ok"] and out["accepted"])
        self.assertFalse(out["confirmed"])
        self.assertIn("message", out)
        mock.apply.assert_not_called()

    def test_cena_desconhecida_e_cena_aceita(self):
        mock = Mock()
        mock.scene_async.return_value = None
        out = self._route({"scene": "inexistente"}, mock)
        self.assertFalse(out["ok"] or out["accepted"])
        mock.scene_async.return_value = {"accepted": True, "confirmed": False}
        out = self._route({"scene": "jogar"}, mock)
        self.assertTrue(out["accepted"] and not out["confirmed"])

    def test_cob_stale_nao_conta_como_confirmado(self):
        mock = Mock()
        mock.cob.return_value = {"ok": True, "stale": True, "on": True, "bri": 70}
        out = self._route({"dev": "cob", "on": True, "bri": 70}, mock)
        self.assertTrue(out["accepted"])
        self.assertFalse(out["confirmed"] or out["ok"])
        mock.cob.return_value = {"ok": True, "stale": False, "on": True, "bri": 70}
        out = self._route({"dev": "cob", "on": True, "bri": 70}, mock)
        self.assertTrue(out["confirmed"] and out["ok"])


if __name__ == "__main__":
    unittest.main()
