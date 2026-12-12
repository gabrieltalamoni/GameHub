"""Coordenação BLE entre threads e loops. Os clientes permanecem nos drivers."""
import asyncio
from collections import deque
from contextlib import asynccontextmanager, contextmanager
from contextvars import ContextVar
from dataclasses import dataclass, field
import itertools
import threading
import time

from ble_inventory import inventory

POWER, MANUAL, NORMAL, BACKGROUND = range(4)
MAX_WAITERS = 32
AGING_SECONDS = 4
_guard = threading.RLock()
_lanes = {}
_history = deque(maxlen=80)
_ids = itertools.count()
_bindings = {}
_policy = None
_fallback = False
_metrics = {}
_last_power = None
_started = time.monotonic()
_priority = ContextVar("ble_priority",default=NORMAL)
_session = ContextVar("ble_session",default=None)
_retained = {}


@contextmanager
def priority(level):
    token=_priority.set(level)
    try:
        yield
    finally:
        _priority.reset(token)


def requested_priority():
    return _priority.get()


def hold_session(close):
    """Registra apenas uma função de encerramento no loop que criou a conexão."""
    current = _session.get()
    if current and persistent():
        key,device = current
        with _guard:
            if any(k==key and d!=device for k,d in _retained):
                return False
            _retained[key,device]=(asyncio.get_running_loop(),close)
            return True
    return _policy is None


def forget_session(device):
    with _guard:
        for pair in list(_retained):
            if pair[1]==device:
                del _retained[pair]


def performance_allowed(adapter):
    return persistent() and (_policy is not None or len(inventory())!=1 or adapter not in inventory())



async def _drain(key):
    with _guard:
        entries=[(k,v) for k,v in _retained.items() if k[0]==key]
    for k,(loop,close) in entries:
        if loop is asyncio.get_running_loop():
            await asyncio.wait_for(close(),5)
        else:
            await asyncio.wait_for(asyncio.wrap_future(asyncio.run_coroutine_threadsafe(close(),loop)),5)
        with _guard:
            _retained.pop(k,None)



class Superseded(Exception):
    """Substituído antes de começar a usar o adaptador."""


def configure(settings):
    global _policy, _fallback
    if not isinstance(settings,dict):
        raise ValueError("Configuração Bluetooth inválida")
    mode = settings.get("mode","compatibility")
    if mode not in ("compatibility","performance","multiple"):
        raise ValueError("Modo Bluetooth desconhecido")
    routes = settings.get("routes",{})
    if not isinstance(routes,dict) or not all(isinstance(v,str) for v in routes.values()):
        raise ValueError("Distribuição Bluetooth inválida")
    with _guard:
        _policy = dict(mode=mode, routes=dict(routes), adapter=settings.get("adapter",""),
                       validated=settings.get("validated",False) is True)
        _fallback = mode=="performance" and not _policy["validated"]
        _bindings.clear()


def configured():
    return _policy is not None


def persistent():
    with _guard:
        return _policy is None or (_policy["mode"]=="performance" and not _fallback)


def resolve(device, hint, radios):
    """Resolve antes da fila e novamente antes do protocolo. Nunca troca um vínculo perdido."""
    if _policy is None:
        return hint,hint
    group = device.split(":")[0]
    with _guard:
        multiple = _policy["mode"]=="multiple"
        slot = device if multiple else "shared"
        wanted = (_policy["routes"].get(device) or _policy["routes"].get(group)) if multiple else _policy["adapter"]
        # Endereço/porta são seletores de configuração; a fila sempre usa a identidade canônica.
        bound = _bindings.get(slot)
        candidates = [r for r in radios.values() if
                      (r["identity"]==bound if bound else
                       (wanted in (r["identity"],r["address"],r["port"]) if wanted else
                        r["hci"]==hint if multiple else r["vendor"]=="0a12"))]
        if len(candidates)!=1:
            raise ConnectionError("Adaptador ausente ou ambíguo: "+slot)
        radio = candidates[0]
        if not wanted and not bound and group in ("sp110e","ipixel"):
            allowed={"0a12","0bda"} if group=="sp110e" else {"0a12"}
            if radio["vendor"] not in allowed:
                raise ConnectionError("Distribuição explícita necessária para "+group)
        if group=="jbl" and radio["vendor"] in ("","0bda","33fa"):
            raise ConnectionError("Adaptador incompatível com JBL")
        _bindings[slot]=radio["identity"]
        return radio["identity"],radio["hci"]


@dataclass(eq=False)
class Ticket:
    device: str
    operation: str
    priority: int
    replace: str
    loop: object
    future: object
    seq: int = field(default_factory=lambda:next(_ids))
    queued: float = field(default_factory=time.monotonic)
    start: float = 0
    partial: bool = False


@dataclass
class Lane:
    active: object = None
    waiting: list = field(default_factory=list)
    ok: int = 0
    failed: int = 0
    partial: int = 0
    busy: float = 0
    wait: float = 0
    failures: dict = field(default_factory=dict)
    last_error: str = ""
    recent_errors: deque = field(default_factory=lambda:deque(maxlen=6))
    retry_after: float = 0


def _wake(ticket, error=None):
    def notify():
        if not ticket.future.done():
            if error is None:
                ticket.future.set_result(None)
            else:
                ticket.future.set_exception(error)
    ticket.loop.call_soon_threadsafe(notify)


def _rank(ticket,now):
    return max(0,ticket.priority-int((now-ticket.queued)/AGING_SECONDS)),ticket.seq


def _grant(lane):
    if lane.active is None and lane.waiting:
        now=time.monotonic()
        ticket=min(lane.waiting,key=lambda t:_rank(t,now))
        lane.waiting.remove(ticket)
        lane.active=ticket
        ticket.start=now
        _wake(ticket)


