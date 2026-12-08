"""Converte mudanças nos caches locais em eventos; a primeira leitura é uma linha de base."""
import threading
import time
import logging
import consoles
import display_scenes
import lights
import shutdown_all
import pc
import tuya
import tv
from pixel_display import display, transport

log=logging.getLogger("gamehub")
STYLES={"jogar":"jogar","filme":"cinema","noite":"noite","acesas":"energia","apagar":"noite",
        "gaming":"jogar","cinema":"cinema","ambient":"noite","security":"alerta","energy":"energia"}


def scene(name):
    light=lights.SCENES[name]["ws"]
    rgb=lights.COLORS.get(light.get("color"),(125,155,180))
    display.context_event("scene",name.title(),{"color":"#%02x%02x%02x"%tuple(rgb),
                          "brightness":light.get("bri",1),"gif":STYLES.get(name,"casa")})


def display_mode(selection):
    display.context_event("mode",selection["name"],{"brightness":max(1,selection.get("brightness",32)),
                          "gif":STYLES.get(selection.get("layout"),"casa")})


class Observer:
    def __init__(self, output):
        self.output=output
        self.previous={}
        self.last_platform=None

    def update(self,key,value):
        prev=self.previous.get(key,value)
        self.previous[key]=value
        return prev

    def sample(self,state,cfg,doc):
        emit=self.output.event
        schedule=self.output.cfg["rules"]["scheduled"]
        now=time.localtime()
        if schedule["enabled"] and time.strftime("%H:%M",now)==schedule["start"]:
            emit("scheduled",time.strftime("%H:%M",now),time.strftime("%Y-%m-%d",now))
        for target,settings in doc["targets"].items():
            sid=display_scenes.resolve(doc,target) if settings["mode"]=="auto" else settings["current"]
            selection=next((s for s in settings["scenes"] if s["id"]==sid),None)
            if selection:
                signature=(settings["mode"],sid,selection["brightness"])
                if self.update(("view",target),signature)!=signature:
                    self.output.context_event("mode",selection["name"],{"brightness":max(1,selection["brightness"]),
                        "gif":STYLES.get(selection["layout"],"casa")})
        d=cfg.get("display",{})
        mode=(d.get("preset"),d.get("mode"),d.get("fixed"))
        if self.update("mode",mode)!=mode:
            self.output.context_event("mode",str(mode[0] or mode[2] or mode[1]),{})
        job=shutdown_all.pixel_scene()
        old_job=self.update("job",job)
        if job and old_job!=job:
            identity,name,intent,done,ok=job
            if done and not ok:
                emit("failure",name,identity)
            elif not old_job or old_job[0]!=identity:
                self.output.context_event("scene",name if intent=="on" else "Encerrar "+name,
                                          {"gif":"jogar" if intent=="on" else "noite"})
        for pf,p in state.get("profiles",{}).items():
            if not p.get("configured") or not p.get("ok"):continue
            now=p.get("now_playing") or ""
            prev=self.update(("game",pf),now)
            if now!=prev:
                if prev:emit("game_end",prev,(pf,prev))
                if now:
                    emit("game_start",now,(pf,now))
                    if self.last_platform!=pf:emit("platform",pf.upper(),pf)
            if now:self.last_platform=pf
        achs={(a.get("platform"),a.get("game_title"),a.get("title"),a.get("unlocked"))
              for a in state.get("achs",[]) if a.get("unlocked")}
        for ident in sorted(achs-self.update("achs",achs),key=lambda x:x[-1]):
            if ident[-1]>=time.time()-86400:emit("achievement",ident[2],ident)
        home={(e["t"],e["text"]) for e in tuya.state.get("events",[])}
        for ident in sorted(home-self.update("events",home)):
            if ident[0]>=time.time()-300:emit("home",ident[1],ident)
        for sensor in tuya.state.get("home",[]):
            if sensor.get("online") and isinstance(sensor.get("temp"),(float,int)):
                key=("temp",sensor["id"]); temp=sensor["temp"]; limit=self.output.cfg["threshold"]
                hot=temp>=limit or (self.previous.get(key,False) and temp>limit-1)
                if self.update(key,hot)!=hot and hot:emit("temperature",f"{sensor['name']} {temp:g} C",key)
        power={"PC":pc.online() if pc.state.get("seen") else None,
               "TCL":tv.state["on"] if tv.state["connected"] else None}
        for name,c in consoles.status().items():
            if c["power"]!="unknown":power[name.upper()]=c["power"]=="on"
        for name,on in power.items():
            if on is not None and self.update(("power",name),on)!=on:
                emit("device_on" if on else "device_off",name,name)
        sources={"TCL":tv.state["connected"] if tv.state.get("paired") else None,
                 "Tuya":tuya.state.get("ok") if cfg.get("tuya_id") else None}
        if lights.state["partylight"].get("configured"):sources["JBL"]=lights.state["partylight"].get("ok")
        for name,ok in sources.items():
            if ok is not None and self.update(("link",name),ok)!=ok:
                emit("recovery" if ok else "failure",name,name)


def start(snapshot):
    observer=Observer(display)
    def observe():
        while True:
            try:observer.sample(*snapshot())
            except Exception:log.exception("Pixel Display: leitura de eventos")
            time.sleep(3)
    def write():
        while True:
            try:
                if not lights.state["partylight"].get("busy") or not display.cfg["power"]:
                    display.tick(transport)
            except Exception:log.exception("Pixel Display: fila de saída")
            time.sleep(.5)
    for name,fn in (("pixel-events",observe),("pixel-ble",write)):
        threading.Thread(name=name,target=fn,daemon=True).start()
