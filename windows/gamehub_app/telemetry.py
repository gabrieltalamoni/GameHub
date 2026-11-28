"""Lê a amostra local; o coletor de hardware roda separado do controle do PC."""
import json
import os
import time
from pathlib import Path

SAMPLE_PATH = Path(os.environ.get('PROGRAMDATA', r'C:\ProgramData')) / 'GameHubSensors' / 'metrics.json'


def snapshot(path=None, now=None):
    try:
        path = Path(path or SAMPLE_PATH)
        if path.stat().st_size > 16384:
            return {}
        data = json.loads(path.read_text(encoding='utf-8-sig'))
        if not isinstance(data, dict):
            return {}
        at = data.get('sampled_at')
        if type(at) not in (int, float) or not 0 <= (time.time() if now is None else now) - at <= 25:
            return {}
        return data
    except (OSError, ValueError, TypeError):
        return {}
