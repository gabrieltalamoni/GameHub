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


def compose(message, gif, color):
    tint = ImageColor.getrgb(color)
    font = ImageFont.load_default()
    message = message.encode("latin-1","replace").decode("latin-1")
    with Image.open(ASSETS/(gif+".gif")) as src:
        art = [f.convert("L") for f in ImageSequence.Iterator(src)]
    strip = Image.new("L",(max(1,int(font.getlength(message))+2),16))
    ImageDraw.Draw(strip).text((0,0), message, font=font, fill=255)
    travel = max(0, strip.width-49)
    frames = []
    for n in range(max(8, (travel+2)//3+8)):
        mask = art[n%len(art)].copy()
        x = min(travel, max(0,n-3)*3)
        mask.paste(strip.crop((x,0,x+49,14)),(15,1))
        frames.append(Image.composite(Image.new("RGB",(64,16),tint),Image.new("RGB",(64,16)),mask))
    output = io.BytesIO()
    frames[0].save(output,format="GIF",save_all=True,append_images=frames[1:],loop=0,duration=180)
    return output.getvalue()


if __name__ == "__main__":
    generate()
