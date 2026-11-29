"""Snapshots locais do DVR Intelbras; credenciais e JPEG ficam no Pi."""
import copy
import io
import ipaddress
import threading
import time

from PIL import Image
import requests
from requests.auth import HTTPDigestAuth
import store

TTL = 5
MAX_BYTES = 2*1024*1024
_lock = threading.RLock()
_fetch_lock = threading.Lock()
_cache = {}
_errors = {}
_generation = 0


class CameraError(Exception):
    pass


def settings(cfg):
    return {"host": cfg.get('camera_host', '192.168.3.25'), "port": cfg.get('camera_port', 80),
            "username": cfg.get('camera_username', 'admin'), "channels": cfg.get('camera_channels', [1]),
            "configured": bool(cfg.get('camera_password')), "paused": cfg.get('camera_paused') is True}


def status(cfg):
    result = settings(cfg)
    with _lock:
        result['images'] = {str(channel): {"at": frame[0], "error": _errors.get(channel, '')}
                            for channel, frame in _cache.items()}
        result['errors'] = dict(_errors)
    return result


def configure(cfg, data):
    global _generation
    if not isinstance(data, dict):
        raise ValueError('Configuração de câmera inválida.')
    current = settings(cfg)
    try:
        address = ipaddress.IPv4Address(str(data.get('host', current['host'])).strip())
        if not any(address in ipaddress.ip_network(n) for n in ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16')):
            raise ValueError()
        port = int(data.get('port', current['port']))
        if not 1 <= port <= 65535:
            raise ValueError()
        raw = data.get('channels', current['channels'])
        if isinstance(raw, str):
            raw = raw.split(',')
        if not isinstance(raw, list) or not raw:
            raise ValueError()
        channels = sorted(set(int(c) for c in raw if not isinstance(c, bool)))
        if not channels or len(channels)>16 or any(not 1<=c<=32 for c in channels):
            raise ValueError()
    except (ValueError, TypeError):
        raise ValueError('Confira o IP local, a porta e os canais (1 a 32, separados por vírgula).') from None
    username = data.get('username', current['username'])
    password = data.get('password', '')
    if not isinstance(username, str) or not username.strip() or len(username)>80 or not isinstance(password, str) or len(password)>256:
        raise ValueError('Usuário ou senha inválidos.')
    with store.lock:
        cfg.update(camera_host=str(address), camera_port=port, camera_username=username.strip(),
                   camera_channels=channels, camera_paused=False)
        if password:
            cfg['camera_password'] = password
        if data.get('disconnect') is True:
            cfg['camera_password'] = ''
        store.save_config(cfg)
        with _lock:
            _generation += 1
            _cache.clear(); _errors.clear()
    return settings(cfg)


def _download(config, password, channel):
    session = requests.Session()
    session.trust_env = False
    session.auth = HTTPDigestAuth(config['username'], password)
    try:
        with session.get(f"http://{config['host']}:{config['port']}/cgi-bin/snapshot.cgi",
                         params={'channel':channel}, timeout=(3,6), stream=True, allow_redirects=False) as response:
            if response.status_code in (401,403):
                raise PermissionError()
            if response.status_code != 200:
                raise CameraError('O DVR não forneceu a captura deste canal.')
            chunks, size = [], 0
            for chunk in response.iter_content(32768):
                size += len(chunk)
                if size > MAX_BYTES:
                    raise CameraError('A imagem recebida excedeu o limite.')
                chunks.append(chunk)
        raw = b''.join(chunks)
        with Image.open(io.BytesIO(raw)) as image:
            if image.format != 'JPEG' or image.width*image.height>16000000:
                raise CameraError('O DVR não retornou uma captura JPEG válida.')
            image.thumbnail((960,540))
            output = io.BytesIO()
            image.convert('RGB').save(output, format='JPEG', quality=75)
            return output.getvalue()
    finally:
        session.close()


def snapshot(channel, cfg, download=None):
    with store.lock:
        config = copy.deepcopy(settings(cfg))
        password = cfg.get('camera_password', '')
        with _lock:
            generation = _generation
    if channel not in config['channels']:
        raise CameraError('Este canal não está selecionado na configuração.')
    if not config['configured']:
        raise CameraError('Cadastre o acesso ao DVR na aba Câmeras.')
    if config['paused']:
        raise CameraError('Acesso pausado. Confira as credenciais e conecte novamente.')
    with _lock:
        cached = _cache.get(channel)
        if cached and time.time()-cached[0]<TTL:
            return cached
    if not _fetch_lock.acquire(timeout=1):
        raise CameraError('Outra captura está em andamento. Aguarde a próxima atualização.')
    try:
        with _lock:
            if generation != _generation:
                raise CameraError('A configuração foi alterada. Atualize a visualização.')
            cached = _cache.get(channel)
            if cached and time.time()-cached[0]<TTL:
                return cached
        body = (download or _download)(config,password,channel)
        result = (time.time(),body)
        with _lock:
            if generation != _generation:
                raise CameraError('A configuração foi alterada. Atualize a visualização.')
            _cache[channel] = result
            _errors.pop(channel,None)
        return result
    except PermissionError:
        with store.lock:
            with _lock:
                if generation == _generation:
                    cfg['camera_paused'] = True
                    store.save_config(cfg)
        raise CameraError('O DVR recusou o acesso. Confira usuário e senha; novas tentativas foram pausadas.') from None
    except CameraError:
        raise
    except Exception:
        raise CameraError('Não foi possível obter a captura. Confira o DVR e a conexão.') from None
    finally:
        _fetch_lock.release()
