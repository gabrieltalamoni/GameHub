#!/usr/bin/env python3
"""Desenha a arte limpa da sala de jogos (vista de cima) e as camadas de luz.

Tudo é gerado por código, sem copiar a imagem de referência: enquadramento,
móveis e janelas seguem as âncoras de especificacao/layout-2.6.json. A base
não tem rótulos, textos, estados nem luzes acesas. As camadas A8 são máscaras
de intensidade que o firmware colore e soma conforme o estado real.

Uso:
  python firmware/tools/gerar_sala_26.py --out <pasta-nova>
Gera PNGs + assets-2.6.json na pasta indicada (que não pode existir).
Depois: python firmware/tools/preparar_assets.py --spec <pasta>/assets-2.6.json
        --source-dir <pasta> --out-dir <pacote-novo>
"""
import argparse
import json
import random
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

W, H = 777, 452
SS = 3


def S(v):
    return int(round(v * SS))


def box(x0, y0, x1, y1):
    return (S(x0), S(y0), S(x1), S(y1))


class Room:
    def __init__(self):
        self.img = Image.new("RGB", (W * SS, H * SS), (27, 29, 31))
        self.d = ImageDraw.Draw(self.img)
        self.shadow = Image.new("L", (W * SS, H * SS), 0)
        self.sd = ImageDraw.Draw(self.shadow)

    def rect(self, x0, y0, x1, y1, fill, r=0, outline=None, width=1, shadow=0):
        if shadow:
            self.sd.rounded_rectangle(box(x0 + 3, y0 + 5, x1 + 3, y1 + 5), radius=S(r + 2), fill=shadow)
        self.d.rounded_rectangle(box(x0, y0, x1, y1), radius=S(r), fill=fill,
                                 outline=outline, width=S(width) if outline else 0)

    def ellipse(self, x0, y0, x1, y1, fill, outline=None, width=1):
        self.d.ellipse(box(x0, y0, x1, y1), fill=fill, outline=outline, width=S(width) if outline else 0)

    def line(self, pts, fill, width=1):
        self.d.line([(S(x), S(y)) for x, y in pts], fill=fill, width=max(1, S(width)))


