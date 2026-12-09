"""Automação local do letreiro. Um consumidor serializa toda a saída BLE."""
import asyncio
import copy
import logging
import re
import threading
import time
from collections import OrderedDict
from flask import Blueprint, jsonify, request, send_from_directory
import store
import pixel_upload
from pathlib import Path
from PIL import Image
import pixel_art
import ble_radio

log = logging.getLogger("gamehub")
EVENTS = {
    "scheduled": ("Agendamento", "casa", 45),
    "scene": ("Cena", "jogar", 35), "mode": ("Modo de exibição", "cinema", 35),
    "achievement": ("Conquista", "trofeu", 80), "game_start": ("Jogo iniciado", "jogar", 55),
    "game_end": ("Jogo encerrado", "noite", 50), "platform": ("Plataforma", "jogar", 52),
    "device_on": ("Equipamento ligado", "energia", 45), "device_off": ("Equipamento desligado", "noite", 45),
    "temperature": ("Temperatura alta", "alerta", 95), "home": ("Casa", "casa", 40),
    "failure": ("Falha de comunicação", "alerta", 90), "recovery": ("Conexão recuperada", "energia", 60),
}
BASE = {"message":"GameHub","gif":"casa","color":"#80dfad","brightness":32}
FILE = "pixel-display.json"
ROTATION = ("recife","aurora","farol","orbita","vagalumes","arcade","baloes")



def defaults():
    rules = {k:{**BASE,"enabled":k!="scheduled","message":"{evento}: {valor}","gif":gif,
                "priority":priority,"duration":10,"start":"00:00","end":"00:00","after":"previous"}
             for k, (_,gif,priority) in EVENTS.items()}
    return {"address":"","adapter":"hci0","power_requested":False,"power":False,"manual":None,"rules":rules,"threshold":32}


def in_window(start, end, clock):
    if start == end:
        return True
    return start <= clock < end if start < end else clock >= start or clock < end


def checked(value, rule=False):
    if not isinstance(value,dict):
        raise ValueError("Configuração inválida.")
    keys = set(BASE) | ({"enabled","priority","duration","start","end","after"} if rule else set())
    if set(value)!=keys:
        raise ValueError("Campos incompletos ou desconhecidos.")
    if not isinstance(value["message"],str) or not 1 <= len(value["message"].strip()) <= 80:
        raise ValueError("Informe uma mensagem de até 80 caracteres.")
    if value["gif"] not in pixel_art.ICONS or not re.fullmatch(r"#[a-fA-F0-9]{6}",str(value["color"])):
        raise ValueError("GIF ou cor inválida.")
    bounds={"brightness":(1,100)}
    if rule:
        bounds.update(priority=(0,100),duration=(2,300))
        if type(value["enabled"]) is not bool or value["after"] not in ("previous","context"):
            raise ValueError("Regra inválida.")
        for key in ("start","end"):
            if not re.fullmatch(r"(?:[01]\d|2[0-3]):[0-5]\d",str(value[key])):
                raise ValueError("Horário inválido.")
    for k,(low,high) in bounds.items():
        if type(value[k]) is not int or not low<=value[k]<=high:
            raise ValueError("Valor inválido: "+k)
    return dict(value)


