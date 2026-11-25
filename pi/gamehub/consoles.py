"""Controle de energia dos consoles; o Pi mantém as credenciais e executa as ações."""
import asyncio
import base64
import copy
import hashlib
import hmac
import secrets
import threading
import time
import uuid
from urllib.parse import urlencode

import store

CLIENT_ID = "388ea51c-0b25-4029-aae2-17df49d23905"  # aplicativo público OpenXbox
REDIRECT = "http://localhost:8080/auth/callback"
class ConsoleError(ValueError):
    pass


state = {
    "ps5": {"name": "PlayStation 5", "configured": False, "paired": False, "power": "unknown", "available": False,
            "can_wake": False, "can_sleep": False, "host": "", "err": "", "at": 0},
    "xbox": {"name": "Xbox Series X", "authenticated": False, "power": "unknown", "available": False,
             "can_wake": False, "can_sleep": False, "devices": [], "err": "", "at": 0},
}
_cfg = None
_loop = None
_lock = threading.RLock()
_auth_pending = None
_xauth = None
_session = None
_locks = {}
_jobs = {}
JOB_TTL = 300
JOB_LIMIT = 20
OPERATION_TIMEOUT = 80
PS5_REST_SETTLE = 30
_ps5_wake_after = 0.0


def _set(console, **values):
    with _lock:
        state[console].update(values)


def status():
    with _lock:
        result = copy.deepcopy(state)
    for item in result.values():
        if time.time() - item["at"] > 120:
            item.update(available=False, power="unknown", can_sleep=False)
    return result


def _settings():
    return _cfg.setdefault("consoles", {})


def _save_settings(**values):
    with store.lock:
        _settings().update(values)
        store.save_config(_cfg)


def _friendly(exc):
    # Não devolver URLs de autenticação, corpos de respostas ou tokens em erros.
    name = type(exc).__name__
    messages = {
        "DeviceNotFound": "O PS5 não respondeu. Confira a rede e as opções do modo de repouso.",
        "PasscodeRequired": "Este usuário do PS5 exige um código de acesso. Informe-o no campo local para esta ação.",
        "PasscodeMismatch": "O código de acesso do usuário está incorreto.",
        "LoginFailed": "O PS5 recusou a sessão. Confira a conta pareada e tente novamente mais tarde.",
        "RemotePlayHttpError": "O PS5 recusou a operação. Confira o Uso remoto e se há outra sessão ativa.",
        "HTTPStatusError": "A Microsoft recusou a solicitação. A conta pode precisar ser conectada novamente.",
        "TimeoutError": "O console demorou a responder. O resultado ainda não foi confirmado.",
        "ConnectError": "Não foi possível alcançar o serviço do Xbox.",
    }
    if isinstance(exc, ConsoleError):
        return str(exc)
    return messages.get(name, "Não foi possível concluir a operação. Confira a configuração do console.")


async def _refresh_ps5():
    global _ps5_wake_after
    from ps5_remoteplay import get_device, discover
    from ps5_remoteplay.errors import DeviceNotFound
    saved = _settings()
    host = saved.get("ps5_host")
    if not host:
        return
    credentials = store.load_json("ps5_credentials.json", {})
    paired = bool(credentials.get("credentials")) and credentials.get("host_id") == saved.get("ps5_id")
    try:
        try:
            device = await get_device(host, timeout=3)
        except (DeviceNotFound, TimeoutError):
            # Alguns roteadores perdem a resposta direta na transição de energia.
            # A descoberta só recupera o aparelho já pareado, nunca outro PS5.
            matches = [item for item in await discover(timeout=3)
                       if item.type == "PS5" and item.id == saved.get("ps5_id")]
            if len(matches) != 1:
                raise
            device = matches[0]
            if device.host != host:
                host = device.host
                _save_settings(ps5_host=host)
        if device.type != "PS5" or device.id != saved.get("ps5_id"):
            raise ConsoleError("O endereço pertence a outro aparelho. Faça uma nova descoberta.")
        power = "on" if device.status == "AWAKE" else "standby"
        if power == "standby" and state["ps5"]["power"] == "on":
            # A descoberta anuncia repouso antes de o PS5 aceitar novo despertar.
            _ps5_wake_after = time.monotonic() + PS5_REST_SETTLE
        _set("ps5", configured=True, paired=paired, host=host, name=device.name, power=power,
             available=True, can_wake=paired, can_sleep=paired and power == "on", err="", at=time.time())
    except Exception as exc:
        _set("ps5", configured=True, paired=paired, host=host, available=False, power="unknown",
             can_wake=paired, can_sleep=False, err=_friendly(exc), at=time.time())


