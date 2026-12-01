"""Séries intradiárias dos minigráficos: dados reais, lacunas honestas, sem nuvem."""
import sys
import tempfile
import unittest
from datetime import datetime, timezone
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import energy_history as energy
import store
import temperature_history as temperature


def ts(text):
    return datetime.fromisoformat(text).replace(tzinfo=timezone.utc).timestamp()


class IntradayTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.dbpatch = patch.object(store, "DB_PATH", str(Path(self.folder.name) / "history.db"))
        self.dbpatch.start()
        energy._last_write = 0.0
        energy._last_day = ""
        temperature._cache.clear()
        self.now = ts("2026-11-25T16:00:00")
        self.plugs = [{"id": "a", "name": "Tomada da TV", "meter": {"w": 100}, "online": True},
                      {"id": "b", "name": "Tomada do PC", "meter": {"w": 300}, "online": True}]

    def tearDown(self):
        self.dbpatch.stop()
        self.folder.cleanup()

    # -- temperatura ---------------------------------------------------------

    def test_temperatura_media_por_balde_de_trinta_minutos(self):
        temperature.record_samples("s1", "Cima fora", [(20.0, self.now - 60), (22.0, self.now - 120)], now=self.now)
        series = temperature.intraday(["s1"], now=self.now)["s1"]
        self.assertEqual(len(series["points"]), 48)
        self.assertEqual(series["step"], 1800)
        found = [p for p in series["points"] if p[1] is not None]
        self.assertEqual(len(found), 1)
        self.assertEqual(found[0][1], 21.0)
        self.assertEqual(found[0][0], int((self.now - 60) // 1800 * 1800))

    def test_temperatura_sem_amostra_fica_nula_sem_interpolar(self):
        temperature.record_samples("s1", "Cima fora", [(20.0, self.now - 60)], now=self.now)
        points = temperature.intraday(["s1"], now=self.now)["s1"]["points"]
        self.assertEqual(sum(1 for p in points if p[1] is not None), 1)
        self.assertTrue(all(p[1] is None for p in points[:-2]))

    def test_temperatura_sensor_desconhecido_nao_inventa_serie(self):
        series = temperature.intraday(["nao-existe"], now=self.now)
        self.assertEqual(series["nao-existe"]["points"], [[series["nao-existe"]["from"] + i * 1800, None]
                                                          for i in range(48)])

    # -- energia -------------------------------------------------------------

    def bucket(self, moment):
        return int(moment // energy.INTRADAY_STEP * energy.INTRADAY_STEP)

    def test_energia_acumulada_por_balde(self):
        energy.record_totals("2026-11-25", {"a": 0.5, "b": 0.25}, self.plugs, now=self.now, force=True)
        later = self.now + energy.INTRADAY_STEP
        energy.record_totals("2026-11-25", {"a": 0.8, "b": 0.4}, self.plugs, now=later, force=True)
        series = energy.intraday(self.plugs, now=later)
        self.assertEqual(series["date"], "2026-11-25")
        self.assertEqual(len(series["points"]), 48)
        found = {p[0]: p[1] for p in series["points"] if p[1] is not None}
        self.assertEqual(found[self.bucket(self.now)], 0.75)
        self.assertEqual(found[self.bucket(later)], 1.2)
        self.assertTrue(series["has_data"])

    def test_energia_mesmo_balde_nao_duplica(self):
        energy.record_totals("2026-11-25", {"a": 0.5}, self.plugs, now=self.now, force=True)
        energy.record_totals("2026-11-25", {"a": 0.9}, self.plugs, now=self.now + 60, force=True)
        series = energy.intraday(self.plugs, now=self.now + 60)
        found = [p for p in series["points"] if p[1] is not None]
        self.assertEqual(len(found), 1)
        self.assertEqual(found[0][1], 0.9)

    def test_energia_sem_amostras_nao_desenha_curva(self):
        series = energy.intraday(self.plugs, now=self.now)
        self.assertFalse(series["has_data"])
        self.assertTrue(all(p[1] is None for p in series["points"]))

    def test_energia_retencao_curta_da_curva(self):
        old = ts("2026-11-10T16:00:00")
        energy.record_totals("2026-11-10", {"a": 1.0}, self.plugs, now=old, force=True)
        energy.record_totals("2026-11-25", {"a": 1.0}, self.plugs, now=self.now, force=True)
        with energy.database() as con:
            self.assertEqual(con.execute("SELECT COUNT(*) FROM energy_intraday WHERE day='2026-11-10'").fetchone()[0], 0)
            self.assertEqual(con.execute("SELECT COUNT(*) FROM energy_intraday WHERE day='2026-11-25'").fetchone()[0], 1)

    def test_energia_nao_altera_totais_diarios(self):
        energy.record_totals("2026-11-25", {"a": 1.5, "b": 0.25}, self.plugs, now=self.now, force=True)
        data = energy.history(self.plugs, 0, now=self.now)
        self.assertEqual(data["today_kwh"], 1.75)
        self.assertEqual(data["devices"][0]["today"], 1.5)


if __name__ == "__main__":
    unittest.main()
