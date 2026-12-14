"""Saída física do quiosque do Pi. Usa a sessão Wayland do usuário gamehub."""
import json
import os
import subprocess
import threading

_OUTPUT = "HDMI-A-1"
_lock = threading.Lock()


def _randr(*args):
    env = dict(os.environ, XDG_RUNTIME_DIR=f"/run/user/{os.getuid()}", WAYLAND_DISPLAY="wayland-0")
    return subprocess.run(
        ["/usr/bin/wlr-randr", *args], env=env, capture_output=True,
        timeout=3, check=True, text=True,
    ).stdout


def control(on=None):
    """Lê ou define um estado explícito. Repetir uma requisição é seguro."""
    if on is not None and not isinstance(on, bool):
        raise ValueError("Estado HDMI inválido.")
    with _lock:
        if on is not None:
            _randr("--output", _OUTPUT, "--on" if on else "--off")
        outputs = json.loads(_randr("--json"))
        for output in outputs:
            if output.get("name") == _OUTPUT and isinstance(output.get("enabled"), bool):
                return output["enabled"]
        raise OSError("Saída HDMI ausente.")
