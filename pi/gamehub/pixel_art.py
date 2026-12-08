"""Arte original em pixels e composição da mensagem no quadro de 64 × 16."""
import io
import math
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


PANORAMAS = {"aurora": "Aurora boreal", "orbita": "Órbita", "arcade": "Pista neon",
             "recife":"Recife de coral", "farol":"Farol da enseada",
             "vagalumes":"Bosque de vagalumes", "baloes":"Balões ao amanhecer"}


def panorama(name, phase):
    frame = Image.new("RGB", (64, 16), "#040418")
    d = ImageDraw.Draw(frame)
    for i in range(18):
        d.point(((i*19+7)%64, (i*7+1)%13), fill="#9098c7" if (i+phase)%4 else "#fff5c2")
    if name == "aurora":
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
    elif name == "recife":
        d.rectangle((0,0,63,15),fill="#031323")
        for x in range(64):
            y = 2 + round(math.sin(x/6+phase*math.pi/4))
            if x%12<6: d.point((x,y),fill="#175766")
        for x,h in [(2,7),(8,5),(41,6),(57,9),(61,4)]:
            d.line((x,15,x,16-h),fill="#a94d70")
            d.line([(x-2,12),(x-2,10),(x,12),(x+2,10),(x+2,8)],fill="#ed847e")
        for start,depth,color in [(13,5,"#ffd477"),(33,9,"#4dc9c0"),(52,4,"#fa965b")]:
            for pos in [(start+phase*8)%64,(start+phase*8)%64-64]:
                d.polygon([(pos,depth),(pos+3,depth-2),(pos+6,depth),(pos+3,depth+1)],fill=color)
                d.line([(pos-2,depth-1),(pos,depth),(pos-2,depth+1)],fill=color)
    elif name == "farol":
        d.ellipse((48,1,53,6),fill="#f2deb2")
        d.rectangle((0,11,63,15),fill="#0c304c")
        for x in range(-7,64,9):
            y=12+(x%3)
            d.line((x+phase,y,x+phase+3,y),fill="#508098")
        reach = round(5*math.cos(phase*math.pi/4))
        d.polygon([(12,4),(39,3+reach),(39,5+reach)],fill="#625a59")
        d.polygon([(1,15),(5,10),(15,10),(20,15)],fill="#303348")
        d.rectangle((9,5,12,10),fill="#e6c8a3")
        d.line((9,7,12,7),fill="#c65d56")
        d.rectangle((9,3,12,4),fill="#ffdc7c")
        d.line((8,2,13,2),fill="#ae555f")
    elif name == "vagalumes":
        d.rectangle((0,0,63,15),fill="#071824")
        for x,h in [(2,10),(8,6),(15,12),(24,7),(31,10),(42,8),(52,12),(61,9)]:
            d.polygon([(x-5,15),(x,15-h),(x+4,15)],fill="#15413d")
            d.line((x,15-h+3,x,15),fill="#0d2a32")
        for i in range(10):
            a=(phase+i)*math.pi/4
            x=(i*17+round(3*math.cos(a)))%64
            y=6+i%6+round(2*math.sin(a))
            d.point((x,y),fill="#ffe89b" if (phase+i)%4<2 else "#92b565")
            d.point((x-1,y+1),fill="#47634a")
    elif name == "baloes":
        d.rectangle((0,0,63,15),fill="#442b53")
        d.ellipse((44,5,53,14),fill="#ffb772")
        d.polygon([(0,15),(0,11),(10,9),(23,13),(37,9),(50,13),(62,10),(64,15)],fill="#794658")
        for start,y,color in [(6,4,"#ff9877"),(26,2,"#69d6cb"),(48,3,"#f2cb86")]:
            x=start+round(2*math.sin(phase*math.pi/4))
            y+=round(math.cos((phase+start)*math.pi/4))
            d.ellipse((x,y,x+6,y+5),fill=color)
            d.line((x+3,y+1,x+3,y+4),fill="#b46371")
            d.line((x+2,y+6,x+4,y+6),fill="#e8c699")
            d.point((x+3,y+7),fill="#dec0a3")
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
