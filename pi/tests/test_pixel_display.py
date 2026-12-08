import asyncio
import copy
import io
import sys
import unittest
from pathlib import Path
from unittest.mock import AsyncMock, Mock, patch
from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"gamehub"))
import pixel_art
import pixel_display as px
import pixel_events


class DisplayTests(unittest.TestCase):
    def setUp(self):
        self.now=0
        self.cfg=px.defaults()
        self.cfg.update(address="AA:BB:CC:DD:EE:FF",power=True)
        self.p=px.Display(self.cfg,Mock(),lambda:self.now)
        self.send=Mock()

    def test_restore_after_preemption_and_dedup(self):
        self.p.change({"manual":{**px.BASE,"message":"Minha sala"}})
        self.p.event("home","Porta","door1")
        self.p.event("home","Porta","door1")
        self.p.tick(self.send)
        self.assertEqual(len(self.p.queue),1)
        self.now=3
        self.p.event("temperature","36 C","sensor")
        self.p.tick(self.send)
        self.assertEqual(self.p.showing["priority"],95)
        self.now=14
        self.p.tick(self.send)
        self.assertEqual(self.p.showing["priority"],40)
        self.now=22
        self.p.tick(self.send)
        self.assertEqual(self.p.last_sent,"Minha sala")
        self.p.tick(self.send)
        self.assertEqual(self.send.call_count,4)

    def test_off_supersedes_inflight_then_survives_restart(self):
        def switch_off(addr,adapter,item,wake,current):
            self.p.change({"power":False,"power_requested":True})
            self.assertFalse(current())
        self.p.tick(switch_off)
        self.p.event("achievement","A","1")
        self.p.context_event("mode","Jogo",{})
        self.p.tick(self.send)
        self.assertIsNone(self.send.call_args.args[2])
        self.assertFalse(self.send.call_args.args[3])
        p=px.Display(self.p.cfg,Mock())
        p.event("home","Porta","evt")
        self.assertIsNone(p.select())
        self.assertFalse(p.queue)

    def test_hours_rules_and_retry(self):
        for at,yes in [("23:01",True),("07:59",True),("08:00",False)]:
            self.assertEqual(px.in_window("22:00","08:00",at),yes)
        self.assertTrue(px.in_window("00:00","00:00","15:00"))
        self.cfg["rules"]["home"]["enabled"]=False
        self.p.event("home","Porta","x")
        self.assertFalse(self.p.queue)
        self.p.tick(Mock(side_effect=OSError()))
        self.p.tick(self.send)
        self.send.assert_not_called()
        self.now=11
        self.p.tick(self.send)
        self.assertEqual(self.p.report,"Enviado ao letreiro")

    def test_originals_and_text(self):
        for gif in pixel_art.ICONS:
            with Image.open(pixel_art.ASSETS/(gif+".gif")) as image:
                self.assertEqual(image.size,(64,16))
                self.assertGreater(image.n_frames,1)
        with Image.open(io.BytesIO(pixel_art.compose("Iluminação", "casa","#99ee22"))) as image:
            self.assertEqual(image.size,(64,16))
            self.assertGreater(image.n_frames,1)

    def test_no_initial_replay_then_game_change(self):
        observer=pixel_events.Observer(self.p)
        state={"profiles":{"psn":{"configured":True,"ok":True,"now_playing":"A"}},"achs":[]}
        doc={"targets":{}}
        observer.sample(state,{},doc)
        self.assertFalse(self.p.queue)
        state["profiles"]["psn"]["now_playing"]="B"
        observer.sample(state,{},doc)
        self.assertEqual({x["message"] for x in self.p.queue},{"Jogo encerrado: A","Jogo iniciado: B"})

    def test_input_validation(self):
        for key,value in [("brightness",False),("gif","../x"),("color","bad"),("message","")]:
            with self.assertRaises(ValueError):px.checked({**px.BASE,key:value})
        with self.assertRaises(ValueError):px.checked({**self.cfg["rules"]["home"],"end":"26:00"},True)

    def test_delivery_reads_cached_info_before_sending(self):
        client=Mock()
        client.connect=AsyncMock(return_value=None)
        client.get_device_info.return_value=Mock(width=64,height=16)
        client.disconnect=AsyncMock(side_effect=EOFError())
        client.set_power=AsyncMock()
        client.set_brightness=AsyncMock()
        client.send_image_hex=AsyncMock()
        client._session.execute_command=AsyncMock()
        with patch("bleak.BleakScanner.find_device_by_address",new=AsyncMock(return_value=object())), patch("pypixelcolor.AsyncClient",return_value=client):
            asyncio.run(px.deliver("addr","hci0",px.BASE,True,lambda:True))
            client.set_power.assert_awaited_once_with(True)
            client._session.execute_command.assert_awaited_once()
            asyncio.run(px.deliver("addr","hci0",None,False,lambda:True))
            self.assertEqual(client.send_image_hex.await_args.args[1], "png")
            client.set_power.assert_awaited_once_with(True)
            client.set_time=AsyncMock()
            client.set_clock_mode=AsyncMock()
            asyncio.run(px.deliver("addr","hci0",{**px.BASE,"visual":"clock"},False,lambda:True))
            client.set_time.assert_not_awaited()
            client.set_clock_mode.assert_awaited_once_with(style=1,show_date=False,format_24=True)
            for name in pixel_art.PANORAMAS:
                asyncio.run(px.deliver("addr","hci0",{**px.BASE,"visual":name},False,lambda:True))
                builder, payload = client._session.execute_command.await_args.args
                plan = builder(payload)
                self.assertEqual(plan.chunk_size,20)
                self.assertTrue(list(plan.windows)[0].data.endswith(payload))
                with Image.open(io.BytesIO(payload)) as gif:
                    self.assertEqual(gif.size,(64,16))
                    self.assertGreater(gif.n_frames,1)

    def test_visual_preview_starts_after_delivery(self):
        self.p.event("home","Porta","door")
        self.p.change({"manual":{**px.BASE,"visual":"orbita","message":"Órbita"}})
        self.now=20
        self.p.tick(self.send)
        self.assertEqual(self.p.last_sent,"Órbita")
        self.now=49
        self.assertEqual(self.p.select()["visual"],"orbita")
        self.now=51
        self.assertIn("Porta",self.p.select()["message"])

    def test_ambient_rotates_after_delivery_and_respects_off(self):
        self.p.change({"manual":{**px.BASE,"visual":"ambient","minutes":1}})
        self.p.tick(self.send)
        self.assertEqual(self.p.last_sent,"Recife de coral")
        self.now=59
        self.p.tick(self.send)
        self.send.assert_called_once()
        self.now=60
        self.p.tick(self.send)
        self.assertEqual(self.p.last_sent,"Aurora boreal")
        self.p.change({"power":False,"power_requested":True})
        self.now=180
        self.p.tick(self.send)
        self.assertIsNone(self.send.call_args.args[2])

    def test_uploaded_gif_api_preview_rotation_and_off(self):
        from flask import Flask
        from tempfile import TemporaryDirectory
        app=Flask(__name__)
        app.register_blueprint(px.bp)
        client=app.test_client()
        self.p.change({"power":False})
        with TemporaryDirectory() as directory, patch.object(px,"display",self.p), patch.object(px.store,"DATA_DIR",directory):
            url="/api/pixel-display/uploads"
            original=(pixel_art.ASSETS/"recife.gif").read_bytes()
            self.assertEqual(client.post(url,data=b"incorrect").status_code,400)
            self.assertEqual(client.post(url,data=b"X"*(4*1024*1024+1)).status_code,413)
            result=client.post(url+"?name=Teste&ambient=1",data=original)
            self.assertEqual(result.status_code,200)
            key=result.json["id"]
            with client.get(url+"/"+key) as response:
                with Image.open(io.BytesIO(response.data)) as gif:
                    self.assertEqual(gif.size,(64,16))
                    self.assertGreater(gif.n_frames,1)
            endpoint="/api/pixel-display"
            self.assertTrue(client.post(endpoint,json={"action":"visual","mode":key}).json["ok"])
            self.assertFalse(self.p.cfg["power"])
            client.post(endpoint,json={"action":"ambient","minutes":1,"brightness":20})
            self.p.change({"power":True})
            self.p.ambient_index=len(px.ROTATION)
            self.p.tick(self.send)
            self.assertEqual(self.p.last_sent,"Teste")
