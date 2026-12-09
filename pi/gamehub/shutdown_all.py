"""Desligamento coordenado, sem cortar tomadas nem repetir ações de energia."""
import copy
import secrets
import threading
import time
from concurrent.futures import ThreadPoolExecutor, as_completed

import lights
import pc
import consoles
import tuya
import tv

_lock = threading.RLock()
_job = None
_last_started = {}
COOLDOWN = 90
GANG_LIGHTS = {'eb73cdbcad29760a47dyfu'}
EXCLUDED = ['Led total: o botão Power alterna; não há Desligar independente.',
            'LED TV e mesa: excluído por conflito com a controladora do PC.',
            'Tomadas, portões e fechaduras não fazem parte deste botão.']


class StepError(ValueError):
    pass


def _light_off(name):
    result = getattr(lights, name)(on=False)
    if not result.get('ok') or result.get('on') is not False:
        raise StepError('A fita não confirmou que apagou.')
    return 'done', 'Apagada, com estado confirmado.'


def _tuya_off(cfg, device_id, on=False):
    device = next((d for d in tuya.state['devices'] if d['id'] == device_id), None)
    if not device or device.get('cat') in tuya.SECURITY_CATS:
        raise StepError('A luz não está mais disponível neste cadastro.')
    if not device.get('light') and device_id not in GANG_LIGHTS:
        raise StepError('Este aparelho não está incluído como iluminação.')
    codes = [g['code'] for g in device.get('gangs') or []] or [device.get('switch')]
    if not all(isinstance(code, str) and code for code in codes):
        raise StepError('Não há comando independente de desligar.')
    targets = [device_id]
    for linked in device.get('linked') or []:
        other = next((d for d in tuya.state['devices'] if d['id'] == linked), None)
        if other and other.get('cat') == device.get('cat') and other.get('cat') not in tuya.SECURITY_CATS:
            targets.append(linked)
    for target in targets:
        try:
            result = tuya._call(cfg, 'POST', '/v1.0/iot-03/devices/' + target + '/commands',
                                body={'commands': [{'code': code, 'value': on} for code in codes]})
            if result is not True:
                raise ValueError()
            return 'sent', 'Comando de ligar enviado.' if on else 'Comando de desligamento enviado.'
        except Exception:
            continue
    raise StepError('A Tuya não confirmou o envio para esta luz.')


def _remote_off(cfg, selection):
    result = tuya.remote_command(cfg, selection)
    if not result.get('ok'):
        raise StepError('O Controle Universal não confirmou o envio.')
    return 'sent', 'Desligar enviado; o LED não informa o estado de volta.'


def _console_off(name):
    result = consoles.command(name, 'sleep', {})
    if not result.get('ok'):
        raise StepError(result.get('message') or 'O console não confirmou a operação.')
    return 'sent', result.get('message') or 'Pedido enviado ao console.'


def _tv_off():
    try:
        return 'sent', tv.command('off', {})
    except Exception:
        raise StepError('A TV não confirmou o comando de desligar.')


def _pc_off(cfg, job_id):
    with _lock:
        if not _job or _job['job_id'] != job_id or _job.get('pc_cancel_requested'):
            return 'canceled', 'Desligamento do PC cancelado.'
        pc.queue_global_shutdown(job_id)
    end = time.monotonic() + 21
    while time.monotonic() < end:
        current = pc.global_shutdown_status(job_id)
        if current['state'] == 'delivered':
            return 'scheduled', 'Entregue ao Windows: LEDs do PC apagados e desligamento em 60 s.'
        if current['state'] in ('expired', 'canceled', 'cancel_requested'):
            if current['state'] == 'expired':
                raise StepError('O app do PC não recebeu o pedido a tempo; ele expirou.')
            return 'canceled', 'Desligamento do PC cancelado.'
        time.sleep(.2)
    raise StepError('Não foi possível confirmar a entrega ao PC.')