class Display:
    def __init__(self, settings, save, clock=time.monotonic):
        self.cfg=settings
        self.save=save
        self.clock=clock
        self.lock=threading.RLock()
        self.context=dict(settings.get("context",BASE))
        self.queue=[]
        self.seen=OrderedDict()
        self.serial=0
        self.power_epoch=0
        self.last=None
        self.report="Aguardando configuração"
        self.error=""
        self.next_try=0
        self.failures=0
        self.last_sent=""
        self.showing=None
        self.ambient_index=0
        self.ambient_due=None
        self.preview_until=0

    def change(self, patch):
        with self.lock:
            new={**self.cfg,**patch}
            self.save(new)
            self.cfg=new
            if "power" in patch or "address" in patch or "adapter" in patch:
                self.power_epoch+=1
                self.queue.clear()
                self.showing=None
                self.last=None
                self.next_try=0
                self.failures=0
            if "manual" in patch or "power" in patch:
                self.ambient_due=None
                manual = new.get("manual") or {}
                self.preview_until = float("inf") if new["power"] and manual.get("visual") else 0
            if "rules" in patch:
                self.queue.clear()

    def event(self, kind, value, key):
        with self.lock:
            rule=self.cfg["rules"][kind]
            now=self.clock()
            if not self.cfg["power"] or not rule["enabled"] or not in_window(rule["start"],rule["end"],time.strftime("%H:%M")):
                return
            token=(kind,key)
            if token in self.seen and now-self.seen[token]<120:
                return
            self.seen[token]=now
            self.seen.move_to_end(token)
            if len(self.seen)>256:self.seen.popitem(last=False)
            self.serial+=1
            item={**rule,"message":rule["message"].replace("{evento}",EVENTS[kind][0]).replace("{valor}",str(value))[:80],
                  "serial":self.serial,"until":None,"stale":now+120}
            self.queue.append(item)
            self.queue.sort(key=lambda x:(-x["priority"],x["serial"]))
            del self.queue[12:]

    def select(self):
        now=self.clock()
        for item in list(self.queue):
            if (item["until"] if item["until"] is not None else item["stale"])<=now:
                self.queue.remove(item)
                if item["until"] is not None and item["after"]=="context" and self.cfg["manual"]:
                    self.change({"manual":None})
        if not self.cfg["power"]:
            return None
        if self.preview_until > now and self.cfg["manual"]:
            return self.cfg["manual"]
        return self.queue[0] if self.queue else self.cfg["manual"] or self.context

    def context_event(self,kind,name,style):
        with self.lock:
            content={**BASE,**style,"message":name}
            if content!=self.context:
                self.change({"context":content})
                self.context=content
            self.event(kind,name,name)

    def tick(self, transport):
        with self.lock:
            addr=self.cfg["address"]
            if not addr or (not self.cfg["power"] and not self.cfg.get("power_requested")) or self.clock()<self.next_try:return
            source=self.select()
            item=source
            ambient=bool(source and source.get("visual")=="ambient")
            if ambient:
                uploads=self.cfg.get("uploads",{})
                rotation=ROTATION+tuple(k for k,v in uploads.items() if v["ambient"])
                if self.ambient_due is not None and self.clock() >= self.ambient_due:
                    self.ambient_index=(self.ambient_index+1)%len(rotation)
                    self.ambient_due=None
                name=rotation[self.ambient_index % len(rotation)]
                item={**source,"visual":name,"message":pixel_art.PANORAMAS.get(name) or uploads[name]["name"]}
            epoch=self.power_epoch
            key=(epoch,tuple(item[k] for k in BASE),item.get("serial"),item.get("visual")) if item else (epoch,None)
            if self.last==key:
                if ambient and self.ambient_due is None:
                    self.ambient_due=self.clock()+60*source["minutes"]
                if self.preview_until == float("inf") and source is self.cfg["manual"]:
                    self.preview_until = self.clock()+30
                return
            previous=self.showing
            if previous in self.queue and previous is not item and previous.get("until") is not None:
                previous["duration"]=max(1,previous["until"]-self.clock())
                previous["until"]=None
                previous["stale"]=self.clock()+600
            self.showing=None
            if self.failures: ble_radio.record("ipixel","retentativa")
            adapter=self.cfg["adapter"]
            wake=bool(item and (self.last is None or self.last[0]!=epoch))
            self.report="Enviando"
        try:
            priority = (ble_radio.POWER if wake or item is None else
                        ble_radio.BACKGROUND if ambient or item.get("serial") else
                        ble_radio.MANUAL if source is self.cfg["manual"] else ble_radio.NORMAL)
            with ble_radio.priority(priority):
                transport(addr,adapter,item,wake,lambda:self.power_epoch==epoch)
        except Exception as exc:
            with self.lock:
                if epoch==self.power_epoch:
                    self.failures+=1
                    self.next_try=self.clock()+min(300,10*2**min(5,self.failures-1))
                    log.warning("Pixel Display: falha BLE: %s: %s", type(exc).__name__, exc)
                    self.error=type(exc).__name__
                    self.report="Sem confirmação BLE"
            return
        with self.lock:
            if epoch!=self.power_epoch:return
            self.last=key
            if ambient and source is self.cfg["manual"]:
                self.ambient_due=self.clock()+60*source["minutes"]
            if source is self.cfg["manual"] and self.preview_until == float("inf"):
                self.preview_until = self.clock()+30
            self.showing=item if item and item.get("serial") else None
            self.report="Enviado ao letreiro" if item else "Desligamento enviado"
            self.error=""
            self.failures=0
            self.last_sent=item["message"] if item else ""
            if item and item.get("serial") and item["until"] is None:
                item["until"]=self.clock()+item["duration"]