def record(device,event,**values):
    with _guard:
        summary=_metrics.setdefault(device,{"connections":0,"connect_seconds":0,"retries":0,
                                           "disconnects":0,"transfers":0,"bytes":0,"transfer_seconds":0})
        if event=="conexão":
            summary["connections"]+=1
            summary["connect_seconds"]+=values["seconds"]
        elif event=="retentativa":
            summary["retries"]+=1
        elif event=="queda":
            summary["disconnects"]+=1
        elif event=="GIF confirmado":
            summary["transfers"]+=1
            summary["bytes"]+=values["bytes"]
            summary["transfer_seconds"]+=values["seconds"]
        _history.append(dict(at=time.time(),device=device,event=event,**values))


@asynccontextmanager
async def turn(adapter, *, device="ble", operation="operação", priority=NORMAL,
               replace="", barrier=False, timeout=60):
    try:
        key,hci=resolve(device,adapter,inventory() if _policy is not None else {})
    except ConnectionError:
        record(device,operation,result="Adaptador indisponível")
        raise
    loop=asyncio.get_running_loop()
    ticket=Ticket(device,operation,priority,replace,loop,loop.create_future())
    with _guard:
        lane=_lanes.setdefault(key,Lane())
        count,until=lane.failures.get(device,(0,0))
        if lane.retry_after>ticket.queued:
            raise ConnectionError("Adaptador em recuperação")
        if until>ticket.queued:
            raise ConnectionError("Recuperação em espera: "+device)
        for old in list(lane.waiting):
            if old.device==device and old.replace and (barrier or old.replace==replace):
                lane.waiting.remove(old)
                _wake(old,Superseded())
        limit=MAX_WAITERS if priority==POWER else max(0,MAX_WAITERS-1)
        if len(lane.waiting)>=limit:
            raise BufferError("Fila Bluetooth cheia")
        lane.waiting.append(ticket)
        _grant(lane)
    entered=False
    try:
        await asyncio.wait_for(ticket.future,timeout)
        if _policy is not None:
            _,hci=resolve(device,adapter,inventory())
        if not persistent():
            await _drain(key)
        entered=True
        token=_session.set((key,device))
        try:
            yield hci
        finally:
            _session.reset(token)
    except (Exception,asyncio.CancelledError) as exc:
        with _guard:
            if lane.active is ticket:
                lane.failed+=1
                lane.last_error=type(exc).__name__
                if entered and not isinstance(exc,asyncio.CancelledError):
                    now=time.monotonic()
                    lane.recent_errors.append((now,device))
                    if (len(lane.recent_errors)==6 and now-lane.recent_errors[0][0]<60
                            and len({d for _,d in lane.recent_errors})>1):
                        lane.retry_after=now+10
                    count+=1
                    lane.failures[device]=(count,time.monotonic()+min(60,2**min(count,6)) if count>=3 else 0)
                    global _fallback
                    if count>=3 and _policy and _policy["mode"]=="performance":
                        _fallback=True
                record(device,operation,result=lane.last_error)
            elif isinstance(exc,TimeoutError):
                record(device,operation,result="Prazo de fila excedido")
        raise
    else:
        with _guard:
            lane.recent_errors.clear()
            if ticket.partial:
                lane.partial+=1
            else:
                lane.ok+=1
            lane.failures.pop(device,None)
            record(device,operation,result="Resultado parcial" if ticket.partial else "Concluída",seconds=round(time.monotonic()-ticket.start,3))
    finally:
        with _guard:
            if lane.active is ticket:
                lane.busy+=time.monotonic()-ticket.start
                lane.wait+=ticket.start-ticket.queued
                lane.active=None
            if ticket in lane.waiting:
                lane.waiting.remove(ticket)
            _grant(lane)


def mark_partial():
    current=_session.get()
    if current:
        with _guard:
            active=_lanes[current[0]].active
            if active:
                active.partial=True


def observe_power(flags):
    global _last_power
    if flags is None:
        return
    with _guard:
        if _last_power!=flags:
            _last_power=flags
            record("Pi","alimentação",result=f"0x{flags:x}",current_low=bool(flags&1),
                   historical_low=bool(flags&65536))


def diagnostics():
    now=time.monotonic()
    def describe(t):
        return dict(device=t.device,operation=t.operation,priority=t.priority,
                    seconds=round(now-(t.start or t.queued),2))
    with _guard:
        lanes={}
        for key,lane in _lanes.items():
            n=lane.ok+lane.failed+lane.partial
            occupied=lane.busy+(now-lane.active.start if lane.active else 0)
            lanes[key]=dict(active=describe(lane.active) if lane.active else None,
                            waiting=[describe(t) for t in sorted(lane.waiting,key=lambda t:_rank(t,now))],
                            adapter_retry_in=round(max(0,lane.retry_after-now),1),completed=lane.ok,partial=lane.partial,failed=lane.failed,success=round(100*lane.ok/n,1) if n else None,
                            occupancy=round(100*occupied/max(.001,now-_started),1),
                            mean_wait=round(lane.wait/n,3) if n else None,last_error=lane.last_error,
                            recovery={d:round(max(0,until-now),1) for d,(_,until) in lane.failures.items()})
        metrics={device:{**m,"avg_connect":round(m["connect_seconds"]/m["connections"],3) if m["connections"] else None}
                 for device,m in _metrics.items()}
        return dict(metrics=metrics,mode="compatibility" if _fallback else (_policy or {}).get("mode","compatibility"),
                    fallback=_fallback,adapters=inventory(),bindings=dict(_bindings),lanes=lanes,events=list(_history))
