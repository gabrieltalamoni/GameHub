"""BlueZ sysfs inventory. Reading this module never starts a scan."""
from pathlib import Path
import re


def _read(path):
    try:
        return path.read_text().strip()
    except OSError:
        return ""


def inventory(root="/sys/class/bluetooth"):
    result = {}
    for path in sorted(Path(root).glob("hci*")):
        if not re.fullmatch(r"hci\d+", path.name):
            continue
        device = (path/"device").resolve()
        usb = next((p for p in (device,*device.parents) if (p/"idVendor").exists()), None)
        address = _read(path/"address").upper()
        port = str(usb) if usb else str(device)
        result[path.name] = dict(hci=path.name, address=address, port=port,
                                 vendor=_read(usb/"idVendor") if usb else "",
                                 product=_read(usb/"idProduct") if usb else "",
                                 manufacturer=_read(usb/"manufacturer") if usb else "",
                                 identity=f"{port}@{address}")
    return result
