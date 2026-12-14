"""Fiação do site da Fase 1: Consumo, Luzes e Servidor, sem aba nova."""
import unittest
from pathlib import Path

STATIC = Path(__file__).resolve().parents[1] / "gamehub" / "static"


def read(name):
    return (STATIC / name).read_text(encoding="utf-8")


class Phase1SiteTests(unittest.TestCase):
    def test_consumo_medido_e_estimado_separados_e_editavel(self):
        js = read("energy.js")
        self.assertIn("/api/energy/estimate", js)
        self.assertIn("/api/energy/profiles", js)
        self.assertIn("Medido · hoje", js)
        self.assertIn("Estimado · hoje", js)
        self.assertIn("a calibrar", js)
        self.assertIn("data-est-watts", js)
        self.assertIn("data-est-room", js)
        self.assertIn("data-est-enabled", js)
        self.assertIn("data-est-measured", js)

    def test_luzes_adaptativa_na_aba_existente(self):
        js = read("app.js")
        self.assertIn("/api/lights/adaptive", js)
        self.assertIn("Luz adaptativa", js)
        self.assertIn("Somente observar", js)
        self.assertIn("aproximação RGB", js)

    def test_servidor_ota_com_token_sem_aba_nova(self):
        html = read("index.html")
        self.assertIn('id="server-ota-file"', html)
        self.assertIn('accept=".bin"', html)
        self.assertIn('id="server-ota-send"', html)
        self.assertNotIn('data-tab="ota"', html)
        self.assertNotIn('data-tab="energia"', html)
        js = read("server.js")
        self.assertIn("/api/system/guition-ota", js)
        self.assertIn("FormData", js)


if __name__ == "__main__":
    unittest.main()