def compact_gif_plan(image):
    """O GIF já tem a resolução nativa. Use escritas que cabem no MTU BLE mínimo."""
    from pypixelcolor.commands.send_image import send_image_hex
    plan = send_image_hex(image.hex(), ".gif", save_slot=0)
    plan.chunk_size = 20
    return plan


async def deliver(address, adapter, item, wake, current):
    from bleak import BleakScanner
    from pypixelcolor import AsyncClient
    device=await BleakScanner.find_device_by_address(address,timeout=5,adapter=adapter)
    if not device:raise ConnectionError("Letreiro fora de alcance")
    client=AsyncClient(device)
    delivered=False
    try:
        started=time.monotonic()
        await client.connect()
        ble_radio.record("ipixel","conexão",seconds=time.monotonic()-started)
        info=client.get_device_info()
        if (info.width,info.height)!=(64,16):raise ValueError("Dimensões divergentes")
        if not current():return
        if item is None:
            await client.send_image_hex(pixel_art.black_screen().hex(), "png", save_slot=0)
        else:
            if not current():return
            if wake:await client.set_power(True)
            if not current():return
            await client.set_brightness(item["brightness"])
            if not current():return
            mode = item.get("visual")
            if mode == "clock":
                # The device-info handshake already sets local time.
                await client.set_clock_mode(style=1, show_date=False, format_24=True)
            else:
                if mode and re.fullmatch(r"gif-[0-9a-f]{64}",mode):
                    image=(Path(store.DATA_DIR)/"pixel-gifs"/(mode+".gif")).read_bytes()
                elif mode in pixel_art.PANORAMAS:
                    image = (pixel_art.ASSETS/(mode+".gif")).read_bytes()
                else:
                    image = pixel_art.compose(*(item[k] for k in ("message","gif","color")))
                if current():
                    # Em pypixelcolor 0.5.0, a sessão permite personalizar o plano de escrita.
                    started=time.monotonic()
                    await client._session.execute_command(compact_gif_plan, image)
                    ble_radio.record("ipixel","GIF confirmado",bytes=len(image),seconds=time.monotonic()-started)
        delivered=True
    finally:
        try:await client.disconnect()
        except Exception:
            log.warning("Pixel Display: desconexão sem confirmação (envio concluído=%s)", delivered)


def transport(*args):
    async def send():
        item=args[2]
        priority=ble_radio.requested_priority()
        async with ble_radio.turn(args[1],device="ipixel",operation="conteúdo" if item else "apagar",
                                  priority=priority,timeout=25) as adapter:
            if args[-1]():
                await asyncio.wait_for(deliver(args[0],adapter,*args[2:]),40)
    asyncio.run(send())


bp=Blueprint("pixel_display",__name__)
display=Display(store.load_json(FILE,defaults()),lambda value:store.save_json(FILE,value,private=True))


@bp.get("/pixel-display")
def page():
    return send_from_directory(pixel_art.ASSETS.parent,"pixel.html")


@bp.get("/api/pixel-display")
def status():
    with display.lock:
        return jsonify(config=copy.deepcopy(display.cfg),events={k:v[0] for k,v in EVENTS.items()},
                       gifs=list(pixel_art.ICONS),status=display.report,error=display.error,
                       sent=display.last_sent,queued=len(display.queue),context=display.context)