async def _discover_ps5():
    from ps5_remoteplay import discover
    devices = [d for d in await discover(timeout=4) if d.type == "PS5"]
    if not devices:
        raise ConsoleError("Nenhum PS5 encontrado. Ligue o console e confira a rede.")
    if len(devices) > 1:
        raise ConsoleError("Há mais de um PS5 na rede. Deixe somente o desejado ligado para cadastrá-lo.")
    device = devices[0]
    old_id = _settings().get("ps5_id")
    if old_id and old_id != device.id:
        raise ConsoleError("Foi encontrado outro PS5. A troca de console exige remover o pareamento anterior.")
    _save_settings(ps5_host=device.host, ps5_id=device.id)
    await _refresh_ps5()
    return "PS5 encontrado. Já é possível fazer o pareamento."


async def _pair_ps5(pin):
    from ps5_remoteplay.registration import register
    if len(pin) != 8 or not pin.isascii() or not pin.isdigit():
        raise ConsoleError("Digite os oito números mostrados pelo PS5.")
    await _refresh_ps5()
    if not state["ps5"]["available"]:
        raise ConsoleError("Ligue o PS5 para parear.")
    import fetchers
    def account():
        fetchers._psn_login(_cfg.get("psn_npsso", ""))
        return fetchers._psn_get("/trophy/v1/users/me/trophySummary")["accountId"]
    account_id = await asyncio.to_thread(account)
    encoded = base64.b64encode(int(account_id).to_bytes(8, "little")).decode()
    credentials = await register(_settings()["ps5_host"], encoded, pin)
    store.save_json("ps5_credentials.json", {"host_id": _settings()["ps5_id"],
                    "credentials": credentials.to_dict()}, private=True)
    await _refresh_ps5()
    return "PS5 pareado. O PIN não foi guardado."


async def _ps5_power(action, passcode):
    from ps5_remoteplay import Credentials, wake, standby, wait_for_status, DeviceStatus
    saved = store.load_json("ps5_credentials.json", {})
    if not saved or saved.get("host_id") != _settings().get("ps5_id"):
        raise ConsoleError("Faça o pareamento primeiro.")
    credentials = Credentials.from_dict(saved["credentials"])
    await _refresh_ps5()
    host = _settings()["ps5_host"]
    if action == "wake":
        remaining = _ps5_wake_after - time.monotonic()
        if remaining > 0:
            await asyncio.sleep(remaining)
            await _refresh_ps5()
        if state["ps5"]["power"] == "on":
            return "O PS5 já está ligado."
        await wake(host, credentials)
        expected = DeviceStatus.AWAKE
    else:
        if not state["ps5"]["available"]:
            raise ConsoleError("O console está indisponível; não há estado suficiente para enviar repouso.")
        if state["ps5"]["power"] == "standby":
            return "O PS5 já está em repouso."
        await standby(host, credentials, passcode=passcode or None)
        expected = DeviceStatus.STANDBY
    try:
        await wait_for_status(host, expected, timeout=25)
    except TimeoutError:
        await _refresh_ps5()
        target = "on" if action == "wake" else "standby"
        if state["ps5"]["power"] != target:
            raise ConsoleError("O PS5 não confirmou a mudança. Aguarde antes de tentar novamente.")
    await _refresh_ps5()
    return "PS5 ligado." if action == "wake" else "PS5 em repouso."


