"""Contrato dos presets de monitores recebidos do aplicativo Windows."""
import hashlib
import math
import re
import time

def _id(value,length):
    return isinstance(value,str) and re.fullmatch("[a-f0-9]{"+str(length)+"}",value) is not None

def _text(value,limit=160):
    return ''.join(c for c in str(value or '') if c.isprintable())[:limit]

def clean(value,now=None,from_client=False):
    now=time.time() if now is None else now
    empty={"supported":False,"at":0,"monitors":[],"presets":[],"change":{},"message":"Atualize o aplicativo Windows para controlar as telas."}
    if not isinstance(value,dict):return empty
    at=value.get("at")
    if type(at) not in (int,float) or not math.isfinite(at) or at<=0:return empty
    if not from_client and not -5<=now-at<=30:return empty
    monitors=[]
    items=value.get("monitors")
    for item in (items if isinstance(items,list) else [])[:8]:
        if not isinstance(item,dict) or not _id(item.get("id"),20):continue
        monitors.append({"id":item["id"],"name":_text(item.get("name"),64),"active":item.get("active") is True,
            "available":item.get("available") is True,"virtual":item.get("virtual") is True})
    allowed={m["id"] for m in monitors if not m["virtual"]}
    presets=[]
    options=value.get("presets")
    for item in (options if isinstance(options,list) else [])[:15]:
        if not isinstance(item,dict) or not _id(item.get("id"),16):continue
        ids=item.get("monitors")
        if not isinstance(ids,list) or not ids or any(not _id(i,20) or i not in allowed for i in ids) or len(set(ids))!=len(ids):continue
        expected=hashlib.sha256("|".join(sorted(ids)).encode()).hexdigest()[:16]
        if item["id"]!=expected:continue
        presets.append({"id":item["id"],"name":_text(item.get("name"),64),"monitors":ids})
    change={}
    raw=value.get("change") or {}
    if isinstance(raw,dict) and _id(raw.get("id"),32) and isinstance(raw.get("state"),str) and raw["state"] in {"starting","applying","preview","confirm","saving","revert","restoring","kept","reverted","failed"}:
        change={"id":raw["id"],"state":raw["state"],"message":_text(raw.get("message"))}
        expires=raw.get("expires_at")
        if type(expires) in (int,float) and math.isfinite(expires):
            # Converte o prazo do relógio do PC para o relógio do Pi uma única vez.
            deadline=now+(expires-at) if from_client else expires
            if 0<deadline<=now+60:change["expires_at"]=int(deadline)
    return {"supported":value.get("supported") is True,"at":int(now if from_client else at),"monitors":monitors,"presets":presets,
            "change":change,"message":_text(value.get("message"))}

def status(value,online,now=None):
    now=time.time() if now is None else now
    data=clean(value,now)
    ready=bool(online and data["supported"] and data["at"] and now-data["at"]<20)
    available={m["id"] for m in data["monitors"] if m["available"] and not m["virtual"]}
    active={m["id"] for m in data["monitors"] if m["active"] and not m["virtual"]}
    busy=data["change"].get("state") in {"starting","applying","preview","confirm","saving","revert","restoring"}
    for preset in data["presets"]:
        preset["can_apply"]=ready and not busy and set(preset["monitors"])<=available
        preset["active"]=set(preset["monitors"])==active
    data["ready"]=ready
    data["server_time"]=now
    data["remaining_seconds"]=max(0,data["change"].get("expires_at",0)-now)
    return data
