"""Importação local de GIFs para o controlador iPixel 64 × 16."""
import hashlib
import io
import os
import tempfile
import threading
from pathlib import Path

from PIL import Image, ImageSequence

MAX_INPUT = 4 * 1024 * 1024
MAX_OUTPUT = 12 * 1024
conversion_lock = threading.Lock()


def normalize(raw):
    frames, times = [], []
    with Image.open(io.BytesIO(raw)) as source:
        if source.format != "GIF":
            raise ValueError("Escolha um arquivo GIF.")
        if source.width*source.height > 2_000_000:
            raise ValueError("Resolução muito alta.")
        for frame in ImageSequence.Iterator(source):
            width, height = frame.size
            if width*height > 2_000_000 or (len(frames)+1)*width*height > 32_000_000 or len(frames)>=240:
                raise ValueError("GIF muito complexo. Reduza a resolução ou a duração.")
            image = frame.convert("RGBA")
            image.thumbnail((64,16),Image.Resampling.LANCZOS)
            canvas = Image.new("RGB",(64,16))
            canvas.paste(image,((64-image.width)//2,(16-image.height)//2),image)
            frames.append(canvas.quantize(colors=32))
            times.append(max(20,min(60000,int(frame.info.get("duration",100) or 100))))
    step = max(1,(len(frames)+39)//40)
    while True:
        selected = frames[::step]
        output = io.BytesIO()
        selected[0].save(output,format="GIF",save_all=True,append_images=selected[1:],
                         duration=[min(655350,sum(times[i:i+step])) for i in range(0,len(times),step)],
                         loop=0,optimize=True,disposal=2)
        if output.tell() <= MAX_OUTPUT:
            return output.getvalue()
        step *= 2


def save(directory, content):
    directory.mkdir(mode=0o700,parents=True,exist_ok=True)
    key = "gif-" + hashlib.sha256(content).hexdigest()
    target = directory/(key+".gif")
    if not target.exists():
        with tempfile.NamedTemporaryFile(dir=directory,delete=False) as tmp:
            try:
                tmp.write(content)
                tmp.close()
                os.replace(tmp.name,target)
            finally:
                Path(tmp.name).unlink(missing_ok=True)
    return key