def _light_on(name, brightness=None):
    settings = {} if brightness is None else {'bri': brightness}
    result = getattr(lights, name)(on=True, **settings)
    if not result.get('ok') or result.get('on') is not True:
        raise StepError('A fita não confirmou que acendeu.')
    if brightness is not None:
        if result.get('bri') != brightness:
            raise StepError('A mesa acendeu, mas o brilho solicitado não foi confirmado.')
        return 'done', f'Mesa acesa a {brightness}%, confirmado pelo controlador.'
    return 'done', 'Acesa, com estado confirmado.'


def _console_on(name):
    result = consoles.command(name, 'wake', {})
    if not result.get('ok'):
        raise StepError(result.get('message') or 'O console não confirmou a operação.')
    return 'sent', result.get('message') or 'Ligar enviado ao console.'


def _pc_on(cfg):
    if not pc.online():
        pc.wake(cfg.get('pc_mac'))
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline and not pc.online():
            time.sleep(.5)
    if pc.online():
        pc.queue(pc.rgb_cmd(on=True))
        return 'sent', 'PC conectado; ligar os LEDs do PC foi solicitado.'
    return 'sent', 'Wake-on-LAN enviado; o PC ainda não confirmou a conexão.'


def _remote_on(cfg, selection):
    result = tuya.remote_command(cfg, selection)
    if not result.get('ok'):
        raise StepError('O Controle Universal não confirmou o envio.')
    return 'sent', 'Ligar enviado; o LED não informa o estado de volta.'


def _build_on(cfg, job_id, base, scene=None):
    remotes = tuya.remotes_status(cfg)
    remote = next((r for r in remotes.get('devices', []) if tuya._remote_name(r['name']) == 'led hexagonal'), None)
    key = next((k for k in remote['keys'] if tuya._remote_name(k['name']) == 'ligar'), None) if remote else None
    selection = {'hub_id': remote['hub_id'], 'id': remote['id'], 'key': key['id']} if key else None
    states = consoles.status()
    result = []
    for original, _ in base:
        item = {**original, 'mode': 'Ligar'}
        identity = item['id']
        action = None
        if identity in ('cob', 'ws', 'ceiling'):
            brightness = 40 if identity == 'cob' and scene in ('jogar-ps5', 'jogar-xbox') else None
            action = lambda name=identity, bri=brightness: _light_on(name, bri)
        elif identity.startswith('tuya:'):
            action = lambda name=identity[5:]: _tuya_off(cfg, name, on=True)
        elif identity == 'hexagonal':
            item.update(available=bool(selection and remote.get('online') and remotes.get('ok')), reason='Botão Ligar indisponível.')
            action = lambda: _remote_on(cfg, selection)
        elif identity == 'tv':
            action = lambda: ('sent', tv.command('on', {}))
        elif identity in ('ps5', 'xbox'):
            item.update(available=bool(states[identity].get('can_wake')), reason='Ligar pela rede indisponível; confira repouso/suspensão e a conexão.')
            action = lambda name=identity: _console_on(name)
        elif identity == 'pc':
            mac = (cfg.get('pc_mac') or '').replace(':', '').replace('-', '')
            valid = len(mac) == 12 and all(c in '0123456789abcdefABCDEF' for c in mac)
            item.update(available=bool(pc.online() or valid), mode='Ligar pela rede e acender LEDs do PC', reason='Endereço de rede do PC desconhecido.')
            action = lambda: _pc_on(cfg)
        if action is None:
            item.update(available=False, reason='Ligar indisponível para este aparelho.')
            action = lambda: None
        if item['available']:
            item['reason'] = ''
        result.append((item, action))
    return result


