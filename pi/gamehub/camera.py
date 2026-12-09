"""Snapshots locais do DVR Intelbras; credenciais e JPEG ficam no Pi."""
import copy
import io
import ipaddress
import threading
import time

from PIL import Image, ImageDraw, ImageFont, ImageOps
from datetime import datetime, timezone, timedelta
from zoneinfo import ZoneInfo
from urllib.parse import quote
import requests
from requests.auth import HTTPDigestAuth
import store

TTL = 30
MAX_BYTES = 2*1024*1024
_lock = threading.RLock()
_fetch_lock = threading.Lock()
_cache = {}
_errors = {}
_generation = 0
_rtsp_preferred = set()
_mosaic = {'at':0,'body':None,'busy':False,'started':0,'frames':[]}
try:
    _timezone=ZoneInfo('America/Sao_Paulo')
except Exception:
    _timezone=timezone(timedelta(hours=-3))


class CameraError(Exception):
    pass


class CameraPending(CameraError):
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
        result['mosaic'] = {key:copy.deepcopy(_mosaic[key]) for key in ('at','busy','frames')}
        result['refresh_seconds'] = TTL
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
        if not channels or len(channels)>4 or any(not 1<=c<=32 for c in channels):
            raise ValueError()
    except (ValueError, TypeError):
        raise ValueError('Confira o IP local, a porta e até quatro canais (1 a 32, separados por vírgula).') from None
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
            _rtsp_preferred.clear()
            _mosaic.update(at=0,body=None,busy=False,started=0,frames=[])
    return settings(cfg)


def _download_http(config, password, channel):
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


def _download_rtsp(config,password,channel):
    try:
        import av
        # A URL fica só na memória; não passar credenciais para processos ou logs.
        user=quote(config['username'],safe='');secret=quote(password,safe='')
        url=f"rtsp://{user}:{secret}@{config['host']}:554/cam/realmonitor?channel={channel}&subtype=1"
        deadline=time.monotonic()+8
        with av.logging.Capture(local=False):
            with av.open(url,options={'rtsp_transport':'tcp'},timeout=(4,5)) as container:
                # Entrar no fluxo entre quadros pode produzir imagem parcial.
                # Aguarde um quadro-chave íntegro e encerre a conexão em seguida.
                for index,frame in enumerate(container.decode(video=0)):
                    if time.monotonic()>deadline or index>=120:break
                    if not frame.key_frame or frame.is_corrupt:continue
                    image=frame.to_image()
                    image.thumbnail((960,540))
                    output=io.BytesIO();image.convert('RGB').save(output,format='JPEG',quality=75)
                    return output.getvalue()
                raise CameraError('O fluxo não forneceu um quadro completo no prazo.')
    except Exception:
        raise CameraError('O fluxo alternativo não forneceu uma captura. A última imagem foi mantida.') from None


def _download(config,password,channel):
    key=(config['host'],config['port'],config['username'],channel)
    with _lock:prefer_rtsp=key in _rtsp_preferred
    if prefer_rtsp:
        try:return _download_rtsp(config,password,channel)
        except CameraError:pass
    try:
        image=_download_http(config,password,channel)
        with _lock:_rtsp_preferred.discard(key)
        return image
    except PermissionError:
        raise
    except Exception:
        if prefer_rtsp:raise CameraError('Captura indisponível. A última imagem foi mantida.') from None
        image=_download_rtsp(config,password,channel)
        with _lock:_rtsp_preferred.add(key)
        return image


def snapshot(channel, cfg, download=None, *, force=False):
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
        if not force and cached and time.time()-cached[0]<TTL:
            return cached
    if not _fetch_lock.acquire(timeout=1):
        raise CameraError('Outra captura está em andamento. Aguarde a próxima atualização.')
    try:
        with _lock:
            if generation != _generation:
                raise CameraError('A configuração foi alterada. Atualize a visualização.')
            cached = _cache.get(channel)
            if not force and cached and time.time()-cached[0]<TTL:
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