async def _xbox_client():
    global _session, _xauth
    from xbox.webapi.authentication.manager import AuthenticationManager
    from xbox.webapi.authentication.models import OAuth2TokenResponse
    from xbox.webapi.common.signed_session import SignedSession
    from xbox.webapi.api.client import XboxLiveClient
    if _session is None:
        _session = SignedSession()
        _xauth = AuthenticationManager(_session, CLIENT_ID, "", REDIRECT)
        saved = store.load_json("xbox_oauth.json", {})
        if saved:
            _xauth.oauth = OAuth2TokenResponse.model_validate(saved)
    if _xauth.oauth is None:
        raise ConsoleError("Conecte a conta Microsoft no computador.")
    try:
        await _xauth.refresh_tokens()
    finally:
        # Preservar um refresh token rotacionado mesmo se a etapa Xbox Live falhar.
        if _xauth.oauth:
            store.save_json("xbox_oauth.json", _xauth.oauth.model_dump(mode="json"), private=True)
    return XboxLiveClient(_xauth)


async def _refresh_xbox():
    if not store.load_json("xbox_oauth.json", {}):
        return
    try:
        client = await _xbox_client()
        response = await client.smartglass.get_console_list()
        if response.status.error_code != "OK":
            raise ConsoleError("A Microsoft não disponibilizou os consoles. Ative os recursos remotos.")
        devices = [{"id": d.id, "name": d.name, "type": d.console_type.value,
                    "power": d.power_state.value, "remote_enabled": d.remote_management_enabled} for d in response.result]
        selected = _settings().get("xbox_id")
        if not selected and len(devices) == 1:
            selected = devices[0]["id"]
            _save_settings(xbox_id=selected)
        device = next((d for d in devices if d["id"] == selected), None)
        power = {"On": "on", "Off": "off", "ConnectedStandby": "standby"}.get(device["power"], "unknown") if device else "unknown"
        _set("xbox", authenticated=True, devices=devices, name=device["name"] if device else "Xbox Series X",
             power=power, available=bool(device), can_wake=bool(device and device["remote_enabled"]),
             can_sleep=bool(device and device["remote_enabled"] and power == "on"), at=time.time(),
             err="" if device else "Selecione um console." if devices else "Nenhum console vinculado à conta.")
    except Exception as exc:
        _set("xbox", available=False, can_wake=False, can_sleep=False, power="unknown", err=_friendly(exc), at=time.time())


def begin_auth():
    global _auth_pending
    verifier = secrets.token_urlsafe(48)
    session = {"state": secrets.token_urlsafe(32), "verifier": verifier, "expires": time.time() + 600}
    with _lock:
        _auth_pending = session
    challenge = base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).decode().rstrip("=")
    query = {"client_id": CLIENT_ID, "response_type": "code", "redirect_uri": REDIRECT,
             "scope": "Xboxlive.signin Xboxlive.offline_access", "state": session["state"],
             "code_challenge": challenge, "code_challenge_method": "S256"}
    return {"url": "https://login.live.com/oauth20_authorize.srf?" + urlencode(query), "state": session["state"]}


async def _finish_auth(data):
    global _auth_pending, _xauth, _session
    with _lock:
        pending = _auth_pending
        if not pending or pending["expires"] < time.time() or not hmac.compare_digest(str(data.get("state", "")), pending["state"]):
            raise ConsoleError("A autorização expirou ou não corresponde à solicitação. Reinicie no PC.")
        _auth_pending = None
    from xbox.webapi.authentication.manager import AuthenticationManager
    from xbox.webapi.authentication.models import OAuth2TokenResponse
    from xbox.webapi.common.signed_session import SignedSession
    if not data.get("code") or len(data["code"]) > 4096:
        raise ConsoleError("Resposta de autorização inválida.")
    new_session = SignedSession()
    try:
        response = await new_session.post("https://login.live.com/oauth20_token.srf", data={
        "client_id": CLIENT_ID, "grant_type": "authorization_code", "code": data["code"],
        "redirect_uri": REDIRECT, "code_verifier": pending["verifier"],
            "scope": "Xboxlive.signin Xboxlive.offline_access"})
        response.raise_for_status()
        oauth = OAuth2TokenResponse.model_validate(response.json())
    except Exception:
        await new_session.aclose()
        raise
    if _session:
        await _session.aclose()
    _session = new_session
    _xauth = AuthenticationManager(_session, CLIENT_ID, "", REDIRECT)
    _xauth.oauth = oauth
    store.save_json("xbox_oauth.json", oauth.model_dump(mode="json"), private=True)
    _set("xbox", authenticated=True)
    await _refresh_xbox()
    return "Conta conectada." if state["xbox"]["available"] else "Conta conectada, mas o console ainda não ficou disponível."


