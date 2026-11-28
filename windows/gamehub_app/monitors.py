"""Presets de monitores com confirmação e reversão em processo independente."""
import contextlib
import hashlib
import itertools
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time
import uuid
from .display_native import NativeDisplays

PREVIEW_SECONDS=30
ACTIVE={"starting","applying","preview","confirm","revert","saving","restoring"}

def data_folder():
    return Path(os.environ.get("LOCALAPPDATA",Path.home()))/"GameHub"/"monitors"

def read(path):
    try:return json.loads(path.read_text(encoding="utf-8"))
    except (OSError,ValueError):return {}

def write(path,value):
    path.parent.mkdir(parents=True,exist_ok=True)
    fd,name=tempfile.mkstemp(prefix=".display-",suffix=".tmp",dir=path.parent)
    try:
        with os.fdopen(fd,"w",encoding="utf-8") as output:
            json.dump(value,output,ensure_ascii=False)
        os.replace(name,path)
    finally:
        if os.path.exists(name):os.unlink(name)

@contextlib.contextmanager
def locked(folder):
    folder.mkdir(parents=True,exist_ok=True)
    with open(folder/"control.lock","a+b") as handle:
        handle.seek(0,2)
        if handle.tell()==0:handle.write(b"0");handle.flush()
        handle.seek(0)
        if os.name=="nt":
            import msvcrt
            msvcrt.locking(handle.fileno(),msvcrt.LK_LOCK,1)
        else:
            import fcntl
            fcntl.flock(handle,fcntl.LOCK_EX)
        try:yield
        finally:
            handle.seek(0)
            if os.name=="nt":msvcrt.locking(handle.fileno(),msvcrt.LK_UNLCK,1)
            else:fcntl.flock(handle,fcntl.LOCK_UN)

def label(item):
    name=item["name"].casefold()
    if "lg" in name:return "LG"
    if "aoc" in name or "q27g2" in name:return "AOC"
    if "tv" in name:return "TV"
    return item["name"][:24]

def presets(monitors):
    physical=[m for m in monitors if m.get("available") and not m.get("virtual")]
    physical.sort(key=lambda m:({"LG":0,"AOC":1,"TV":2}.get(label(m),3),m["id"]))
    physical=physical[:3]
    result=[]
    for n in range(1,len(physical)+1):
        for group in itertools.combinations(physical,n):
            ids=sorted(m["id"] for m in group)
            identity=hashlib.sha256("|".join(ids).encode()).hexdigest()[:16]
            name="Só "+label(group[0]) if n==1 else " + ".join(label(m) for m in group)
            if n==len(physical) and n>1:name="Todas as telas"
            result.append({"id":identity,"name":name,"monitors":ids})
    return result

