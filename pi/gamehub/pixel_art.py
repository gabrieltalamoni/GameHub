"""Arte original em pixels e composição da mensagem no quadro de 64 × 16."""
import io
from pathlib import Path
from PIL import Image, ImageColor, ImageDraw, ImageFont, ImageSequence

ASSETS = Path(__file__).parent / "static" / "pixel"
ICONS = {
    "jogar": ["011111110","110000011","111010101","110000011","110000011","100000001"],
    "trofeu": ["111111111","101111101","111111111","001111100","000111000","000010000","001111100"],
    "casa": ["000010000","000111000","001111100","011111110","101000101","001010100","001111100"],
    "alerta": ["000010000","000111000","001101100","011101110","111111111","111101111"],
    "energia": ["000011100","000111000","001110000","011111110","000011100","000111000","001100000"],
    "cinema": ["111111111","101010101","111111111","100000001","100111001","100000001","111111111"],
    "noite": ["000111000","001100000","011000000","011000000","011100001","001111110","000111100"],
}


PANORAMAS = {"aurora": "Aurora boreal", "orbita": "Órbita", "arcade": "Pista neon"}


def panorama(name, phase):
    frame = Image.new("RGB", (64, 16), "#040418")
    d = ImageDraw.Draw(frame)
    for i in range(18):
        d.point(((i*19+7)%64, (i*7+1)%13), fill="#9098c7" if (i+phase)%4 else "#fff5c2")
    if name == "aurora":
        import math
        for x in range(64):
            y = round(5+2*math.sin(x/9+phase*math.pi/4)+math.sin(x/4))
            d.line((x,y-2,x,y),fill="#174c63")
            d.point((x,y+1),fill="#45ddaa")
        d.polygon([(0,16),(0,12),(10,8),(19,14),(32,9),(44,14),(55,8),(63,12),(63,16)],fill="#32335c")
        d.polygon([(0,16),(15,12),(24,15),(41,10),(53,15),(60,12),(63,14),(63,16)],fill="#16152e")
    elif name == "orbita":
        d.ellipse((19,1,42,14),fill="#9751b0")
        d.ellipse((21,2,38,10),fill="#ed916c")
        d.line([(13,13),(18,13),(40,7),(49,3),(46,3)],fill="#ffe1a1",width=2)
        d.point((5+phase*2,4),fill="#91e2ff")
        d.line((2+phase*2,3,4+phase*2,4),fill="#375c8e")
    else:
        d.ellipse((26,1,38,11),fill="#ff9770")
        d.line((25,6,39,6),fill="#8a427d")
        d.polygon([(0,10),(8,5),(13,8),(19,4),(28,10),(44,8),(53,4),(63,9),(63,11),(0,11)],fill="#634486")
        for x in range(-32,98,14):
            d.line((32+(x-32)//6,10,x,15),fill="#a44ec9")
        for y in (11+(phase//4),13+(phase//4)):
            d.line((0,y,63,y),fill="#41adb9")
    return frame


def black_screen():
    data = io.BytesIO()
    Image.new("RGB",(64,16)).save(data,format="PNG")
    return data.getvalue()


def generate():
    ASSETS.mkdir(exist_ok=True)
    for name, rows in ICONS.items():
        frames = []
        for n in range(8):
            frame = Image.new("RGB", (64, 16))
            draw = ImageDraw.Draw(frame)
            for y, row in enumerate(rows):
                for x, bit in enumerate(row):
                    if bit == "1":
                        draw.point((2+x, 4+y+(n in (3,4))), fill="white")
            for x in range(15,64):
                level = max(0, 140-abs(x-(15+n*7))*18)
                draw.point((x,15), fill=(level,)*3)
            frames.append(frame)
        frames[0].save(ASSETS/(name+".gif"),save_all=True,append_images=frames[1:],loop=0,duration=180)

    for name in PANORAMAS:
        frames = [panorama(name, phase) for phase in range(8)]
        frames[0].save(ASSETS/(name+".gif"),save_all=True,append_images=frames[1:],loop=0,duration=180)


def compose(message, gif, color):
    tint = ImageColor.getrgb(color)
    font = ImageFont.load_default()
    message = message.encode("latin-1","replace").decode("latin-1")
    with Image.open(ASSETS/(gif+".gif")) as src:
        art = [f.convert("L") for f in ImageSequence.Iterator(src)]
    travel = font.getlength(message) > 48
    frames = []
    page_width = 48
    pages = [message]
    if travel:
        pages = []
        remaining = message
        while remaining:
            end = 1
            while end < len(remaining) and font.getlength(remaining[:end+1]) <= page_width:
                end += 1
            split = remaining.rfind(" ",0,end+1) if end < len(remaining) else -1
            end = split if split > 0 else end
            pages.append(remaining[:end])
            remaining = remaining[end:].lstrip()
    count = len(pages) if travel else 8
    for n in range(count):
        mask = art[n%len(art)].copy()
        label = Image.new("L",(49,14))
        ImageDraw.Draw(label).text((0,0),pages[n % len(pages)],font=font,fill=255)
        mask.paste(label,(15,1))
        frames.append(Image.composite(Image.new("RGB",(64,16),tint),Image.new("RGB",(64,16)),mask))
    output = io.BytesIO()
    frames[0].save(output,format="GIF",save_all=True,append_images=frames[1:],loop=0,duration=900 if travel else 180)
    return output.getvalue()


if __name__ == "__main__":
    generate()