async def _xbox_power(action):
    await _refresh_xbox()
    if not state["xbox"]["available"] or not state["xbox"]["can_wake"]:
        raise ConsoleError("Ative os recursos remotos do console e confira a conta.")
    client = await _xbox_client()
    selected = _settings().get("xbox_id")
    # A resposta atual omite campos que a biblioteca exige. Ler apenas o contrato
    # necessário evita um falso erro depois que o comando já foi transmitido.
    response = await client.session.post("https://xccs.xboxlive.com/commands", headers={
        "x-xbl-contract-version": "4", "skillplatform": "RemoteManagement"}, json={
        "destination": "Xbox", "type": "Power", "command": "WakeUp" if action == "wake" else "TurnOff",
        "sessionId": str(uuid.uuid4()), "sourceId": "com.microsoft.smartglass", "parameters": [{}],
        "linkedXboxId": selected})
    response.raise_for_status()
    result = response.json()
    if result.get("status", {}).get("errorCode") != "OK":
        raise ConsoleError("O Xbox recusou o comando. Confira as permissões de controle remoto.")
    op_id = result.get("opId")
    if not op_id:
        raise ConsoleError("O serviço recebeu o comando, mas não forneceu confirmação. Não repita imediatamente.")
    confirmed = False
    for _ in range(10):
        await asyncio.sleep(2)
        response = await client.session.get("https://xccs.xboxlive.com/opStatus", headers={
            "x-xbl-contract-version": "3", "x-xbl-opId": op_id, "x-xbl-deviceId": selected})
        response.raise_for_status()
        entries = [item for item in response.json().get("opStatusList", []) if item.get("opId") == op_id]
        if any(item.get("operationStatus") == "Succeeded" and item.get("succeeded") is True for item in entries):
            confirmed = True
            break
        if any(item.get("operationStatus") in ("Error", "TimedOut", "OffConsoleError") for item in entries):
            raise ConsoleError("O Xbox informou falha na operação. Confira as opções de energia e acesso remoto.")
    await _refresh_xbox()
    return "Operação concluída pelo Xbox." if confirmed else "Comando recebido, aguardando confirmação do console."


async def _execute(console, action, data):
    async with _locks[console]:
        if action == "refresh":
            await (_refresh_ps5() if console == "ps5" else _refresh_xbox())
            if state[console]["err"]:
                raise ConsoleError(state[console]["err"])
            return "Estado atualizado."
        if console == "ps5":
            if action == "discover": return await _discover_ps5()
            if action == "pair": return await _pair_ps5(str(data.get("pin", "")))
            if action in ("wake", "sleep"): return await _ps5_power(action, data.get("passcode"))
        else:
            if action == "auth_complete": return await _finish_auth(data)
            if action == "select":
                selected = data.get("id")
                if selected not in {d["id"] for d in state["xbox"]["devices"]}:
                    raise ConsoleError("Console não encontrado na conta.")
                _save_settings(xbox_id=selected)
                await _refresh_xbox()
                return "Console selecionado."
            if action in ("wake", "sleep"): return await _xbox_power(action)
        raise ConsoleError("Ação desconhecida.")


