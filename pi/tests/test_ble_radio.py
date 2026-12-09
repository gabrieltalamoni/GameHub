import asyncio
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"gamehub"))
from ble_radio import turn


class RadioTests(unittest.IsolatedAsyncioTestCase):
    async def test_fifo_cancellation_and_separate_radios(self):
        order = []
        async def use(adapter, name):
            async with turn(adapter):
                order.append(name)
        async with turn("hci0"):
            pending = [asyncio.create_task(use("hci0", name)) for name in ("first","cancel","last")]
            await asyncio.sleep(0)
            pending[1].cancel()
            await asyncio.gather(pending[1],return_exceptions=True)
            await use("hci1","other")
            self.assertEqual(order,["other"])
        await asyncio.gather(pending[0],pending[2])
        self.assertEqual(order,["other","first","last"])
