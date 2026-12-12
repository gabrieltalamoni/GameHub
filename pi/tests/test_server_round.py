import json, os, sys, tempfile, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
os.environ.setdefault("GAMEHUB_DATA", tempfile.mkdtemp())
import backup, command_token, server_health

class Health(unittest.TestCase):
    def test_throttled_0x50005(self):
        p = server_health.parse_throttled(0x50005)
        self.assertTrue(p["undervoltage_now"] and p["throttled_now"])
        self.assertTrue(p["undervoltage_since_boot"])
    def test_alerts(self):
        h = {"power": server_health.parse_throttled(0x1), "temperature": 82,
             "disk_total": 100, "disk_free": 50, "backup": {"known": True, "age_hours": 72}}
        self.assertEqual(len(server_health.alerts(h)), 3)

class Backup(unittest.TestCase):
    def test_create_verify_restore_retention(self):
        with tempfile.TemporaryDirectory() as td:
            data, dest = Path(td)/"data", Path(td)/"backups"
            data.mkdir(); (data/"config.json").write_text("{}"); (data/"history.db").write_bytes(b"db")
            (data/"img").mkdir(); (data/"img"/"x.json").write_text("{}")
            for i in range(3):
                s = backup.create(data, dest, keep=2, now=1700000000+i*10)
            self.assertEqual(len(list(dest.glob("*.tar.gz"))), 2)
            v = backup.verify(dest/s["file"]); self.assertTrue(v["ok"]); self.assertEqual(len(v["files"]), 2)
            restored = backup.restore_test(dest/s["file"], Path(td)/"restore")
            self.assertIn("config.json", restored)
            self.assertTrue(backup.status(dest, now=1700000000+3600)["known"])

class Token(unittest.TestCase):
    def test_disabled_by_default(self):
        os.environ.pop("GAMEHUB_COMMAND_TOKEN", None)
        self.assertFalse(command_token.enabled())

if __name__ == "__main__": unittest.main()
