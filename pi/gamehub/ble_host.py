"""Observações locais de diagnóstico. Só consulta fontes disponíveis no host."""
from functools import lru_cache
import re
import subprocess
import time


@lru_cache(maxsize=1)
def _sample(bucket):
    events=[]
    connected=None
    try:
        text=subprocess.run(["bluetoothctl","devices","Connected"],capture_output=True,text=True,
                            check=True,timeout=2).stdout
        if "Invalid" not in text and "Unknown" not in text:
            connected=re.findall(r"^Device ([\dA-Fa-f:]{17}) ",text,re.M)
    except (OSError,subprocess.SubprocessError):
        pass
    try:
        text=subprocess.run(["journalctl","-k","-b","--since","-1hour","-n","32","-o","short-unix",
                             "--no-pager","--grep","USB disconnect|[Uu]nder-voltage|[Vv]oltage normal|Bluetooth: hci.*failed"],
                            capture_output=True,text=True,check=True,timeout=3).stdout
        for line in text.splitlines():
            stamp,_,message=line.partition(" ")
            if re.fullmatch(r"\d+\.\d+",stamp):
                events.append({"at":float(stamp),"event":message.partition("kernel: ")[-1][:200]})
    except (OSError,subprocess.SubprocessError):
        pass
    return {"connected_addresses":connected,"kernel_events":events,"sampled_at":time.time()}


def host_status():
    return _sample(int(time.monotonic()//30))