def _compose_mosaic(frames):
    canvas=Image.new('RGB',(960,540),(8,13,25))
    draw=ImageDraw.Draw(canvas)
    font=None
    for path in ['/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf','C:/Windows/Fonts/arial.ttf']:
        try:font=ImageFont.truetype(path,18);break
        except OSError:pass
    font=font or ImageFont.load_default()
    for index in range(4):
        x,y=(index%2)*480,(index//2)*270
        frame=frames[index] if index<len(frames) else {'channel':None,'at':0,'body':None,'ok':False}
        if frame.get('body'):
            with Image.open(io.BytesIO(frame['body'])) as image:
                tile=ImageOps.contain(image.convert('RGB'),(480,236))
                canvas.paste(tile,(x+(480-tile.width)//2,y+34+(236-tile.height)//2))
        else:
            draw.text((x+18,y+120),'Sem captura' if frame['channel'] else 'Canal não selecionado',font=font,fill='#b4bed0')
        draw.rectangle((x,y,x+479,y+34),fill='#111827')
        label='Canal '+str(frame['channel']) if frame['channel'] else 'Câmera'
        if frame.get('at'):
            clock=datetime.fromtimestamp(frame['at'],_timezone).strftime('%H:%M:%S')
            label+=' · '+('' if frame.get('ok') else 'última ')+clock
        elif frame['channel']:
            label+=' · indisponível'
        draw.text((x+10,y+6),label,font=font,fill='#f0f4ff' if frame.get('ok') else '#ffbd79')
        draw.rectangle((x,y,x+479,y+269),outline='#374151',width=2)
    output=io.BytesIO();canvas.save(output,format='JPEG',quality=75)
    return output.getvalue()


def _refresh_mosaic(cfg,generation,channels,download=None):
    frames=[]
    try:
        for channel in channels:
            with _lock:
                if generation!=_generation:return
            error=''
            try:
                at,body=snapshot(channel,cfg,download,force=True)
                ok=True
            except CameraError as failure:
                error=str(failure)
                with _lock:previous=_cache.get(channel)
                at,body=previous if previous else (0,None)
                ok=False
            frames.append({'channel':channel,'at':at,'body':body,'ok':ok,'error':error})
        body=_compose_mosaic(frames)
        with _lock:
            if generation==_generation:
                _errors.update({frame['channel']:frame['error'] for frame in frames if frame['error']})
                _mosaic.update(at=time.time(),body=body,frames=[{k:v for k,v in f.items() if k!='body'} for f in frames])
    finally:
        with _lock:
            if generation==_generation:_mosaic['busy']=False


def mosaic_snapshot(cfg,launch=None):
    with store.lock:
        config=copy.deepcopy(settings(cfg))
        with _lock:generation=_generation
    if not config['configured']:raise CameraError('Cadastre o acesso ao DVR na aba Câmeras.')
    if config['paused']:raise CameraError('Acesso pausado. Confira as credenciais e conecte novamente.')
    with _lock:
        if generation!=_generation:raise CameraError('A configuração foi alterada. Atualize a visualização.')
        start=not _mosaic['busy'] and (not _mosaic['started'] or time.monotonic()-_mosaic['started']>=TTL)
        if start:_mosaic.update(busy=True,started=time.monotonic())
    if start:
        work=lambda:_refresh_mosaic(cfg,generation,config['channels'][:4])
        try:
            if launch:launch(work)
            else:threading.Thread(target=work,daemon=True).start()
        except Exception:
            with _lock:
                if generation==_generation:_mosaic['busy']=False
            raise CameraError('Não foi possível iniciar a atualização das câmeras.') from None
    with _lock:
        if generation!=_generation:raise CameraError('A configuração foi alterada. Atualize a visualização.')
        if not _mosaic['body']:raise CameraPending('Preparando as quatro capturas...')
        return (_mosaic['at'],_mosaic['body'],_mosaic['busy'],
                max(2,TTL-(time.monotonic()-_mosaic['started'])),
                sum(not frame['ok'] for frame in _mosaic['frames']))

# O navegador consome MP4 fragmentado. O Pi troca o contêiner do H.264 sem decodificar o vídeo.
_live_slots = threading.BoundedSemaphore(2)


class _LiveBuffer:
    def __init__(self):
        self.data = bytearray()

    def write(self, block):
        self.data.extend(block)
        return len(block)

    def take(self):
        data = bytes(self.data)
        self.data.clear()
        return data


def _live_packets(config, password, channel, subtype, generation):
    import av
    user = quote(config["username"], safe="")
    secret = quote(password, safe="")
    url = f"rtsp://{user}:{secret}@{config['host']}:554/cam/realmonitor?channel={channel}&subtype={subtype}"
    with av.open(url, options={"rtsp_transport":"tcp"}, timeout=(4, 6)) as source:
        video = source.streams.video[0]
        if video.codec_context.name != "h264" or not video.width:
            raise CameraError("Fluxo H.264 indisponível.")
        buf = _LiveBuffer()
        with av.open(buf, mode="w", format="mp4", options={
                "movflags":"empty_moov+default_base_moof+frag_keyframe",
                "frag_duration":"500000"}) as target:
            track = target.add_stream_from_template(video)
            started = False
            previous_dts = None
            step = max(1, round(1 / ((video.average_rate or 20) * video.time_base)))
            init_segment = b""
            deadline = time.monotonic() + 10
            for packet in source.demux(video):
                if generation != _generation:
                    return
                if not started:
                    if time.monotonic() > deadline:
                        raise CameraError("O DVR demorou para iniciar o vídeo.")
                    if not packet.is_keyframe:
                        continue
                if not packet.size:
                    continue
                raw = packet.dts if packet.dts is not None else packet.pts
                offset = max(0, packet.pts - raw) if raw is not None and packet.pts is not None else 0
                if raw is None or (previous_dts is not None and raw <= previous_dts):
                    raw = 0 if previous_dts is None else previous_dts + step
                packet.dts = raw
                packet.pts = raw + offset
                previous_dts = raw
                packet.stream = track
                target.mux(packet)
                started = True
                if buf.data:
                    chunk = buf.take()
                    if not init_segment and chunk[4:8] == b"ftyp" and b"moof" not in chunk:
                        init_segment = chunk
                    else:
                        yield init_segment + chunk
                        init_segment = b""


def live_video(cfg, channel):
    config = settings(cfg)
    if not config["configured"] or config["paused"] or channel not in config["channels"]:
        raise CameraError("Este canal está indisponível.")
    password = cfg["camera_password"]
    generation = _generation

    def stream():
        if not _live_slots.acquire(blocking=False):
            raise CameraError("As transmissões estão ocupadas. Tente novamente.")
        try:
            for subtype in (1, 0):
                sent = False
                try:
                    for chunk in _live_packets(config, password, channel, subtype, generation):
                        sent = True
                        yield chunk
                    if sent or generation != _generation:
                        return
                except Exception:
                    if sent:
                        return
            raise CameraError("O DVR não forneceu vídeo H.264 neste canal.")
        finally:
            _live_slots.release()

    return stream()