def _build(cfg, job_id):
    steps = []
    def add(identity, name, mode, available, reason, action):
        steps.append(({'id': identity, 'name': name, 'mode': mode, 'available': bool(available),
                       'reason': reason if not available else ''}, action))
    setting = cfg.get('lights') or {}
    for identity, name, key in [('cob', 'Mesa · consoles', 'cob_ip'), ('ws', 'Mesa · PC', 'ws_mac'),
                                ('ceiling', 'LED do teto', 'ceiling_ip')]:
        add(identity, name, 'Apagar', setting.get(key), 'Controlador não configurado.', lambda key=identity: _light_off(key))
    for device in list(tuya.state['devices']):
        if device.get('cat') in tuya.SECURITY_CATS or device.get('kind') == 'hidden':
            continue
        if (device.get('light') and device.get('switch')) or device['id'] in GANG_LIGHTS:
            add('tuya:' + device['id'], device['name'], 'Apagar', device.get('online'), 'Luz fora do ar.',
                lambda identity=device['id']: _tuya_off(cfg, identity))
    if cfg.get('tuya_id') and not tuya.state.get('ok'):
        add('tuya-pending', 'Iluminação Tuya', 'Apagar', False, 'A lista de luzes Tuya está indisponível.', lambda: None)
    remotes = tuya.remotes_status(cfg)
    found_hexagonal = False
    for remote in remotes.get('devices', []):
        if tuya._remote_name(remote['name']) != 'led hexagonal':
            continue
        found_hexagonal = True
        off = next((k for k in remote['keys'] if tuya._remote_name(k['name']) == 'desligar'), None)
        selection = {'hub_id': remote['hub_id'], 'id': remote['id'], 'key': off['id']} if off else None
        add('hexagonal', remote['name'], 'Desligar', off and remote.get('online') and remotes.get('ok'),
            'Botão Desligar indisponível; atualize os controles.', lambda selection=selection: _remote_off(cfg, selection))
    if not found_hexagonal:
        add('hexagonal', 'Led hexagonal', 'Desligar', False, 'Controle Universal indisponível; atualize os controles.', lambda: None)
    television = tv.status()
    add('tv', 'TV do quarto', 'Desligar', television.get('paired') and television.get('connected'),
        'TV desconectada ou não pareada.', _tv_off)
    states = consoles.status()
    for identity, label, mode, ready in [('ps5', 'PlayStation 5', 'Repouso (comando disponível)', 'paired'),
                                        ('xbox', 'Xbox Series X', 'Desligar conforme o modo de energia do Xbox', 'authenticated')]:
        available = states[identity].get(ready) and states[identity].get('available')
        add(identity, label, mode, available, 'Console indisponível; confira a conexão.', lambda key=identity: _console_off(key))
    add('pc', 'PC e LEDs do PC', 'Desligamento completo em 60 s após receber o pedido', pc.online(),
        'O app do PC está desconectado.', lambda: _pc_off(cfg, job_id))
    return steps


def _groups(plan):
    identities = {item['id'] for item in plan}
    presets = [
        ('videogame', 'Videogames e TV', ['tv', 'ps5', 'xbox']),
        ('setup-pc', 'PC e mesa', ['ws', 'pc']),
        ('tv-ps5', 'TV e PS5', ['tv', 'ps5']),
        ('tv-xbox', 'TV e Xbox', ['tv', 'xbox']),
        ('tv', 'TV', ['tv']),
        ('consoles', 'Consoles', ['ps5', 'xbox']),
        ('ps5', 'PS5', ['ps5']),
        ('xbox', 'Xbox', ['xbox']),
        ('pc', 'PC', ['pc']),
        ('lights', 'Luzes', [item['id'] for item in plan if item['id'] not in {'tv', 'ps5', 'xbox', 'pc'}]),
        ('jogar-ps5', 'Jogar PS5', ['tv', 'ps5', 'cob']),
        ('jogar-xbox', 'Jogar Xbox', ['tv', 'xbox', 'cob']),
    ]
    return [{'id': identity, 'name': name, 'targets': [key for key in targets if key in identities],
             'devices': [item['name'] for item in plan if item['id'] in targets]}
            for identity, name, targets in presets]


