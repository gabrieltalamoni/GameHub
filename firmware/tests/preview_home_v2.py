"""Prévia 1280x800 executando as funções reais de PanelHomeV2.h.

Compila o harness de firmware/tests/test_panel_home_v2.cpp no host, troca o
Canvas por um gravador de chamadas e rasteriza com os bitmaps das fontes
LovyanGFX. Não é captura física: prova geometria, textos e cores do código.
"""
from pathlib import Path
import ast
import json
import re
import subprocess
import sys
from functools import lru_cache

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
LIB = Path(r"C:/Users/gabri/Documents/Arduino/libraries/LovyanGFX/src/lgfx")
OUT = ROOT / "firmware" / "tests" / "preview-2.4"
W, H = 1280, 800


class Font:
    def __init__(self, size):
        self.size = size
        self.rows = {}
        if size == 72:
            source = (LIB / "Fonts/Custom/DejaVu72.h").read_text(encoding="utf-8")
            bit_source = source.split("DejaVu72Bitmaps[] PROGMEM = {")[1].split("};")[0]
            self.data = bytes(int(x, 16) for x in re.findall(r"0x([a-f0-9]+)", bit_source))
            entries = re.findall(r"\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+)\s*\}",
                                 source.split("DejaVu72Glyphs[]")[1])
            self.rows = {chr(32 + i): tuple(map(int, r)) for i, r in enumerate(entries)}
            self.baseline = max(-r[5] for r in self.rows.values())
            self.height = self.baseline + max(r[2] + r[5] for r in self.rows.values())
        else:
            source = (LIB / "Fonts/IPA/lgfx_font_japan.c").read_text(encoding="utf-8")
            pattern = r"lgfx_font_japan_gothic_p_" + str(size) + r"\[\d+\]\s*=\s*((?:\"(?:\\.|[^\"\\])*\"\s*)+);"
            body = re.search(pattern, source).group(1)
            self.data = b"".join(ast.literal_eval("b" + token) for token in re.findall(r"\"(?:\\.|[^\"\\])*\"", body))
            f = self.data
            self.height = f[10]
            self.baseline = f[10] + (f[12] if f[12] < 128 else f[12] - 256)
            pos = 23
            while f[pos + 1]:
                self.rows[chr(f[pos])] = pos + 2
                pos += f[pos + 1]

    @lru_cache(None)
    def glyph(self, char):
        if self.size == 72:
            offset, w, h, adv, x, y = self.rows.get(char, self.rows[" "])
            mask = Image.new("L", (max(1, w), max(1, h)))
            if w * h:
                mask.putdata([255 if self.data[offset + i // 8] & (128 >> (i % 8)) else 0 for i in range(w * h)])
            return mask, adv, x, self.baseline + y, w
        f = self.data
        pos = self.rows.get(char)
        if pos is None:
            return Image.new("L", (1, 1)), f[9], 0, 0, 0
        bit = pos * 8

        def get(n, signed=False):
            nonlocal bit
            value = 0
            for i in range(n):
                value |= ((f[bit // 8] >> (bit % 8)) & 1) << i
                bit += 1
            return value - (1 << (n - 1)) if signed else value

        w = get(f[4]); h = get(f[5]); x = get(f[6], True); y = get(f[7], True); adv = get(f[8], True)
        pixels = []
        while len(pixels) < w * h:
            zero, one = get(f[2]), get(f[3])
            while True:
                pixels.extend([0] * zero); pixels.extend([255] * one)
                if not get(1):
                    break
        mask = Image.new("L", (max(1, w), max(1, h)))
        if w * h:
            mask.putdata(pixels[:w * h])
        return mask, adv, x, self.baseline - y - h, w

    def width(self, text, scale):
        values = [self.glyph(c) for c in text]
        if not values:
            return 0
        return sum(int(v[1] * scale) for v in values[:-1]) + int(max(values[-1][1], values[-1][2] + values[-1][4]) * scale)


FONTS = {str(size): Font(size) for size in (20, 28, 40, 72)}


def prepare():
    model = (ROOT / "firmware/Painel/Model.h").read_text(encoding="utf-8")
    model = "\n".join(line for line in model.splitlines()
                      if not line.startswith("#include <Arduino.h>") and not line.startswith('#include "board_hal.h"'))
    (ROOT / "firmware/tests/ModelForHost.h").write_text(model, encoding="utf-8")
    source = (ROOT / "firmware/tests/test_panel_home_v2.cpp").read_text(encoding="utf-8")
    source = source.replace("#include <iostream>", "#include <iostream>\n#include <iomanip>")
    begin = source.index("struct Canvas {")
    end = source.index("Canvas frame", begin)
    number_adv = [FONTS["72"].glyph(str(i))[1] for i in range(10)]
    canvas = r'''
static bool tracing=false;
template<class... A> void emit(const char* name,A... args){if(!tracing)return;std::cout<<"{\"op\":\""<<name<<"\",\"args\":[";int i=0;((std::cout<<(i++?",":"")<<args),...);std::cout<<"]}\n";}
static void emitText(const String& s,int x,int y,int font,float scale,uint32_t c,int width,int datum,float high=0){if(tracing)std::cout<<"{\"op\":\"text\",\"text\":"<<std::quoted(s.c_str())<<",\"scale_y\":"<<high<<",\"args\":["<<x<<","<<y<<","<<font<<","<<scale<<","<<c<<","<<width<<","<<datum<<"]}\n";}
struct Canvas {
 float scale=1,high=1;int font=72;uint32_t color=0;int datum=0;
 void setFont(const lgfx::IFont* f){font=f==F_S?20:f==F_M?28:f==F_L?40:72;}
 void setTextSize(float s){scale=high=s;} void setTextSize(float x,float y){scale=x;high=y;} void setTextColor(uint32_t c){color=c;} void setTextDatum(textdatum_t d){datum=d;}
 void drawString(const String& s,int x,int y){emitText(s,x,y,font,scale,color,0,datum,high);}
 template<class... A> void drawCircle(A... a){emit("circle",a...);} template<class... A> void fillCircle(A... a){emit("fillcircle",a...);}
 template<class... A> void fillRoundRect(A... a){emit("fillround",a...);} template<class... A> void drawRoundRect(A... a){emit("round",a...);}
 template<class... A> void drawWideLine(A... a){emit("line",a...);} template<class... A> void fillTriangle(A... a){emit("triangle",a...);}
 template<class... A> void fillRect(A... a){emit("rect",a...);} template<class... A> void drawFastHLine(A... a){emit("hline",a...);}
 template<class... A> void fillScreen(A... a){emit("screen",a...);}
 template<class... A> void drawFastVLine(A... a){emit("vline",a...);}
 int textWidth(const String& s){const int advances[]={ADVANCES};float value=0;for(const char* p=s.c_str();*p;++p)value+=(*p>='0'&&*p<='9')?advances[*p-'0']:*p==','?24:40;return int(value*scale);}
};
'''.replace("ADVANCES", ",".join(map(str, number_adv)))
    source = source[:begin] + canvas + source[end:]
    before = "void text(const String& s,int,int,const lgfx::IFont*,uint32_t,int=0,textdatum_t=top_left,float=1,float=1){labels.push_back(s);}"
    assert before in source
    source = source.replace(before, "void text(const String& s,int x,int y,const lgfx::IFont* f,uint32_t color,int width=0,textdatum_t datum=top_left,float scale=1,float stretch=1){labels.push_back(s);cv->setFont(f);emitText(s,x,y,cv->font,scale*stretch,color,width,datum,scale);}")
    cut = source.index(" renderMock();checkGeometry();")
    source = source[:cut] + r'''
 D.tvActiveInput=""; // Sem fonte HDMI confirmada; a prévia também não inventa a entrada.
 tracing=true;
 emit("rect",0,0,1280,800,G2_BG);renderMock();
 emit("page",1);buttons.clear();emit("rect",0,0,1280,800,G2_BG);tab=T_CASA_MENU;drawTopV2();drawCasaMenuV2();
 emit("page",2);buttons.clear();emit("rect",0,0,1280,800,G2_BG);tab=T_EQUIP_MENU;drawTopV2();drawEquipMenuV2();
 emit("page",3);buttons.clear();emit("rect",0,0,1280,800,G2_BG);tab=T_HOME;D.homeFresh=false;D.temps.clear();D.plugs.clear();D.tvConnected=false;D.pcOnline=false;D.pcMetricsFresh=false;D.energyTodayHasData=false;D.consoleApi=false;D.shutdownCanStart=false;drawTopV2();drawHomeV2();
 emit("page",4);buttons.clear();emit("rect",0,0,1280,800,G2_BG);tab=T_CAMERAS;drawTopV2();drawCameras();
 emit("page",5);buttons.clear();emit("rect",0,0,1280,800,G2_BG);tab=T_PANEL;drawTopV2();drawPanelControl();
 emit("page",6);buttons.clear();emit("rect",0,0,1280,800,G2_BG);drawIdleClock();
}
'''
    (ROOT / "firmware/tests/preview-2.4-trace.cpp").write_text(source, encoding="utf-8")


def compile_trace():
    cpp = ROOT / "firmware/tests/preview-2.4-trace.cpp"
    exe = ROOT / "firmware/tests/preview-2.4-trace.exe"
    attempts = [["python", "-m", "ziglang", "c++"], ["g++"], ["clang++"]]
    last = None
    for compiler in attempts:
        try:
            subprocess.run(compiler + ["--version"], capture_output=True, check=True)
        except Exception as error:
            last = error
            continue
        subprocess.run(compiler + ["-std=c++17", "-O1", "-I", str(ROOT / "firmware" / "Painel"),
                                   "-o", str(exe), str(cpp)], check=True)
        return exe
    raise SystemExit("Nenhum compilador C++ de host disponível: " + str(last))


def color(value):
    value = int(value)
    r = (value >> 16) & 255
    g = (value >> 8) & 255
    b = value & 255
    return ((r >> 3) * 255 // 31, (g >> 2) * 255 // 63, (b >> 3) * 255 // 31)


def render(trace):
    pages = []
    canvas = Image.new("RGB", (W, H))
    draw = ImageDraw.Draw(canvas)

    def box(x, y, w, h):
        return (x, y, x + w - 1, y + h - 1)

    for line in trace.read_text(encoding="utf-8-sig").splitlines():
        if not line.startswith("{"):
            continue
        entry = json.loads(line)
        op = entry["op"]
        a = entry["args"]
        if op == "page":
            pages.append(canvas)
            canvas = Image.new("RGB", (W, H))
            draw = ImageDraw.Draw(canvas)
            continue
        if op == "rect":
            x, y, w, h, c = a
            draw.rectangle(box(x, y, w, h), fill=color(c))
        elif op in ("fillround", "round"):
            x, y, w, h, r, c = a
            draw.rounded_rectangle(box(x, y, w, h), r, **({"fill": color(c)} if op == "fillround" else {"outline": color(c)}))
        elif op in ("circle", "fillcircle"):
            x, y, r, c = a
            draw.ellipse((x - r, y - r, x + r, y + r), **({"fill": color(c)} if op == "fillcircle" else {"outline": color(c)}))
        elif op == "line":
            x, y, X, Y, w, c = a
            draw.line((x, y, X, Y), fill=color(c), width=max(1, round(w)))
        elif op in ("hline", "vline"):
            x, y, n, c = a
            draw.line((x, y, x + n - 1 if op == "hline" else x, y + n - 1 if op == "vline" else y), fill=color(c))
        elif op == "triangle":
            x, y, X, Y, z, Z, c = a
            draw.polygon([(x, y), (X, Y), (z, Z)], fill=color(c))
        elif op == "text":
            x, y, font_id, scale, c, limit, datum = a
            font = FONTS[str(font_id)]
            text = entry["text"]
            high = entry.get("scale_y") or scale
            if limit and font.width(text, scale) > limit:
                while text and font.width(text + "...", scale) > limit:
                    text = text[:-1]
                text += "..."
            width = font.width(text, scale)
            if datum in (1, 4):
                x -= width
            elif datum in (2, 5):
                x -= width // 2
            if datum >= 3:
                y -= int(font.height * high) // 2
            for char in text:
                mask, advance, xoff, yoff, _ = font.glyph(char)
                resized = mask.resize((max(1, int(mask.width * scale)), max(1, int(mask.height * high))),
                                      Image.Resampling.NEAREST)
                canvas.paste(color(c), (round(x + int(xoff * scale)), round(y + int(yoff * high))), resized)
                x += int(advance * scale)
    pages.append(canvas)
    OUT.mkdir(parents=True, exist_ok=True)
    names = ["Inicio-1280x800", "Casa-menu-1280x800", "Equipamentos-menu-1280x800", "Inicio-sem-leituras-1280x800",
             "Cameras-1280x800", "Painel-1280x800", "Relogio-1280x800"]
    for page, name in zip(pages, names):
        page.save(OUT / (name + ".png"))
    print("Prévias de sete páginas renderizadas a partir do header real e das fontes nativas. Não são capturas físicas.")


if __name__ == "__main__":
    prepare()
    exe = compile_trace()
    trace = ROOT / "firmware/tests/preview-2.4-trace.jsonl"
    with trace.open("w", encoding="utf-8") as handle:
        subprocess.run([str(exe)], stdout=handle, check=True)
    render(trace)
