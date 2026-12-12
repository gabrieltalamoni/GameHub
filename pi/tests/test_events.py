"""Eventos (SSE + long-polling) e token de comando, só com valores fictícios."""
import ast, os, sys, threading, time, types, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
from flask import Flask
import command_token, events

FAKE = "token-ficticio-de-teste"

def make_app():
    app = Flask(__name__)
    app.register_blueprint(events.bp)
    app.before_request(command_token.check)
    app.add_url_rule("/api/lights", "lights", lambda: {"ok": True}, methods=["POST"])
    app.add_url_rule("/api/pc/hello", "hello", lambda: {"ok": True}, methods=["POST"])
    app.add_url_rule("/api/panel", "panel", lambda: {"ok": True})
    return app

class Wait(unittest.TestCase):
    def setUp(self):
        self.client = make_app().test_client()

    def test_versao_atual_responde_na_hora(self):
        r = self.client.get("/api/events/wait?since=-1&timeout=5").get_json()
        self.assertTrue(r["changed"])
        self.assertEqual(r["version"], events.version())

    def test_timeout_sem_mudanca(self):
        v = events.version()
        t0 = time.monotonic()
        r = self.client.get(f"/api/events/wait?since={v}&timeout=0.2").get_json()
        self.assertFalse(r["changed"])
        self.assertEqual(r["version"], v)
        self.assertGreaterEqual(time.monotonic() - t0, 0.2)

    def test_bump_acorda_antes_do_timeout(self):
        v = events.version()
        threading.Timer(0.1, events.bump).start()
        t0 = time.monotonic()
        r = self.client.get(f"/api/events/wait?since={v}&timeout=10").get_json()
        self.assertTrue(r["changed"])
        self.assertEqual(r["version"], v + 1)
        self.assertLess(time.monotonic() - t0, 2)

    def test_parametros_invalidos(self):
        self.assertEqual(self.client.get("/api/events/wait?since=x").status_code, 400)
        self.assertEqual(self.client.get("/api/events/wait?timeout=y").status_code, 400)

    def test_timeout_limitado(self):
        # timeout absurdo é limitado a MAX_WAIT; com since velho nem espera.
        r = self.client.get("/api/events/wait?since=-1&timeout=9999").get_json()
        self.assertTrue(r["changed"])
        self.assertEqual(events.MAX_WAIT, 25.0)

    def test_sse_primeiro_evento(self):
        resp = self.client.get("/api/events", buffered=False)
        try:
            first = next(resp.response).decode()
            second = next(resp.response).decode()
        finally:
            resp.close()
        self.assertIn("retry:", first)
        self.assertIn("event: state", second)
        self.assertIn('"version"', second)

class Token(unittest.TestCase):
    def setUp(self):
        os.environ.pop("GAMEHUB_COMMAND_TOKEN", None)
        self.client = make_app().test_client()

    def tearDown(self):
        os.environ.pop("GAMEHUB_COMMAND_TOKEN", None)

    def test_sem_token_no_servidor_comportamento_atual(self):
        self.assertEqual(self.client.post("/api/lights", json={}).status_code, 200)

    def test_com_token_exige_header_nos_comandos(self):
        os.environ["GAMEHUB_COMMAND_TOKEN"] = FAKE
        self.assertEqual(self.client.post("/api/lights", json={}).status_code, 401)
        self.assertEqual(self.client.post(
            "/api/lights", json={}, headers={"X-GameHub-Token": "errado"}).status_code, 401)
        self.assertEqual(self.client.post(
            "/api/lights", json={}, headers={"X-GameHub-Token": FAKE}).status_code, 200)

    def test_leitura_e_hello_isentos(self):
        os.environ["GAMEHUB_COMMAND_TOKEN"] = FAKE
        self.assertEqual(self.client.get("/api/panel").status_code, 200)
        self.assertEqual(self.client.get("/api/events/wait?since=-1&timeout=0").status_code, 200)
        self.assertEqual(self.client.post("/api/pc/hello", json={}).status_code, 200)

class BumpOnCommand(unittest.TestCase):
    """Exercita a função real do app.py sem carregar os serviços externos."""
    def _fn(self, method, path):
        source = Path(__file__).resolve().parents[1] / "gamehub" / "app.py"
        tree = ast.parse(source.read_text(encoding="utf-8"))
        fn = next(n for n in tree.body
                  if isinstance(n, ast.FunctionDef) and n.name == "_events_bump_on_command")
        fn.decorator_list = []
        bumps = []
        ns = {"request": types.SimpleNamespace(method=method, path=path),
              "command_token": command_token,
              "events_mod": types.SimpleNamespace(bump=lambda: bumps.append(1))}
        exec(compile(ast.Module(body=[fn], type_ignores=[]), "app.py", "exec"), ns)
        return ns["_events_bump_on_command"], bumps

    def test_comando_aceito_avisa(self):
        fn, bumps = self._fn("POST", "/api/lights")
        fn(types.SimpleNamespace(status_code=200))
        self.assertEqual(bumps, [1])

    def test_hello_leitura_e_erro_nao_avisam(self):
        for method, path, status in (("POST", "/api/pc/hello", 200),
                                     ("GET", "/api/panel", 200),
                                     ("POST", "/api/lights", 401),
                                     ("POST", "/api/refresh", 200)):
            fn, bumps = self._fn(method, path)
            fn(types.SimpleNamespace(status_code=status))
            self.assertEqual(bumps, [], (method, path, status))

if __name__ == "__main__":
    unittest.main()