def status(cfg):
    with _lock:
        current = copy.deepcopy(_job)
        recent = dict(_last_started)
    can_select = not current or current['done']
    if current:
        current.pop('_started', None)
        phase = pc.global_shutdown_status(current['job_id']).get('state')
        row = next((item for item in current['steps'] if item['id'] == 'pc'), {})
        current['can_cancel_pc'] = bool(current.get('intent', 'off') == 'off' and row.get('available') and not current.get('pc_cancel_requested') and
                                       (row.get('state') in ('pending', 'running') or phase == 'queued'))
        delivery = pc.global_shutdown_status(current['job_id'])
        if phase == 'delivered' and time.time() - delivery.get('delivered_at', 0) < 65:
            can_select = False
            current['can_cancel_pc'] = not current.get('pc_cancel_requested')
    base = _build(cfg, '')
    plan = [s for s, _ in base]
    on_plan = {s['id']: s for s, _ in _build_on(cfg, '', base)}
    now = time.monotonic()
    blocked = set()
    on_blocked = set()
    for item in plan:
        wait = max(0, COOLDOWN - (now - recent.get(item['id'], float('-inf'))))
        item['retry_after'] = int(wait) + bool(wait)
        item['can_start'] = can_select and not wait
        on_wait = max(0, COOLDOWN - (now - recent.get('on:' + item['id'], float('-inf'))))
        item.update(on_available=on_plan[item['id']]['available'], on_mode=on_plan[item['id']]['mode'], on_reason=on_plan[item['id']]['reason'],
                    on_retry_after=int(on_wait) + bool(on_wait), can_on=can_select and not on_wait)
        if on_wait:
            on_blocked.add(item['id'])
        if wait:
            blocked.add(item['id'])
    groups = _groups(plan)
    for group in groups:
        group['can_start'] = can_select and bool(group['targets']) and not blocked.intersection(group['targets'])
        group['can_on'] = can_select and bool(group['targets']) and not on_blocked.intersection(group['targets'])
    return {'can_start': can_select and not blocked, 'can_select': can_select,
            'groups': groups, 'plan': plan, 'excluded': list(EXCLUDED), 'job': current}


def pixel_scene():
    """Resumo em memória, sem reconstruir o plano nem consultar dispositivos."""
    with _lock:
        if not _job:
            return None
        return (_job["job_id"], _job["name"], _job["intent"], _job["done"], _job["ok"])


def job_status(job_id, cfg):
    current = status(cfg)['job']
    if not current or current['job_id'] != job_id:
        return {'done': True, 'ok': False, 'message': 'Operação não encontrada.'}
    return current


def _update(job_id, identity, state, message):
    with _lock:
        if not _job or _job['job_id'] != job_id:
            return
        item = next(s for s in _job['steps'] if s['id'] == identity)
        item.update(state=state, message=message)


def _perform(job_id, item, action):
    if not item['available']:
        _update(job_id, item['id'], 'failed', item['reason'])
        return
    _update(job_id, item['id'], 'running', 'Aguardando o aparelho...')
    try:
        phase, message = action()
    except StepError as exc:
        phase, message = 'failed', str(exc)
    except Exception:
        phase, message = 'failed', 'Não foi possível confirmar esta etapa.'
    _update(job_id, item['id'], phase, message)


def _run(cfg, job_id, steps, intent='off'):
    try:
        with ThreadPoolExecutor(max_workers=6) as executor:
            work = [executor.submit(_perform, job_id, item, action) for item, action in steps if intent == 'on' or item['id'] != 'pc']
            for future in as_completed(work):
                future.result()
        for item, action in steps:
            if intent == 'off' and item['id'] == 'pc':
                _perform(job_id, item, action)
    finally:
        with _lock:
            if _job and _job['job_id'] == job_id:
                ok = all(s['state'] not in ('failed', 'pending', 'running') for s in _job['steps'])
                _job.update(done=True, ok=ok, message=('Ativação enviada. Confira os resultados.' if intent == 'on' else 'Desligamento enviado. Confira os resultados.') if ok else 'Concluído com pendências. Veja os resultados por aparelho.')


