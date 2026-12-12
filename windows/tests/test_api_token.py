"""Token de comando do app Windows, só com valor fictício e sessão falsa."""
import os, sys, unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from gamehub_app import api as api_mod

FAKE = "token-ficticio-de-teste"

class FakeResponse:
    def raise_for_status(self): pass
    def json(self): return {"ok": True}

class FakeSession:
    def __init__(self): self.calls = []
    def post(self, url, json=None, timeout=None, headers=None):
        self.calls.append((url, json, timeout, headers))
        return FakeResponse()
    def get(self, url, timeout=None):
        self.calls.append((url, None, timeout, None))
        return FakeResponse()

def make_api(token=""):
    with patch.dict(os.environ, {}, clear=True):
        a = api_mod.Api(host="192.0.2.1", token=token)
    a.http = FakeSession()
    return a

class Resolution(unittest.TestCase):
    def test_ambiente_vence_salvo(self):
        self.assertEqual(api_mod.command_token({"GAMEHUB_COMMAND_TOKEN": " do-ambiente "}, "salvo"),
                         "do-ambiente")

    def test_salvo_quando_sem_ambiente(self):
        self.assertEqual(api_mod.command_token({}, " salvo "), "salvo")
        self.assertEqual(api_mod.command_token({}, ""), "")

class Headers(unittest.TestCase):
    def test_comando_leva_token(self):
        a = make_api(FAKE)
        a.post("/api/lights", {"scene": "jogar"})
        self.assertEqual(a.http.calls[0][3], {"X-GameHub-Token": FAKE})

    def test_hello_isento_e_leitura_sem_token(self):
        a = make_api(FAKE)
        a.post("/api/pc/hello", {})
        a.get("/api/state")
        self.assertIsNone(a.http.calls[0][3])
        self.assertIsNone(a.http.calls[1][3])

    def test_sem_token_comportamento_atual(self):
        a = make_api()
        a.post("/api/lights", {"scene": "jogar"})
        self.assertIsNone(a.http.calls[0][3])

    def test_ambiente_no_construtor(self):
        with patch.dict(os.environ, {"GAMEHUB_COMMAND_TOKEN": FAKE}):
            a = api_mod.Api(host="192.0.2.1", token="outro")
        self.assertEqual(a.token, FAKE)

if __name__ == "__main__":
    unittest.main()