def floor(room):
    rnd = random.Random(26)
    # Piso de concreto em placas, com ruído leve e juntas.
    room.rect(14, 14, 763, 438, (58, 60, 62))
    noise = Image.new("L", (W // 3 + 1, H // 3 + 1))
    noise.putdata([rnd.randint(0, 255) for _ in range(noise.width * noise.height)])
    noise = noise.resize((W * SS, H * SS), Image.BICUBIC).filter(ImageFilter.GaussianBlur(S(2)))
    tone = Image.new("RGB", room.img.size, (70, 72, 74))
    mask = Image.new("L", room.img.size, 0)
    ImageDraw.Draw(mask).rectangle(box(14, 14, 763, 438), fill=255)
    room.img.paste(Image.composite(tone, room.img, noise.point(lambda v: int(v * 0.35))), (0, 0), mask)
    room.d = ImageDraw.Draw(room.img)
    for x in range(14 + 92, 763, 92):
        room.line([(x, 14), (x, 438)], (50, 52, 54), 1)
    for y in range(14 + 92, 438, 92):
        room.line([(14, y), (763, y)], (50, 52, 54), 1)


def walls(room):
    # Paredes com espessura e rodapé claro, vistas de cima.
    for (x0, y0, x1, y1) in ((0, 0, 777, 14), (0, 438, 777, 452), (0, 0, 14, 452), (763, 0, 777, 452)):
        room.rect(x0, y0, x1, y1, (36, 38, 40))
    room.rect(14, 14, 763, 438, None, outline=(84, 86, 88), width=1.4)


def controllers_shelf(room):
    room.rect(18, 36, 56, 206, (34, 35, 37), r=2, outline=(52, 54, 56), shadow=110)
    colors = [(226, 228, 232), (128, 92, 190)]
    for i in range(4):
        y = 46 + i * 39
        for j, c in enumerate(colors):
            x = 23 + j * 16
            room.ellipse(x, y + 4, x + 7, y + 17, c)
            room.ellipse(x + 6, y + 4, x + 13, y + 17, c)
            room.rect(x + 2, y, x + 11, y + 11, c, r=3)
            room.ellipse(x + 4, y + 4, x + 6, y + 6, (40, 40, 44))
            room.ellipse(x + 7, y + 4, x + 9, y + 6, (40, 40, 44))
    room.rect(18, 214, 50, 404, (30, 31, 33), r=2, outline=(50, 52, 54), shadow=110)
    for y in range(240, 404, 32):
        room.line([(20, y), (48, y)], (46, 48, 50), 1.2)


def desk(room):
    # Mesa ao longo da parede esquerda, com gabinete, três monitores e periféricos.
    room.rect(84, 96, 180, 404, (40, 41, 43), r=4, outline=(64, 66, 68), width=1, shadow=150)
    room.rect(70, 384, 150, 432, (44, 45, 47), r=3, outline=(62, 64, 66), shadow=130)
    room.rect(78, 392, 142, 424, (36, 37, 39), r=2)
    # Gabinete do PC com vidro e ventoinhas
    room.rect(98, 102, 172, 152, (16, 17, 18), r=3, outline=(80, 82, 86), width=1.2)
    for cx in (118, 146):
        room.ellipse(cx - 12, 115, cx + 12, 139, (24, 25, 27), outline=(70, 72, 76), width=1.2)
        room.ellipse(cx - 4, 123, cx + 4, 131, (48, 50, 54))
    # Monitores (vistos de cima: perfis finos voltados para a direita)
    for (y0, y1, x) in ((162, 222, 96), (228, 306, 92), (312, 370, 96)):
        room.rect(x, y0, x + 9, y1, (14, 15, 16), r=2, outline=(70, 72, 76), width=0.8)
        room.rect(x + 9, y0 + 3, x + 11, y1 - 3, (36, 44, 52))
        room.rect(x - 6, (y0 + y1) // 2 - 6, x, (y0 + y1) // 2 + 6, (28, 29, 31))
    # Mousepad e mouse, teclado, controle de transmissão
    room.rect(122, 160, 166, 210, (24, 25, 26), r=4)
    room.ellipse(144, 176, 154, 192, (60, 62, 66))
    room.rect(130, 232, 152, 308, (22, 23, 25), r=3, outline=(70, 72, 76), width=0.8)
    for r in range(5):
        for c in range(3):
            room.rect(133 + c * 6.5, 238 + r * 13.5, 137.5 + c * 6.5, 248 + r * 13.5, (48, 50, 54), r=1)
    room.rect(122, 356, 146, 384, (24, 25, 26), r=3)
    for r in range(3):
        for c in range(2):
            room.rect(126 + c * 10, 360 + r * 8, 133 + c * 10, 365 + r * 8, (60, 62, 66), r=1)
    # Cadeira
    room.ellipse(186, 222, 254, 290, None, outline=(30, 31, 33), width=3)
    room.rect(196, 226, 244, 286, (44, 45, 48), r=10, shadow=140)
    room.rect(240, 230, 262, 282, (36, 37, 40), r=8)
    room.rect(198, 220, 232, 228, (30, 31, 33), r=3)
    room.rect(198, 284, 232, 292, (30, 31, 33), r=3)
    room.rect(204, 236, 236, 276, (52, 54, 57), r=8)


def tv_stand(room):
    room.rect(268, 56, 520, 112, (32, 33, 35), r=3, outline=(58, 60, 62), shadow=150)
    room.rect(528, 56, 604, 116, (36, 37, 39), r=3, outline=(58, 60, 62), shadow=150)
    # TV fina, vista de cima, com o suporte de parede
    room.rect(320, 70, 506, 80, (12, 13, 14), r=2, outline=(86, 88, 92), width=0.8)
    room.rect(384, 64, 442, 70, (26, 27, 29))
    # Console em pé e controle branco
    room.rect(280, 64, 296, 104, (230, 232, 236), r=4)
    room.rect(285, 66, 291, 102, (24, 25, 27), r=2)
    room.ellipse(304, 90, 314, 104, (226, 228, 232))
    room.ellipse(314, 90, 324, 104, (226, 228, 232))
    room.rect(307, 86, 321, 100, (226, 228, 232), r=4)
    # Caixa de som e controle vermelho no móvel lateral
    room.ellipse(550, 70, 576, 96, (176, 178, 182), outline=(120, 122, 126), width=1)
    room.ellipse(558, 78, 568, 88, (140, 142, 146))
    room.ellipse(580, 96, 589, 108, (196, 46, 52))
    room.ellipse(588, 96, 597, 108, (196, 46, 52))
    room.rect(583, 92, 594, 104, (196, 46, 52), r=3)


def rug(room):
    rug_img = Image.new("RGB", room.img.size, (62, 63, 65))
    d = ImageDraw.Draw(rug_img)
    period, amp = 22, 9
    for y in range(162, 440, 18):
        pts = []
        for i, x in enumerate(range(252, 630, period // 2)):
            pts.append((S(x), S(y + (amp if i % 2 else 0))))
        d.line(pts, fill=(176, 178, 180), width=S(5), joint="curve")
    mask = Image.new("L", room.img.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle(box(258, 168, 618, 428), radius=S(2), fill=255)
    room.sd.rounded_rectangle(box(260, 172, 621, 432), radius=S(3), fill=70)
    room.img.paste(rug_img, (0, 0), mask)
    room.d = ImageDraw.Draw(room.img)
    room.rect(258, 168, 618, 428, None, outline=(150, 152, 154), width=1)


def sofa(room):
    room.rect(290, 298, 586, 422, (40, 41, 43), r=8, shadow=170)
    room.rect(290, 392, 586, 422, (34, 35, 37), r=7)        # encosto
    room.rect(290, 298, 320, 422, (36, 37, 39), r=7)        # braços
    room.rect(556, 298, 586, 422, (36, 37, 39), r=7)
    for x0, x1 in ((322, 437), (439, 554)):
        room.rect(x0, 302, x1, 390, (50, 51, 54), r=6)
        room.rect(x0 + 4, 306, x1 - 4, 330, (56, 57, 60), r=5)
    room.rect(324, 364, 356, 388, (44, 45, 48), r=5)        # almofadas
    room.rect(520, 364, 552, 388, (44, 45, 48), r=5)


def windows(room):
    for (y0, y1) in ((52, 162), (182, 292), (312, 424)):
        room.rect(660, y0, 726, y1, (20, 21, 22), r=2, outline=(92, 94, 98), width=1.6, shadow=120)
        room.rect(666, y0 + 6, 720, y1 - 6, (30, 31, 33), r=1)
        for x in range(670, 718, 5):
            room.line([(x, y0 + 8), (x, y1 - 8)], (54, 56, 58), 1.2)
        room.rect(726, y0 + 8, 744, y1 - 8, (40, 42, 44))     # vão da parede
        room.line([(744, y0 + 8), (744, y1 - 8)], (110, 112, 116), 1.4)


def vignette(room):
    v = Image.new("L", room.img.size, 0)
    d = ImageDraw.Draw(v)
    d.rectangle(box(40, 40, 737, 412), fill=255)
    v = v.filter(ImageFilter.GaussianBlur(S(60)))
    dark = Image.new("RGB", room.img.size, (0, 0, 0))
    room.img = Image.composite(room.img, Image.blend(room.img, dark, 0.35), v)
    room.d = ImageDraw.Draw(room.img)


def apply_shadow(room):
    sh = room.shadow.filter(ImageFilter.GaussianBlur(S(5)))
    dark = Image.new("RGB", room.img.size, (6, 7, 8))
    room.img = Image.composite(dark, room.img, sh.point(lambda v: int(v * 0.75)))
    room.d = ImageDraw.Draw(room.img)


def mask_from(draw_fn, blur, peak, core=None):
    m = Image.new("L", (W * SS, H * SS), 0)
    d = ImageDraw.Draw(m)
    draw_fn(d)
    m = m.filter(ImageFilter.GaussianBlur(S(blur)))
    if core is not None:
        c = Image.new("L", m.size, 0)
        core(ImageDraw.Draw(c))
        c = c.filter(ImageFilter.GaussianBlur(S(2)))
        m = ImageChops.lighter(m, c)
    m = m.resize((W, H), Image.LANCZOS)
    hi = max(1, m.getextrema()[1])
    return m.point(lambda v: min(255, int(v * peak / hi)))


def build(out):
    room = Room()
    floor(room)
    rug(room)
    walls(room)
    controllers_shelf(room)
    desk(room)
    tv_stand(room)
    windows(room)
    # Sombras primeiro sob os móveis, depois o sofá por cima do tapete.
    apply_shadow(room)
    room.shadow = Image.new("L", room.img.size, 0)
    room.sd = ImageDraw.Draw(room.shadow)
    sofa(room)
    apply_shadow(room)
    sofa(room)
    vignette(room)
    base = room.img.resize((W, H), Image.LANCZOS)

    layers = {
        # Fita atrás da mesa do PC: contorno da mesa e parede esquerda.
        "room_pc_light": mask_from(
            lambda d: (d.rounded_rectangle(box(80, 92, 184, 408), radius=S(6), outline=255, width=S(9)),
                       d.rectangle(box(60, 96, 84, 404), fill=200)), 16, 235,
            core=lambda d: d.rounded_rectangle(box(82, 94, 182, 406), radius=S(5), outline=200, width=S(2))),
        # Fita dos consoles: sob o rack da TV.
        "room_console_light": mask_from(
            lambda d: (d.rounded_rectangle(box(262, 52, 610, 120), radius=S(6), outline=255, width=S(10)),
                       d.rectangle(box(268, 112, 604, 132), fill=170)), 14, 225,
            core=lambda d: d.rounded_rectangle(box(266, 54, 606, 118), radius=S(4), outline=190, width=S(2))),
        # LED do teto: sanca em todo o perímetro e leve claridade geral.
        "room_ceiling_light": mask_from(
            lambda d: (d.rectangle(box(0, 0, 777, 452), fill=28),
                       d.rectangle(box(14, 14, 763, 438), outline=255, width=S(22))), 22, 215),
        # Luz da tela da TV diante dela.
        "room_tv_glow": mask_from(
            lambda d: d.ellipse(box(330, 70, 496, 190), fill=200), 24, 150,
            core=lambda d: d.rectangle(box(322, 78, 504, 81), fill=230)),
        # Telas do PC iluminando a mesa.
        "room_monitor_glow": mask_from(
            lambda d: (d.ellipse(box(100, 150, 210, 380), fill=190)), 18, 140,
            core=lambda d: [d.rectangle(box(x + 9, y0 + 3, x + 11, y1 - 3), fill=230)
                            for (y0, y1, x) in ((162, 222, 96), (228, 306, 92), (312, 370, 96))]),
    }

    out.mkdir(parents=True)
    base.save(out / "room_base.png")
    for name, m in layers.items():
        m.save(out / f"{name}.png")
    spec = {
        "schema_version": 1,
        "firmware_target": "2.6",
        "note": "Gerado por firmware/tools/gerar_sala_26.py. Arte limpa, sem rótulos nem estados.",
        "assets": [{"source": "room_base.png", "path": "room/room_base.rgb565", "format": "RGB565_LE",
                    "width": W, "height": H}] +
                  [{"source": f"{n}.png", "path": f"room/{n}.a8", "format": "A8", "width": W, "height": H}
                   for n in layers],
    }
    (out / "assets-2.6.json").write_text(json.dumps(spec, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    # Prévia com todas as luzes acesas (apenas para conferência humana).
    preview = base.copy().convert("RGB")
    for name, color in (("room_ceiling_light", (255, 214, 150)), ("room_console_light", (0, 207, 239)),
                        ("room_pc_light", (0, 207, 239)), ("room_tv_glow", (120, 170, 255)),
                        ("room_monitor_glow", (120, 190, 255))):
        tint = Image.new("RGB", (W, H), color)
        lit = ImageChops.multiply(tint, Image.merge("RGB", [layers[name]] * 3))
        preview = ImageChops.add(preview, lit)
    preview.save(out / "previa-luzes-acesas.png")
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args()
    if args.out.exists():
        raise SystemExit(f"Destino já existe; não sobrescrever: {args.out}")
    build(args.out)
    print(f"Arte e camadas geradas em {args.out}")


if __name__ == "__main__":
    main()