def start(cfg, targets=None, scene=None, intent='off'):
    global _job
    with _lock:
        if intent not in ('on', 'off'):
            return {'ok': False, 'message': 'Escolha Ligar ou Desligar.'}
        if intent == 'on' and targets is None and scene is None:
            return {'ok': False, 'message': 'Escolha a cena ou os aparelhos que deseja ligar.'}
        current = status(cfg)
        if not current['can_select']:
            return {'ok': False, 'message': 'Aguarde a operação atual ou o prazo do PC antes de iniciar outro desligamento.'}
        allowed = {item['id'] for item in current['plan']}
        name = 'Desligar tudo'
        if scene is not None:
            group = next((g for g in current['groups'] if g['id'] == scene), None)
            if targets is not None or not group or not group['targets']:
                return {'ok': False, 'message': 'Grupo de desligamento inválido.'}
            targets, name = group['targets'], group['name']
        if targets is not None:
            if (not isinstance(targets, list) or not targets or len(targets) > 100
                    or any(not isinstance(key, str) or key not in allowed for key in targets)):
                return {'ok': False, 'message': 'Escolha somente aparelhos incluídos no plano de desligamento.'}
            selected = set(targets)
            if scene is None:
                name = 'Aparelhos selecionados'
        else:
            selected = allowed
        if any(item['id'] in selected and item['on_retry_after' if intent == 'on' else 'retry_after'] for item in current['plan']):
            return {'ok': False, 'message': 'Um aparelho selecionado recebeu um pedido recente. Aguarde antes de repetir; outros grupos continuam disponíveis.'}
        identity = secrets.token_urlsafe(24)
        base = _build(cfg, identity)
        steps = [(item, action) for item, action in (_build_on(cfg, identity, base, scene) if intent == 'on' else base) if item['id'] in selected]
        if not steps:
            return {'ok': False, 'message': 'Nenhum aparelho disponível neste grupo.'}
        for item, _ in steps:
            _last_started[('on:' if intent == 'on' else '') + item['id']] = time.monotonic()
        _job = {'job_id': identity, '_started': time.monotonic(), 'done': False, 'ok': None, 'pc_cancel_requested': False,
                'name': name, 'intent': intent,
                'message': 'Ativação em andamento...' if intent == 'on' else 'Desligamento em andamento...',
                'steps': [{**item, 'state': 'pending', 'message': ''} for item, _ in steps]}
        threading.Thread(target=_run, args=(cfg, identity, steps, intent), daemon=True).start()
        return {'ok': True, 'job_id': identity, 'message': _job['message']}


def cancel_pc(cfg, job_id):
    with _lock:
        if not _job or _job['job_id'] != job_id:
            return {'ok': False, 'message': 'Operação não encontrada.'}
        if _job.get('intent', 'off') != 'off' or not any(item['id'] == 'pc' for item in _job['steps']):
            return {'ok': False, 'message': 'Esta operação não inclui o PC.'}
        _job['pc_cancel_requested'] = True
        phase = pc.global_shutdown_status(job_id).get('state')
        if phase == 'missing':
            _update(job_id, 'pc', 'canceled', 'Desligamento do PC cancelado antes da entrega.')
            return {'ok': True, 'message': 'Desligamento do PC cancelado antes da entrega.'}
    try:
        message = pc.cancel_global_shutdown(job_id, cfg)
        _update(job_id, 'pc', 'canceled', message)
        return {'ok': True, 'message': message}
    except Exception:
        with _lock:
            if _job and _job['job_id'] == job_id:
                _job['pc_cancel_requested'] = False
        return {'ok': False, 'message': 'Não foi possível entregar o cancelamento ao PC.'}