class MonitorController:
    def __init__(self,folder=None,native=None,spawn=None):
        self.folder=Path(folder) if folder else data_folder()
        self.native=native or NativeDisplays()
        self.spawn=spawn or self._spawn
        self.seen=set()
        self.error=""

    def _spawn(self):
        if getattr(sys,"frozen",False):
            args=[sys.executable,"--display-guard"]
        else:
            args=[sys.executable,str(Path(__file__).resolve().parents[1]/"GameHub.py"),"--display-guard"]
        subprocess.Popen(args,creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0))

    def _layout(self,monitors,change):
        path=self.folder/"layout.json"
        saved=read(path)
        active=sum(m["active"] and not m.get("virtual") for m in monitors)
        if not saved or (change.get("state") not in ACTIVE and active>=saved.get("count",0)):
            value={"count":active,"snapshot":self.native.capture()}
            if value!=saved:write(path,value)
            saved=value
        return saved["snapshot"]

    def status(self):
        try:
            monitors=self.native.inventory()
            change=read(self.folder/"pending.json")
            self._layout(monitors,change)
            public=[{k:m[k] for k in ("id","name","active","available","virtual","width","height") if k in m} for m in monitors]
            return {"supported":True,"at":time.time(),"monitors":public,"presets":presets(monitors),
                    "change":{k:change[k] for k in ("id","state","message","expires_at") if k in change},"message":self.error}
        except Exception as e:
            return {"supported":False,"at":int(time.time()),"monitors":[],"presets":[],"change":{},
                    "message":"Não foi possível consultar as telas: "+str(e)}

    def command(self,request):
        if not isinstance(request,dict) or not isinstance(request.get("action"),str) or request["action"] not in {"apply","confirm","revert"}:
            raise ValueError("Comando de telas inválido.")
        if type(request.get("expires")) not in (int,float) or not time.time()<request["expires"]<=time.time()+40:
            raise ValueError("O comando de telas expirou.")
        rid=request.get("request_id","")
        if not isinstance(rid,str) or not re.fullmatch("[a-f0-9]{32}",rid):
            raise ValueError("Identificação do comando inválida.")
        if rid in self.seen:return
        self.error=""
        action=request["action"]
        with locked(self.folder):
            path=self.folder/"pending.json"
            change=read(path)
            if action=="apply":
                if change.get("state") in ACTIVE:raise ValueError("Confirme ou reverta a troca anterior.")
                monitors=self.native.inventory()
                chosen=next((p for p in presets(monitors) if p["id"]==request.get("preset_id")),None)
                if not chosen:raise ValueError("Preset indisponível. Confira as telas conectadas.")
                layout=self._layout(monitors,change)
                self.native.validate(chosen["monitors"],layout)
                write(path,{"id":rid,"state":"starting","message":"Aplicando "+chosen["name"]+"...",
                            "created_at":time.time(),"selected":chosen["monitors"],"layout":layout,
                            "backup":self.native.capture()})
                try:self.spawn()
                except Exception:
                    write(path,{"id":rid,"state":"failed","message":"Não foi possível iniciar a troca; nenhuma tela foi alterada."})
                    raise
            else:
                if request.get("change_id")==change.get("id") and action=="confirm" and change.get("state") in {"confirm","saving","kept"}:
                    self.seen.add(rid)
                    return
                if request.get("change_id")!=change.get("id") or change.get("state")!="preview":
                    raise ValueError("Esta troca já terminou ou foi revertida.")
                if action=="confirm" and time.time()>=change.get("expires_at",0):
                    raise ValueError("O prazo de confirmação terminou.")
                change["state"]=action
                write(path,change)
            self.seen.add(rid)
            if len(self.seen)>128:self.seen={rid}

    def fast_poll(self):
        return read(self.folder/"pending.json").get("state") in ACTIVE

def guard(folder=None,native=None,sleep=time.sleep):
    folder=Path(folder) if folder else data_folder()
    native=native or NativeDisplays()
    path=folder/"pending.json"
    with locked(folder):
        change=read(path)
        if change.get("state")!="starting":return
        change["state"]="applying";write(path,change)
    applied=False
    try:
        if time.time()-change["created_at"]>30:raise ValueError("Pedido de troca expirado.")
        if set(native.capture()["ids"])!=set(change["backup"]["ids"]):
            raise ValueError("As telas foram alteradas antes da aplicação.")
        applied=True
        native.apply(change["selected"],change["layout"])
        sleep(.5)
        active={m["id"] for m in native.inventory() if m["active"] and not m.get("virtual")}
        if active!=set(change["selected"]):raise ValueError("O Windows não confirmou as telas selecionadas.")
        with locked(folder):
            change.update(state="preview",expires_at=time.time()+PREVIEW_SECONDS,
                          message="A imagem ficou boa? Confirme para manter.")
            write(path,change)
        while True:
            with locked(folder):
                change=read(path)
                if change.get("state")=="confirm":
                    change["state"]="saving";write(path,change);operation="confirm"
                elif change.get("state")=="revert" or time.time()>=change.get("expires_at",0):
                    change["state"]="restoring";write(path,change);operation="revert"
                else:operation=""
            if operation=="confirm":
                active={m["id"] for m in native.inventory() if m["active"] and not m.get("virtual")}
                if active!=set(change["selected"]):raise ValueError("As telas mudaram durante a confirmação.")
                native.save()
                change.update(state="kept",message="Combinação de telas mantida.")
                break
            if operation=="revert":
                native.restore(change["backup"])
                change.update(state="reverted",message="Configuração anterior restaurada.")
                break
            sleep(.2)
    except Exception as e:
        try:
            if applied:native.restore(change["backup"])
            change.update(state="failed",message=str(e)+(" A configuração anterior foi restaurada." if applied else " Nenhuma tela foi alterada."))
        except Exception as restore:
            change.update(state="failed",message="Falha na troca e na restauração: "+str(restore))
    with locked(folder):write(path,change)