@bp.post("/api/pixel-display/uploads")
def upload_gif():
    limit=pixel_upload.MAX_INPUT
    if request.content_length and request.content_length > limit:
        return jsonify(ok=False,message="O limite é 4 MB por GIF."),413
    raw=request.stream.read(limit+1)
    if len(raw)>limit:
        return jsonify(ok=False,message="O limite é 4 MB por GIF."),413
    try:
        with pixel_upload.conversion_lock:
            content=pixel_upload.normalize(raw)
    except (OSError,ValueError,EOFError,Image.DecompressionBombError):
        return jsonify(ok=False,message="GIF inválido ou muito complexo. Reduza a resolução ou duração."),400
    name=(request.args.get("name","").strip() or "Meu GIF")[:70]
    with display.lock:
        uploads=dict(display.cfg.get("uploads",{}))
        key=pixel_upload.save(Path(store.DATA_DIR)/"pixel-gifs",content)
        uploads[key]={"name":name,"ambient":request.args.get("ambient")=="1"}
        display.change({"uploads":uploads})
    return jsonify(ok=True,id=key)


@bp.get("/api/pixel-display/uploads/<key>")
def uploaded_preview(key):
    if not re.fullmatch(r"gif-[0-9a-f]{64}",key) or key not in display.cfg.get("uploads",{}):
        return jsonify(ok=False),404
    return send_from_directory(Path(store.DATA_DIR)/"pixel-gifs",key+".gif",mimetype="image/gif")


@bp.post("/api/pixel-display")
def command():
    data=request.get_json(silent=True)
    if not isinstance(data,dict):return jsonify(ok=False,message="Pedido inválido."),400
    try:
        action=data.get("action")
        with display.lock:
            if action=="device":
                addr=str(data.get("address","")).upper()
                adapter=str(data.get("adapter",""))
                if not re.fullmatch(r"(?:[0-9A-F]{2}:){5}[0-9A-F]{2}",addr) or not re.fullmatch(r"hci\d+",adapter):
                    raise ValueError("Endereço ou adaptador inválido.")
                if display.cfg["power"]:raise ValueError("Desligue antes de trocar o dispositivo.")
                display.change({"address":addr,"adapter":adapter,"power_requested":False})
            elif action=="power" and type(data.get("on")) is bool:
                if not display.cfg["address"]:raise ValueError("Configure o endereço primeiro.")
                display.change({"power":data["on"],"power_requested":True})
            elif action=="ambient":
                minutes=data.get("minutes",5)
                if type(minutes) is not int or not 1<=minutes<=60:
                    raise ValueError("Escolha um intervalo de 1 a 60 minutos.")
                content=checked({**BASE,"message":"Ambiente","brightness":data.get("brightness",20)})
                display.change({"manual":{**content,"visual":"ambient","minutes":minutes}})
            elif action=="visual":
                modes = {"clock":"Relógio", **pixel_art.PANORAMAS}
                modes.update({k:v["name"] for k,v in display.cfg.get("uploads",{}).items()})
                mode = data.get("mode")
                if mode not in modes:
                    raise ValueError("Modo desconhecido.")
                level = data.get("brightness",32)
                content = checked({**BASE,"message":modes[mode],"brightness":level})
                display.change({"manual":{**content,"visual":mode}})
            elif action=="manual":
                display.change({"manual":checked(data.get("content"))})
            elif action=="auto":display.change({"manual":None})
            elif action=="rule" and data.get("event") in EVENTS:
                display.change({"rules":{**display.cfg["rules"],data["event"]:checked(data.get("rule"),True)}})
            elif action=="threshold" and type(data.get("value")) in (int,float) and 0<data["value"]<100:
                display.change({"threshold":data["value"]})
            else:raise ValueError("Ação inválida.")
    except (TypeError,ValueError) as exc:
        return jsonify(ok=False,message=str(exc)),400
    return jsonify(ok=True)
