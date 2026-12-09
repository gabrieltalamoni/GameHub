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

    async def test_notification_between_threads_and_atomic_gif(self):
        import threading
        seen=[]
        async def other():
            async with turn("csr-v2",device="strip",priority=0):
                seen.append("light")
        async with turn("csr-v2",device="pixel"):
            thread=threading.Thread(target=lambda:asyncio.run(other()))
            thread.start()
            await asyncio.sleep(.02)
            seen.extend(["gif window","gif ack"])
        await asyncio.to_thread(thread.join,2)
        self.assertEqual(seen,["gif window","gif ack","light"])

    async def test_priority_fifo_age_and_superseded_adjustment(self):
        import ble_radio as radio
        from unittest.mock import patch
        seen=[]
        async def submit(name,priority,replace="",barrier=False):
            async with turn("priority",device="strip",operation=name,priority=priority,
                            replace=replace,barrier=barrier):
                seen.append(name)
        async with turn("priority"):
            tasks=[]
            for name,priority,repl,barrier in [("query",3,"",False),("old",1,"brightness",False),
                                              ("new",1,"brightness",False),("off",0,"",True),
                                              ("on",0,"",True)]:
                tasks.append(asyncio.create_task(submit(name,priority,repl,barrier)))
            await asyncio.sleep(0)
        results=await asyncio.gather(*tasks,return_exceptions=True)
        self.assertIsInstance(results[1],radio.Superseded)
        self.assertIsInstance(results[2],radio.Superseded)
        self.assertEqual(seen,["off","on","query"])
        with patch.object(radio,"AGING_SECONDS",.01):
            async with turn("priority"):
                low=asyncio.create_task(submit("old-query",3))
                await asyncio.sleep(.05)
                high=asyncio.create_task(submit("power",0))
                await asyncio.sleep(0)
            await asyncio.gather(low,high)
        self.assertEqual(seen[-2:],["old-query","power"])

    async def test_timeout_cancel_holder_and_protocol_error_release(self):
        entered=asyncio.Event()
        async def hold():
            async with turn("errors"):
                entered.set()
                await asyncio.Future()
        holder=asyncio.create_task(hold())
        await entered.wait()
        with self.assertRaises(TimeoutError):
            async with turn("errors",timeout=.02):
                self.fail()
        holder.cancel()
        await asyncio.gather(holder,return_exceptions=True)
        with self.assertRaises(OSError):
            async with turn("errors",device="broken"):
                raise OSError()
        async with turn("errors",device="other"):
            pass

    async def test_controller_identity_removal_reconnect_and_renumber(self):
        import ble_radio as radio
        from unittest.mock import patch
        from tempfile import TemporaryDirectory
        from ble_inventory import inventory
        with TemporaryDirectory() as folder:
            root=Path(folder)
            def make(hci,address):
                p=root/hci
                p.mkdir()
                (p/"address").write_text(address)
                (p/"device").mkdir()
                (p/"device"/"idVendor").write_text("0a12")
            make("hci0","AA")
            make("hci1","BB")
            radios=inventory(root)
            old=radios["hci0"]["identity"]
            with patch.object(radio,"_policy",dict(mode="multiple",routes={"ipixel":old},adapter="")),patch.object(radio,"_bindings",{}):
                self.assertEqual(radio.resolve("ipixel","hci1",radios),(old,"hci0"))
                with self.assertRaises(ConnectionError):
                    radio.resolve("ipixel","hci1",{"hci1":radios["hci1"]})
                new={"hci2":dict(radios["hci0"],hci="hci2")}
                self.assertEqual(radio.resolve("ipixel","hci0",new),(old,"hci2"))
                new["hci2"]["vendor"]="0bda"
                with self.assertRaises(ConnectionError):
                    radio.resolve("jbl","hci2",new)

    async def test_breaker_is_per_device_and_queue_is_bounded(self):
        import ble_radio as radio
        from unittest.mock import patch
        for i in range(3):
            with self.assertRaises(OSError):
                async with turn("breaker",device="failed"):
                    raise OSError("timeout")
        with self.assertRaises(ConnectionError):
            async with turn("breaker",device="failed"):
                self.fail()
        async with turn("breaker",device="healthy"):
            with patch.object(radio,"MAX_WAITERS",0), self.assertRaises(BufferError):
                async with turn("breaker",device="next"):
                    self.fail()

    async def test_performance_fallback_drains_owned_session(self):
        import ble_radio as radio
        from unittest.mock import patch,AsyncMock
        csr=dict(hci="hci0",identity="usb-A@AA",port="usb-A",address="AA",vendor="0a12")
        close=AsyncMock()
        with patch.object(radio,"inventory",return_value={"hci0":csr}),patch.object(radio,"_policy",None),patch.object(radio,"_fallback",False),patch.object(radio,"_bindings",{}),patch.object(radio,"_retained",{}),patch.object(radio,"_lanes",{}):
            radio.configure({"mode":"performance","adapter":"AA","validated":True})
            async with turn("hci0",device="sp110e:a"):
                self.assertTrue(radio.hold_session(close))
            for i in range(3):
                with self.assertRaises(OSError):
                    async with turn("hci0",device="ipixel"):
                        raise OSError("simulado")
            async with turn("hci0",device="jbl"):
                close.assert_awaited_once()
                self.assertFalse(radio.persistent())
            self.assertTrue(radio.diagnostics()["fallback"])

    async def test_sp110e_failure_does_not_block_second_strip(self):
        import lights
        from unittest.mock import patch,AsyncMock
        fake=AsyncMock(side_effect=[OSError("fita ausente"),{"on":True}])
        with patch.object(lights.partylight,"adapters",return_value={"fake":"0a12"}),patch.object(lights,"_ws_do",fake):
            with self.assertRaises(OSError):
                await lights._ws_locked({"id":"a"},[])
            self.assertEqual(await lights._ws_locked({"id":"b"},[]),{"on":True})

    async def test_waiting_slider_keeps_latest_value(self):
        import ble_radio as radio
        seen=[]
        async def adjust(value):
            async with turn("slider",device="sp110e:1",replace="brightness"):
                seen.append(value)
        async with turn("slider"):
            jobs=[asyncio.create_task(adjust(n)) for n in (20,40,80)]
            await asyncio.sleep(0)
        result=await asyncio.gather(*jobs,return_exceptions=True)
        self.assertEqual(seen,[80])
        self.assertIsInstance(result[0],radio.Superseded)

    async def test_jbl_partial_is_distinct_from_success(self):
        import ble_radio as radio
        async with turn("partial-jbl",device="jbl"):
            radio.mark_partial()
        lane=radio.diagnostics()["lanes"]["partial-jbl"]
        self.assertEqual((lane["partial"],lane["completed"],lane["success"]),(1,0,0))