async def _operation(console, action, data, deadline):
    """Prazo vale também para a espera pelo console; não executa ações atrasadas."""
    try:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError()
        message = await asyncio.wait_for(_execute(console, action, data), timeout=remaining)
        return {"ok": True, "message": message}
    except asyncio.CancelledError:
        return {"ok": False, "message": "A operação foi interrompida; o resultado não foi confirmado."}
    except Exception as exc:
        return {"ok": False, "message": _friendly(exc)}
    finally:
        _set(console, busy=False)


def _submit(console, action, data):
    """A reserva comum impede sobreposição entre todos os clientes e protocolos."""
    if _loop is None or not _loop.is_running():
        return None, {"ok": False, "message": "O controle de consoles ainda está iniciando."}
    with _lock:
        if state[console].get("busy"):
            return None, {"ok": False, "message": "Já existe uma operação em andamento."}
        state[console]["busy"] = True
    coroutine = _operation(console, action, data, time.monotonic() + OPERATION_TIMEOUT)
    try:
        future = asyncio.run_coroutine_threadsafe(coroutine, _loop)
    except RuntimeError:
        coroutine.close()
        _set(console, busy=False)
        return None, {"ok": False, "message": "O serviço está reiniciando. Tente mais tarde."}
    return future, None


def command(console, action, data):
    if not isinstance(console, str) or not isinstance(action, str) or console not in state or action not in {"refresh", "discover", "pair", "wake", "sleep", "auth_complete", "select"}:
        return {"ok": False, "message": "Ação desconhecida."}
    future, error = _submit(console, action, data)
    if error:
        return error
    try:
        return future.result(timeout=OPERATION_TIMEOUT + 5)
    except Exception:
        # O prazo interno continua valendo. Não liberar a reserva enquanto ainda
        # houver trabalho em andamento, nem reenviar após perder a resposta.
        return {"ok": False, "message": "O resultado não foi confirmado. Não repita enquanto a operação estiver em andamento."}


def _prune_jobs():
    now = time.monotonic()
    for job_id in list(_jobs):
        if _jobs[job_id]["expires"] <= now:
            del _jobs[job_id]


def start_job(console, action):
    """Recebe só energia, nunca PIN, senha ou material de autenticação."""
    if not isinstance(console, str) or console not in state or action not in ("wake", "sleep"):
        return {"ok": False, "message": "Ação não permitida neste recurso."}
    with _lock:
        _prune_jobs()
        if len(_jobs) >= JOB_LIMIT:
            return {"ok": False, "message": "O limite de operações recentes foi atingido. Aguarde alguns minutos."}
        future, error = _submit(console, action, {})
        if error:
            return error
        job_id = secrets.token_urlsafe(24)
        _jobs[job_id] = {"expires": time.monotonic() + JOB_TTL, "result": None}

    def finished(done):
        try:
            result = done.result()
        except Exception:
            result = {"ok": False, "message": "O resultado da operação é desconhecido."}
        with _lock:
            if job_id in _jobs:
                _jobs[job_id]["result"] = result
    future.add_done_callback(finished)
    return {"ok": True, "job_id": job_id}


def job_status(job_id):
    with _lock:
        _prune_jobs()
        job = _jobs.get(job_id) if isinstance(job_id, str) else None
        if job is None:
            return {"done": True, "ok": False, "message": "Operação não encontrada ou expirada."}
        if job["result"] is None:
            return {"done": False}
        return {"done": True, **job["result"]}


async def _poll():
    last_xbox = 0
    while True:
        try:
            async with _locks["ps5"]:
                await _refresh_ps5()
        except Exception as exc:
            _set("ps5", available=False, err=_friendly(exc))
        if time.time() - last_xbox >= 60:
            async with _locks["xbox"]:
                await _refresh_xbox()
            last_xbox = time.time()
        await asyncio.sleep(15)


def start(cfg):
    global _cfg, _loop
    _cfg = cfg
    _loop = asyncio.new_event_loop()
    def run():
        asyncio.set_event_loop(_loop)
        _locks.update(ps5=asyncio.Lock(), xbox=asyncio.Lock())
        _loop.create_task(_poll())
        _loop.run_forever()
    threading.Thread(target=run, name="consoles", daemon=True).start()
