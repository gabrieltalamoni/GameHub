"""Dados de leitura do PC, validados e com validade curta."""
import math
import time

RANGES = {'cpu_load': (0,100), 'gpu_load': (0,100), 'ram_load': (0,100),
          'cpu_temp': (1,150), 'gpu_temp': (1,150), 'gpu_hotspot': (1,150),
          'gpu_fan_rpm': (0,20000), 'gpu_power': (0,1500),
          'ram_used_gb': (0,4096), 'ram_total_gb': (0,4096)}


def clean(value, now=None):
    now = time.time() if now is None else now
    result = {key: None for key in RANGES}
    result.update(cpu_name='', gpu_name='', sampled_at=0)
    if not isinstance(value, dict):
        return result
    at = value.get('sampled_at')
    if type(at) not in (int,float) or not math.isfinite(at) or not -5 <= now-at <= 30:
        return result
    result['sampled_at'] = int(at)
    for key, (low, high) in RANGES.items():
        number = value.get(key)
        if type(number) in (int,float) and math.isfinite(number) and low <= number <= high:
            result[key] = round(number, 1)
    for key in ('cpu_name', 'gpu_name'):
        name = value.get(key)
        if isinstance(name, str):
            result[key] = ''.join(c for c in name[:100] if c.isprintable())
    return result


def status(value, online, now=None):
    result = clean(value if online else None, now)
    result['fresh'] = bool(result['sampled_at'])
    result['available'] = result['fresh'] and any(result[key] is not None for key in RANGES)
    result['message'] = ('Atualizado a cada 5 s.' if result['available'] else
                         'Aguardando o coletor de sensores do Windows.' if online else 'PC desconectado.')
    return result
