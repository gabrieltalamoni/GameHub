import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))

import lights  # noqa: E402


class WSAdapterTests(unittest.TestCase):
    def test_usb_vendor_survives_hci_reordering(self):
        cfg = {"ws_adapter_vendor": "0a12"}
        self.assertEqual(lights.pick_ws_adapter(cfg, {"hci0": "0bda", "hci1": "0a12"}), "hci1")
        self.assertEqual(lights.pick_ws_adapter(cfg, {"hci0": "0a12", "hci1": "0bda"}), "hci0")

    def test_realtek_fallback_keeps_existing_installations_working(self):
        self.assertEqual(lights.pick_ws_adapter({}, {"hci0": "0bda", "hci1": "0a12"}), "hci0")
        self.assertEqual(lights.pick_ws_adapter({"ws_adapter_vendor": "0a12"}, {"hci0": "0bda"}), "hci0")
