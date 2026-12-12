# GameHub para Windows - janela, ícone perto do relógio, avisos e atalhos
# SPDX-License-Identifier: GPL-3.0-or-later

import ctypes
import logging
import os
import socket
import subprocess
import sys
import time
from ctypes import wintypes
from . import telemetry
from .temperature_view import populate_history
from .monitors import MonitorController

from PySide6.QtCore import (QAbstractNativeEventFilter, QObject, QRunnable, QSettings, Qt, QThread,
                            QThreadPool, QTimer, QUrl, Signal)
from PySide6.QtGui import QAction, QColor, QFont, QIcon, QLinearGradient, QPainter, QPixmap
from PySide6.QtNetwork import QLocalServer, QLocalSocket, QNetworkAccessManager, QNetworkRequest
from PySide6.QtWidgets import (QApplication, QCheckBox, QFrame, QGridLayout, QHBoxLayout, QLabel, QLineEdit,
                               QListWidget, QListWidgetItem, QMainWindow, QMenu, QMessageBox, QProgressBar,
                               QPushButton, QScrollArea, QSizePolicy, QSlider, QStackedWidget, QSystemTrayIcon, QLayout,
                               QVBoxLayout, QWidget)

try:
    from .api import Api, command_token
except ImportError:                      # rodando como script solto
    from api import Api, command_token

try:
    from . import partylight
except ImportError:                      # rodando como script solto
    import partylight

APP = "GameHub"
LOG_DIR = os.path.join(os.environ.get("LOCALAPPDATA", os.path.expanduser("~")), APP)
os.makedirs(LOG_DIR, exist_ok=True)
logging.basicConfig(filename=os.path.join(LOG_DIR, "gamehub.log"), level=logging.INFO,
                    format="%(asctime)s %(message)s", encoding="utf-8")
log = logging.getLogger(APP)
NAMES = {"steam": "Steam", "ra": "RetroAchievements", "xbox": "Xbox", "psn": "PlayStation",
         "sw1": "Switch 1", "sw2": "Switch 2", "mister": "MiSTer FPGA"}
PF_COLOR = {"steam": "#66c0f4", "ra": "#f5b400", "xbox": "#3fbf5f", "psn": "#3d8bff",
            "sw1": "#ff2d3d", "sw2": "#ff6b8a", "mister": "#b98cff"}
SCENES = [("jogar", "🎮", "Jogar"), ("filme", "🎬", "Filme"), ("noite", "🌙", "Noite"),
          ("acesas", "☀️", "Tudo aceso"), ("apagar", "⏻", "Apagar tudo")]
PRESETS = [("casa", "🏠", "Casa"), ("padrao", "✨", "Padrão"), ("painel", "🧩", "Painel"),
           ("jogo", "🎮", "Modo jogo"), ("vitrine", "🖼️", "Vitrine"), ("relogio", "🕒", "Relógio")]
COLOR_NAMES = {"teal": "Teal", "indigo": "Índigo", "quente": "Branco quente", "magenta": "Magenta",
               "ambar": "Âmbar", "roxo": "Roxo"}
EV_ICON = {"window": "🪟", "gate": "🚪", "motion": "🚶"}

STYLE = """
* { font-family: 'Segoe UI', 'Segoe UI Emoji'; font-size: 10.5pt; color: #eceff4; }
QMainWindow, #root { background: #05070d; }
#nav { background: #c90427; border: 0; padding: 10px 6px; outline: 0; }
#nav::item { padding: 10px 14px; border-radius: 2px; color: white; font-weight: 800; font-style: italic; margin: 2px 0; }
#nav::item:selected { background: #f5f7fa; color: #b00322; }
#nav::item:hover:!selected { background: #99021d; }
QScrollArea, #page { background: transparent; border: 0; }
.card, QFrame[card="1"] { background: #141922; border: 1px solid #2b3444; border-radius: 5px; }
QLabel[h="1"] { font-size: 20pt; font-weight: 800; font-style: italic; }
QLabel[label="1"] { color: #afb9c9; font-size: 8.5pt; font-weight: 600; letter-spacing: 1.5px; }
QLabel[dim="1"] { color: #afb9c9; }
QLabel[big="1"] { font-size: 24pt; font-weight: 500; }
QPushButton { background: #222b39; border: 1px solid #364151; border-radius: 5px; padding: 9px 14px; }
QPushButton:hover { background: #222b47; }
QPushButton:pressed { background: #2a3456; }
QPushButton[on="1"] { border: 2px solid #d90429; background: #461523; }
QPushButton#allon { background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #ffcf7a, stop:1 #ff9a3c); color: #2a1600; font-weight: 700; border: 0; padding: 14px; }
QPushButton#alloff { font-weight: 700; padding: 14px; }
QLineEdit { background: #05070d; border: 1px solid #2a3350; border-radius: 8px; padding: 8px; }
QSlider::groove:horizontal { height: 6px; background: #2b3444; border-radius: 3px; }
QSlider::sub-page:horizontal { background: #ffb45a; border-radius: 3px; }
QSlider::handle:horizontal { background: #ffffff; width: 16px; margin: -6px 0; border-radius: 8px; }
QProgressBar { background: #2b3444; border: 0; border-radius: 4px; height: 8px; text-align: center; }
QProgressBar::chunk { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #ffb347, stop:1 #ffd36b); border-radius: 4px; }
QCheckBox::indicator { width: 18px; height: 18px; }
QMenu { background: #141922; border: 1px solid #364151; padding: 6px; }
QMenu::item { padding: 7px 22px; border-radius: 6px; }
QMenu::item:selected { background: #222b47; }
QMenu::item:disabled { color: #ffd36b; }
QToolTip { background: #141922; color: #eceff4; border: 1px solid #364151; }
"""


def ago(t):
    if not t:
        return ""
    d = time.time() - t
    if d < 90:
        return "agora"
    if d < 3600:
        return f"há {int(d // 60)} min"
    if d < 86400:
        return f"há {int(d // 3600)} h"
    if d < 172800:
        return "ontem"
    return f"há {int(d // 86400)} dias"


def hhmm(t):
    return time.strftime("%H:%M", time.localtime(t)) if t else ""


def num(v, dec=1):
    return f"{v:.{dec}f}".replace(".", ",")


def make_icon():
    """Ícone desenhado na hora: quadradinho com o degradê do GameHub."""
    pm = QPixmap(64, 64)
    pm.fill(Qt.transparent)
    p = QPainter(pm)
    p.setRenderHint(QPainter.Antialiasing)
    g = QLinearGradient(0, 0, 64, 64)
    for i, c in enumerate(("#66c0f4", "#3d8bff", "#b98cff", "#ff2d3d", "#f5b400")):
        g.setColorAt(i / 4, QColor(c))
    p.setBrush(g)
    p.setPen(Qt.NoPen)
    p.drawRoundedRect(4, 4, 56, 56, 14, 14)
    p.setPen(QColor("#ffffff"))
    f = QFont("Segoe UI", 26, QFont.Bold)
    p.setFont(f)
    p.drawText(pm.rect(), Qt.AlignCenter, "G")
    p.end()
    return QIcon(pm)


# ---------------------------------------------------------------------------
#  Trabalho em segundo plano (a janela nunca trava esperando o Pi)
# ---------------------------------------------------------------------------

NO_WINDOW = 0x08000000      # roda comandos do Windows sem piscar janela preta


def pc_identity(pi_host):
    """Nome, IP e endereço da placa de rede que o PC usa para falar com o Pi."""
    ip = ""
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect((pi_host, 8080))
        ip = s.getsockname()[0]
        s.close()
    except OSError:
        pass
    mac = ""
    if ip:
        try:
            mac = subprocess.run(["powershell", "-NoProfile", "-Command",
                                  f"(Get-NetIPAddress -IPAddress {ip} | Get-NetAdapter).MacAddress"],
                                 capture_output=True, text=True, timeout=15, creationflags=NO_WINDOW).stdout.strip()
        except Exception as e:
            log.warning("não deu para ler o endereço da placa de rede: %s", e)
    return {"name": socket.gethostname(), "ip": ip, "mac": mac}


class Rgb:
    """LEDs do PC (placa-mãe, memórias...) pelo servidor do OpenRGB nesta máquina."""

    def __init__(self):
        self.client = None

    def apply(self, hexcolor):
        from openrgb import OpenRGBClient
        from openrgb.utils import RGBColor
        color = RGBColor(0, 0, 0) if hexcolor == "off" else RGBColor(*(int(hexcolor[i:i + 2], 16) for i in (0, 2, 4)))
        for attempt in range(2):
            try:
                if self.client is None:
                    self.client = OpenRGBClient("127.0.0.1", 6742, "GameHub")
                for d in self.client.devices:
                    # Passa o modo exato: pelo nome em minúsculas a biblioteca escolhia outro modo.
                    direct = next((m for m in d.modes if m.name.lower() == "direct"), None)
                    if direct and d.modes[d.active_mode].name != direct.name:
                        d.set_mode(direct)
                    d.set_color(color)
                log.info("LEDs do PC: %s", hexcolor)
                return
            except Exception as e:
                self.client = None
                if attempt:
                    log.warning("OpenRGB não respondeu (está aberto com o SDK Server ligado?): %s", e)


RGB = Rgb()


class Poller(QObject):
    data = Signal(dict)
    offline = Signal(str)
    pc_cmd = Signal(str)

    def __init__(self, api):
        super().__init__()
        self.api = api
        self.kick = False
        self.me = None
        self.monitors = MonitorController()

    def run(self):
        ok = False
        while True:
            try:
                if not self.api.host:
                    if not self.api.find(QSettings(APP, APP).value("host", "")):
                        raise OSError("Raspberry Pi não encontrado na rede")
                    log.info("conectado ao Pi em %s", self.api.host)
                if self.me is None or self.me.get("pi") != self.api.host:
                    self.me = {**pc_identity(self.api.host), "pi": self.api.host}
                    log.info("este PC: %s", self.me)
                r = self.api.post("/api/pc/hello", {**self.me, "metrics": telemetry.snapshot(), "monitors": self.monitors.status()}, timeout=10)
                for cmd in r.get("commands") or ([r["command"]] if r.get("command") else []):
                    if cmd.startswith("monitor:"):
                        import json
                        try:self.monitors.command(json.loads(cmd[8:]))
                        except Exception as e:
                            self.monitors.error=str(e)
                            log.warning("telas: %s", e)
                        continue
                    self.pc_cmd.emit(cmd)
                st = self.api.get("/api/state")
                li = self.api.get("/api/lights")
                try:
                    consoles = self.api.get("/api/consoles")
                except Exception:
                    consoles = {}
                self.data.emit({"state": st, "lights": li, "consoles": consoles})
                ok = True
            except Exception as e:
                if ok or not self.api.host:
                    log.warning("sem conexão: %s", e)
                ok = False
                self.api.host = ""
                self.offline.emit(str(e))
            for _ in range(10 if self.monitors.fast_poll() else 50):
                if self.kick:
                    break
                time.sleep(0.1)
            self.kick = False


class Job(QRunnable):
    def __init__(self, fn, done=None):
        super().__init__()
        self.fn, self.done = fn, done

    def run(self):
        try:
            self.fn()
        except Exception as e:
            log.warning("comando falhou: %s", e)
        if self.done:
            self.done()


# ---------------------------------------------------------------------------
#  Atalhos de teclado globais (funcionam com o app escondido)
# ---------------------------------------------------------------------------

MOD_ALT, MOD_CONTROL, MOD_NOREPEAT, WM_HOTKEY = 0x1, 0x2, 0x4000, 0x0312
HOTKEYS = [(1, "L", "Liga/apaga as fitas do setup"), (2, "J", "Cena Jogar"), (3, "F", "Cena Filme"),
           (4, "N", "Cena Noite"), (5, "G", "Abre o GameHub")]


class HotkeyFilter(QAbstractNativeEventFilter):
    def __init__(self, handler):
        super().__init__()
        self.handler = handler

    def nativeEventFilter(self, etype, message):
        if etype == b"windows_generic_MSG":
            msg = wintypes.MSG.from_address(int(message))
            if msg.message == WM_HOTKEY:
                self.handler(msg.wParam)
                return True, 0
        return False, 0


def register_hotkeys():
    ok = []
    for hid, key, _ in HOTKEYS:
        if ctypes.windll.user32.RegisterHotKey(None, hid, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, ord(key)):
            ok.append(key)
    return ok


# ---------------------------------------------------------------------------
#  Abrir junto com o Windows
# ---------------------------------------------------------------------------

RUN_KEY = r"Software\Microsoft\Windows\CurrentVersion\Run"


def autostart_cmd():
    exe = sys.executable if getattr(sys, "frozen", False) else f'"{sys.executable}" "{os.path.abspath(sys.argv[0])}"'
    return (f'"{exe}"' if getattr(sys, "frozen", False) else exe) + " --tray"


def set_autostart(on):
    import winreg
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY, 0, winreg.KEY_SET_VALUE) as k:
        if on:
            winreg.SetValueEx(k, APP, 0, winreg.REG_SZ, autostart_cmd())
        else:
            try:
                winreg.DeleteValue(k, APP)
            except FileNotFoundError:
                pass


def get_autostart():
    import winreg
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY) as k:
            winreg.QueryValueEx(k, APP)
            return True
    except OSError:
        return False


# ---------------------------------------------------------------------------
#  Peças de tela
# ---------------------------------------------------------------------------

def card(title=""):
    f = QFrame()
    f.setProperty("card", "1")
    lay = QVBoxLayout(f)
    lay.setContentsMargins(18, 14, 18, 16)
    lay.setSpacing(8)
    if title:
        lay.addWidget(lbl(title.upper(), label=True))
    return f, lay


def lbl(text="", **props):
    w = QLabel(text)
    for k, v in props.items():
        w.setProperty(k, "1" if v else "0")
    w.setWordWrap(props.get("wrap", True))
    w.setMinimumWidth(0)
    w.setTextFormat(Qt.RichText)
    return w


def clear(layout):
    while layout.count():
        it = layout.takeAt(0)
        if it.widget():
            it.widget().deleteLater()
        elif it.layout():
            clear(it.layout())


def page(title):
    w = QWidget()
    w.setObjectName("page")
    outer = QVBoxLayout(w)
    outer.setContentsMargins(24, 20, 24, 20)
    outer.setSpacing(14)
    outer.addWidget(lbl(title, h=True))
    sc = QScrollArea()
    sc.setWidgetResizable(True)
    sc.setFrameShape(QFrame.NoFrame)
    sc.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
    inner = QWidget()
    inner.setObjectName("page")
    body = QVBoxLayout(inner)
    body.setContentsMargins(0, 0, 6, 0)
    body.setSpacing(14)
    sc.setWidget(inner)
    outer.addWidget(sc)
    return w, body


class Pill(QPushButton):
    """Botão liga/desliga."""

    def __init__(self, on, cb):
        super().__init__("Ligada" if on else "Desligada")
        self.setCheckable(True)
        self.setChecked(bool(on))
        self.setFixedWidth(110)
        self.setStyleSheet("QPushButton{background:#2b3444;border-radius:14px;padding:6px}"
                           "QPushButton:checked{background:#2e9e66;color:white;font-weight:600}")
        self.clicked.connect(lambda: cb(self.isChecked()))


# ---------------------------------------------------------------------------
#  Janela principal
# ---------------------------------------------------------------------------

class Main(QMainWindow):
    monitors_done = Signal(dict)
    remote_done = Signal(dict)
    console_done = Signal(dict)

    def __init__(self, api, tray):
        super().__init__()
        self.api, self.tray = api, tray
        self.S, self.L = {}, {}
        self.shutdown_selected = set()
        self.temperature_sensor = ""
        self.temperature_drawn = None
        self.monitors_done.connect(self.monitors_finished)
        self.busy = False
        self.remote_busy = False
        self.remote_feedback = None
        self.remote_done.connect(self.remote_finished)
        self.net = QNetworkAccessManager(self)
        self.pix = {}
        self.setWindowTitle("GameHub")
        self.setWindowIcon(tray.icon())
        self.resize(1080, 720)
        root = QWidget()
        root.setObjectName("root")
        self.setCentralWidget(root)
        h = QHBoxLayout(root)
        h.setContentsMargins(0, 0, 0, 0)
        h.setSpacing(0)
        self.nav = QListWidget()
        self.nav.setObjectName("nav")
        self.nav.setFixedWidth(190)
        for t in ("CASA", "LUZES", "TV", "JOGOS", "AJUSTES"):
            QListWidgetItem(t, self.nav)
        QListWidgetItem("CONSOLES", self.nav)
        QListWidgetItem("CENAS", self.nav)
        QListWidgetItem("HISTÓRICO", self.nav)
        side = QVBoxLayout()
        side.setContentsMargins(0, 0, 0, 0)
        brand = lbl("<b style='font-size:16pt'><i>GAMEHUB</i></b>")
        brand.setContentsMargins(18, 16, 0, 6)
        self.status = lbl("Procurando o Pi...", dim=True, wrap=True)
        self.status.setContentsMargins(18, 0, 10, 14)
        sw = QWidget()
        sw.setObjectName("sidebar")
        sw.setStyleSheet("#sidebar {background:#c90427} #sidebar QLabel {color:white}")
        sv = QVBoxLayout(sw)
        sv.setContentsMargins(0, 0, 0, 0)
        sv.addWidget(brand)
        sv.addWidget(self.nav)
        sv.addWidget(self.status)
        sw.setFixedWidth(190)
        h.addWidget(sw)
        self.stack = QStackedWidget()
        h.addWidget(self.stack)
        self.pages = {}
        for key, title in (("casa", "Casa"), ("luzes", "Luzes"), ("tv", "TV"), ("jogos", "Jogos"), ("ajustes", "Ajustes")):
            w, body = page(title)
            self.stack.addWidget(w)
            self.pages[key] = body
        w, body = page("Consoles")
        self.stack.addWidget(w)
        self.pages["consoles"] = body
        w, body = page("Cenas e energia")
        self.stack.addWidget(w)
        self.pages["shutdown"] = body
        w, body = page("Histórico das temperaturas da casa")
        body.setSizeConstraint(QLayout.SetMinAndMaxSize)
        self.stack.addWidget(w)
        self.pages["temperatures"] = body
        QListWidgetItem("TELAS", self.nav)
        w, body = page("Telas do PC")
        body.setSizeConstraint(QLayout.SetMinAndMaxSize)
        self.stack.addWidget(w)
        self.pages["monitors"] = body
        self.console_data = {}
        self.console_busy = False
        self.login_busy = False
        self.console_feedback = ""
        self.console_done.connect(self.console_finished)
        self.nav.currentRowChanged.connect(self.stack.setCurrentIndex)
        self.nav.setCurrentRow(0)
        self.build_settings()

    # ---- comandos -----------------------------------------------------------

    def scene_with_stick(self, key):
        """Aplica a cena no Pi e, se ligado nas opções, no PartyLight Stick."""
        result = self.api.scene(key)
        if not QSettings(APP, APP).value("partylight", True, type=bool):
            return result
        try:
            import asyncio
            enviado = asyncio.run(partylight.apply_scene(key))
            log.info("PartyLight: %s", enviado)
        except Exception as e:
            log.warning("PartyLight: %s", e)
        return result

    def run(self, fn, refresh=True):
        self.status.setText("Enviando...")
        QThreadPool.globalInstance().start(Job(fn, self.kick if refresh else None))

    def kick(self):
        if hasattr(self, "poller"):
            self.poller.kick = True

    def remote_action(self, **patch):
        if self.remote_busy:
            return
        self.remote_busy = True
        self.remote_feedback = {"ok": True, "message": "Enviando..."}
        self.draw_luzes()

        def send():
            try:
                result = self.api.lights(**patch)
            except Exception as e:
                log.warning("controle de LED: %s", e)
                result = {"remote_result": {"ok": False, "message": "Não foi possível falar com o Pi. Tente novamente."}}
            self.remote_done.emit(result)

        QThreadPool.globalInstance().start(Job(send))

    def remote_finished(self, result):
        self.remote_busy = False
        if "remotes" in result:
            self.L["remotes"] = result["remotes"]
        remotes = result.get("remotes", {})
        self.remote_feedback = result.get("remote_result") or {
            "ok": bool(remotes.get("ok")),
            "message": remotes.get("err") or remotes.get("message") or
                       ("Controles atualizados." if remotes.get("ok") else "Não foi possível atualizar os controles.")}
        self.draw_luzes()
        self.kick()

    # ---- dados novos --------------------------------------------------------

    def update(self, d):
        self.S, self.L = d["state"], d["lights"]
        self.console_data = d.get("consoles", self.console_data)
        self.status.setText(f"Conectado ao Pi<br><span style='color:#5b6378'>{self.api.host}</span>")
        idx = self.stack.currentIndex()
        # Não redesenha a página enquanto a pessoa arrasta um controle deslizante.
        if not QApplication.mouseButtons():
            self.draw_casa()
            self.draw_luzes()
            self.draw_tv()
            self.draw_jogos()
            self.draw_shutdown()
            self.draw_temperatures()
            self.draw_monitors()
            if not isinstance(QApplication.focusWidget(), QLineEdit):
                self.draw_consoles()
        self.stack.setCurrentIndex(idx)

    def offline(self, err):
        self.status.setText(f"<span style='color:#ff8d8d'>Sem conexão com o Pi</span><br>"
                            f"<span style='color:#5b6378'>{err[:80]}</span>")

    # ---- imagens (capas), pela cópia reduzida que o Pi guarda ------------------

    def cover(self, url, size=56):
        w = QLabel()
        w.setFixedSize(size, size)
        w.setStyleSheet("background:#2b3444;border-radius:8px")
        if not url:
            return w
        u = self.api.img_url(url, 160)
        if u in self.pix:
            w.setPixmap(self.pix[u].scaled(size, size, Qt.KeepAspectRatioByExpanding, Qt.SmoothTransformation))
            return w
        rep = self.net.get(QNetworkRequest(QUrl(u)))

        def done():
            pm = QPixmap()
            if pm.loadFromData(rep.readAll()):
                self.pix[u] = pm
                try:
                    w.setPixmap(pm.scaled(size, size, Qt.KeepAspectRatioByExpanding, Qt.SmoothTransformation))
                except RuntimeError:
                    pass                     # a página foi redesenhada antes de a capa chegar
            rep.deleteLater()
        rep.finished.connect(done)
        return w

    # ---- Casa -----------------------------------------------------------------

    def draw_shutdown(self):
        body = self.pages["shutdown"]
        clear(body)
        current = self.S.get("shutdown")
        if not current:
            body.addWidget(lbl("Aguardando conexão com o Pi...", dim=True))
            return
        plan = current.get("plan", [])
        self.shutdown_selected.intersection_update(item["id"] for item in plan)
        frame, layout = card("Cenas · ligar e desligar")
        grid = QGridLayout()
        for i, group in enumerate(current.get("groups", [])):
            halves = QHBoxLayout()
            halves.setSpacing(2)
            activate = QPushButton("Ligar")
            activate.setObjectName("scene-on-" + group["id"])
            activate.setStyleSheet("background:#245bb5;border-radius:8px 0 0 8px;")
            activate.setEnabled(bool(group.get("can_on")) and not self.busy)
            activate.clicked.connect(lambda _=False, key=group["id"]: self.request_shutdown(scene=key, intent="on"))
            button = QPushButton("Desligar")
            button.setObjectName("scene-off-" + group["id"])
            button.setStyleSheet("background:#823b46;border-radius:0 8px 8px 0;")
            button.setEnabled(bool(group.get("can_start")) and not self.busy)
            button.clicked.connect(lambda _=False, key=group["id"]: self.request_shutdown(scene=key))
            names = " · ".join(item["name"] for item in plan if item["id"] in group["targets"])
            button.setToolTip(names)
            activate.setToolTip(names)
            halves.addWidget(activate)
            halves.addWidget(button)
            grid.addLayout(halves, (i // 2) * 2 + 1, i % 2)
            note = lbl(group["name"] + " · " + names, dim=True, wrap=True)
            note.setTextFormat(Qt.PlainText)
            grid.addWidget(note, (i // 2) * 2, i % 2)
        layout.addLayout(grid)
        layout.addWidget(lbl("Ligar pela rede: consoles em repouso/suspensão. Desligar: PS5 em repouso; Xbox conforme o modo de energia; PC completo em 60 s, com cancelamento.", dim=True, wrap=True))
        body.addWidget(frame)
        frame, layout = card("Escolher aparelhos")
        selected_button = QPushButton("Desligar selecionados")
        activate_selected = QPushButton("Ligar selecionados")
        def refresh_selection():
            chosen = [item for item in plan if item["id"] in self.shutdown_selected]
            selected_button.setEnabled(bool(chosen) and current.get("can_select", True) and not self.busy
                                       and all(item.get("can_start", True) for item in chosen))
            activate_selected.setEnabled(bool(chosen) and current.get("can_select", True) and not self.busy
                                         and all(item.get("can_on", False) for item in chosen))
        for item in plan:
            box = QCheckBox(item["name"] + " · " + item["mode"])
            box.setChecked(item["id"] in self.shutdown_selected)
            box.setEnabled(current.get("can_select", True) and (item.get("can_start", True) or item.get("can_on", False)) and not self.busy)
            def changed(checked, key=item["id"]):
                if checked:
                    self.shutdown_selected.add(key)
                else:
                    self.shutdown_selected.discard(key)
                refresh_selection()
            box.toggled.connect(changed)
            layout.addWidget(box)
            note = ("Aguarde " + str(item["retry_after"]) + " s antes de repetir.") if item.get("retry_after") else item.get("reason")
            if note:
                label = lbl(note, dim=True, wrap=True)
                label.setTextFormat(Qt.PlainText)
                layout.addWidget(label)
        selected_button.clicked.connect(lambda _=False: self.request_shutdown(targets=[item["id"] for item in plan if item["id"] in self.shutdown_selected]))
        activate_selected.clicked.connect(lambda _=False: self.request_shutdown(targets=[item["id"] for item in plan if item["id"] in self.shutdown_selected], intent="on"))
        refresh_selection()
        selected_row = QHBoxLayout()
        selected_row.addWidget(activate_selected)
        selected_row.addWidget(selected_button)
        layout.addLayout(selected_row)
        body.addWidget(frame)
        frame, layout = card()
        layout.addWidget(lbl("Apaga as luzes integradas e desliga a TV e o PC. O PS5 entra em repouso; o Xbox segue seu modo de energia.", wrap=True))
        layout.addWidget(lbl("O PC recebe o pedido por último e desliga em 60 segundos. Salve seu trabalho antes de confirmar.", dim=True, wrap=True))
        button = QPushButton("⏻ Desligar tudo")
        button.setObjectName("alloff")
        button.setEnabled(bool(current.get("can_start")))
        button.clicked.connect(lambda _=False: self.request_shutdown())
        layout.addWidget(button)
        job = current.get("job") or {}
        if job.get("message"):
            layout.addWidget(lbl(job["message"], wrap=True))
        if job.get("can_cancel_pc"):
            cancel = QPushButton("Cancelar desligamento do PC")
            cancel.clicked.connect(lambda: self.run(lambda: self.api.post("/api/shutdown/cancel-pc", {"job_id": job["job_id"]}, timeout=10)))
            layout.addWidget(cancel)
        body.addWidget(frame)
        labels = {"pending": "Aguardando", "running": "Em andamento", "sent": "Enviado", "done": "Confirmado", "scheduled": "Agendado", "canceled": "Cancelado", "failed": "Pendente"}
        frame, layout = card("Resultado por aparelho" if job else "Aparelhos incluídos")
        for item in job.get("steps", current.get("plan", [])):
            name = lbl(item["name"] + " · " + item["mode"], wrap=True)
            name.setTextFormat(Qt.PlainText)
            layout.addWidget(name)
            note = (labels.get(item.get("state"), "") + ": " + item.get("message", "")) if item.get("state") else item.get("reason") or "Pronto"
            label = lbl(note, dim=True, wrap=True)
            label.setTextFormat(Qt.PlainText)
            layout.addWidget(label)
        body.addWidget(frame)
        frame, layout = card("Fora deste botão")
        for note in current.get("excluded", []):
            layout.addWidget(lbl(note, dim=True, wrap=True))
        body.addWidget(frame)
        body.addStretch()

    def draw_monitors(self):
        body=self.pages["monitors"]
        clear(body)
        data=(self.S.get("pc") or {}).get("monitors") or {}
        change=data.get("change") or {}
        body.addWidget(lbl("Escolha uma combinação. Sem confirmar em 30 s, o Windows volta à anterior.",dim=True,wrap=True))
        grid=QGridLayout()
        for i,preset in enumerate(data.get("presets",[])):
            button=QPushButton(preset["name"]+(" · atual" if preset.get("active") else ""))
            button.setEnabled(bool(preset.get("can_apply")))
            button.clicked.connect(lambda _=False,identity=preset["id"]:self.monitors_action(action="apply",preset_id=identity))
            grid.addWidget(button,i//2,i%2)
        body.addLayout(grid)
        note=lbl(data.get("message") or change.get("message") or ("Escolha um preset para trocar as telas." if data.get("ready") else "Aguardando conexão com o aplicativo Windows."),dim=True,wrap=True)
        note.setTextFormat(Qt.PlainText);body.addWidget(note)
        remaining=data.get("remaining_seconds",change.get("expires_at",0)-time.time())
        if data.get("ready") and change.get("state")=="preview" and remaining>0:
            row=QHBoxLayout()
            for action,title in [("confirm","Manter esta combinação"),("revert","Voltar à anterior")]:
                button=QPushButton(title)
                button.clicked.connect(lambda _=False,a=action,identity=change["id"]:self.monitors_action(action=a,change_id=identity))
                row.addWidget(button)
            body.addLayout(row)
        body.addStretch()

    def monitors_action(self,**data):
        if self.busy:return
        self.busy=True
        def work():
            try:result=self.api.post("/api/pc/monitors",data,timeout=10)
            except Exception as e:
                response=getattr(e,"response",None)
                try:result=response.json() if response is not None else {}
                except Exception:result={}
                result={"ok":False,"message":result.get("message") or "Falha na conexão com o Pi."}
            self.monitors_done.emit(result)
        QThreadPool.globalInstance().start(Job(work))

    def monitors_finished(self,result):
        self.busy=False
        if not result.get("ok"):QMessageBox.warning(self,"Telas do PC",result.get("message","Não foi possível enviar."))
        self.kick()

    def draw_temperatures(self, force=False):
        data = self.S.get("temperature_history") or {"sensors": []}
        if not force and data == self.temperature_drawn:
            return
        self.temperature_drawn = data
        body = self.pages["temperatures"]
        scroll = self.stack.widget(7).findChild(QScrollArea).verticalScrollBar()
        position = scroll.value()
        clear(body)
        def selected(identity):
            self.temperature_sensor = identity
            self.draw_temperatures(True)
        self.temperature_sensor = populate_history(body, data, self.temperature_sensor, selected)
        body.addStretch()

        QTimer.singleShot(0, lambda: scroll.setValue(position))

    def request_shutdown(self, targets=None, scene=None, intent="off"):
        if self.busy:
            return
        state = self.S.get("shutdown") or {}
        payload, name = {"confirmed": True}, "Desligar tudo"
        if scene is not None:
            group = next((g for g in state.get("groups", []) if g["id"] == scene), None)
            if not group:
                return
            targets, name = group["targets"], group["name"]
            payload["scene"] = scene
        elif targets is not None:
            if not targets:
                return
            payload["targets"], name = targets, "Aparelhos selecionados"
        if intent == "on":
            if targets is None:
                return
            payload["intent"] = "on"
        rows = [item for item in state.get("plan", []) if targets is None or item["id"] in targets]
        name = ("Ligar · " if intent == "on" else "Desligar · ") + name
        message = name + "?\n\n" + "\n".join(item["name"] + " · " + (item.get("on_mode", "Ligar") if intent == "on" else item["mode"]) for item in rows)
        if intent == "off" and any(item["id"] == "pc" for item in rows):
            message += "\n\nO PC desligará em 60 segundos após receber o pedido. Salve seu trabalho."
        answer = QMessageBox.question(self, name, message, QMessageBox.Yes | QMessageBox.No, QMessageBox.No)
        if answer == QMessageBox.Yes:
            self.run(lambda: self.api.post("/api/shutdown/jobs", payload, timeout=10))

    def draw_casa(self):
        body = self.pages["casa"]
        clear(body)
        H, W, E = self.S.get("home", []), self.S.get("weather", {}), self.S.get("events", [])
        hardware = (self.S.get("pc") or {}).get("metrics") or {}
        frame, metric_layout = card("Monitor do PC")
        if hardware.get("available"):
            rows = QGridLayout()
            for i, (key, title, unit) in enumerate([("cpu_load", "CPU · uso", "%"), ("cpu_temp", "CPU · temperatura", "°C"),
                    ("gpu_load", "GPU · uso", "%"), ("gpu_temp", "GPU · temperatura", "°C"), ("ram_load", "RAM", "%")]):
                value = hardware.get(key)
                text = f"{value:g}{unit}" if value is not None else "Indisponível"
                rows.addWidget(lbl(title, dim=True), 0, i)
                rows.addWidget(lbl(text), 1, i)
            metric_layout.addLayout(rows)
            note = lbl(hardware.get("cpu_name", "") + " · " + hardware.get("gpu_name", ""), dim=True, wrap=True)
            note.setTextFormat(Qt.PlainText)
            metric_layout.addWidget(note)
        else:
            metric_layout.addWidget(lbl(hardware.get("message", "Aguardando os sensores do PC."), dim=True))
        body.addWidget(frame)
        grid = QGridLayout()
        grid.setSpacing(14)
        body.addLayout(grid)

        f, lay = card("Clima")
        if W.get("ok"):
            lay.addWidget(lbl(f"<span style='font-size:26pt'>{W['now']['icon']} {num(W['now']['temp'])}°</span>"
                              f"<br><span style='color:#afb9c9'>{W['now']['text']} · {W['city']}</span>"))
            days = QHBoxLayout()
            for i, dd in enumerate(W.get("days", [])[:3]):
                name = ("Hoje", "Amanhã")[i] if i < 2 else "Depois"
                days.addWidget(lbl(f"<span style='color:#afb9c9'>{name}</span><br>{dd['icon']} <b>{round(dd['max'])}°</b>"
                                   f" <span style='color:#afb9c9'>{round(dd['min'])}°</span>"
                                   + (f"<br><span style='color:#7fb8ff'>💧 {dd['rain']}%</span>" if dd.get("rain") else "")))
            lay.addLayout(days)
        for x in [x for x in H if x["kind"] == "temp"]:
            lay.addWidget(lbl(f"<span style='color:#afb9c9'>{x['name']}</span><br>"
                              f"<span style='font-size:20pt;color:#ffb45a'>{num(x['temp'])}°C</span>"
                              f"  <span style='color:#afb9c9'>💧 {x.get('hum', '')}%</span><br>"
                              f"<span style='color:#afb9c9'>↓ {num(x['min'])}° às {hhmm(x['min_at'])}   "
                              f"↑ {num(x['max'])}° às {hhmm(x['max_at'])}</span>"))
        lay.addStretch()
        grid.addWidget(f, 0, 0)

        f, lay = card("Janelas e portões")
        for x in [x for x in H if x["kind"] in ("window", "gate")]:
            alert = x["kind"] == "gate" and x["open"] and x.get("since") and time.time() - x["since"] > 600
            state = ("Aberta" if x["kind"] == "window" else "Aberto") if x["open"] else \
                    ("Fechada" if x["kind"] == "window" else "Fechado")
            color = "#ff8d8d" if alert else "#7fe3d0" if x["open"] else "#afb9c9"
            extra = ago(x.get("since")) if x["open"] else (f"última abertura {hhmm(x['last_open'])}" if x.get("last_open") else "")
            lay.addWidget(lbl(f"{EV_ICON.get(x['kind'], '')} <b>{x['name']}</b>  "
                              f"<span style='color:{color}'>{state}</span> <span style='color:#5b6378'>{extra}</span>"))
        lay.addStretch()
        grid.addWidget(f, 0, 1)

        f, lay = card("Escada e luzes")
        for x in [x for x in H if x["kind"] == "motion"]:
            lay.addWidget(lbl(f"🚶 <b style='font-size:15pt'>{ago(x.get('last_seen')).capitalize() or 'Sem registro'}</b>"
                              f"<br><span style='color:#afb9c9'>{x['name']}: última pessoa às {hhmm(x.get('last_seen'))}"
                              f" · {len(x.get('today') or [])} hoje</span>"))
        on = self.S.get("lights_on", [])
        lay.addWidget(lbl("<br>" + ("<br>".join(f"<span style='color:rgb({l['rgb'] or '150,160,180'})'>●</span> {l['name']}"
                                               for l in on) or "<span style='color:#afb9c9'>Tudo apagado</span>")))
        lay.addStretch()
        grid.addWidget(f, 0, 2)

        plugs = [x for x in H if x["kind"] == "plug"]
        if plugs:
            f, lay = card("Energia")
            tot = sum(x["w"] for x in plugs if x["online"])
            kwh = sum(x.get("kwh", 0) for x in plugs)
            tar = self.S.get("tarifa") or 0
            lay.addWidget(lbl(f"<span style='font-size:22pt;color:#ffd36b'>{round(tot)} W</span> <span style='color:#afb9c9'>agora</span>"
                              f"    <span style='font-size:22pt;color:#ffd36b'>{num(kwh, 2)}</span> <span style='color:#afb9c9'>kWh hoje"
                              + (f" · R$ {num(kwh * tar, 2)}" if tar else "") + "</span>"))
            top = max([50] + [x["w"] for x in plugs])
            for x in plugs:
                row = QHBoxLayout()
                n = lbl(x["name"])
                n.setFixedWidth(170)
                row.addWidget(n)
                bar = QProgressBar()
                bar.setTextVisible(False)
                bar.setMaximum(1000)
                bar.setValue(int(x["w"] * 1000 / top))
                row.addWidget(bar)
                v = lbl(f"<b>{round(x['w'])} W</b>" if x["online"] else "<span style='color:#5b6378'>fora do ar</span>")
                v.setFixedWidth(90)
                v.setAlignment(Qt.AlignRight)
                row.addWidget(v)
                k = lbl(f"<span style='color:#afb9c9'>{num(x.get('kwh', 0), 2)} kWh</span>")
                k.setFixedWidth(80)
                k.setAlignment(Qt.AlignRight)
                row.addWidget(k)
                lay.addLayout(row)
            grid.addWidget(f, 1, 0, 1, 2)

        f, lay = card("Linha do tempo")
        for e in E[:8]:
            lay.addWidget(lbl(f"<span style='color:#afb9c9'>{hhmm(e['t'])}</span>  {EV_ICON.get(e['icon'], '•')} {e['text']}"))
        if not E:
            lay.addWidget(lbl("Nada nas últimas 24 h", dim=True))
        lay.addStretch()
        grid.addWidget(f, 1, 2)
        for c in range(3):
            grid.setColumnStretch(c, 1)
        body.addStretch()

    # ---- Luzes ----------------------------------------------------------------

    def draw_luzes(self):
        body = self.pages["luzes"]
        clear(body)
        st = self.L.get("state", {})
        row = QHBoxLayout()
        b = QPushButton("Ligar tudo")
        b.setObjectName("allon")
        b.clicked.connect(lambda: self.run(lambda: self.api.lights(dev="all", on=True)))
        row.addWidget(b)
        b = QPushButton("Apagar tudo")
        b.setObjectName("alloff")
        b.clicked.connect(lambda: self.run(lambda: self.api.lights(dev="all", on=False)))
        row.addWidget(b)
        body.addLayout(row)

        body.addWidget(lbl("CENAS", label=True))
        row = QHBoxLayout()
        for key, ico, name in SCENES:
            b = QPushButton(f"{ico}\n{name}")
            b.setMinimumHeight(64)
            b.clicked.connect(lambda _=False, k=key: self.run(lambda: self.scene_with_stick(k)))
            row.addWidget(b)
        body.addLayout(row)

        body.addWidget(lbl("FITAS DO SETUP", label=True))
        devices = [("cob", "Mesa · consoles", "COB branco quente"), ("ws", "Mesa · PC", "WS2811")]
        if st.get("ceiling", {}).get("configured"):
            devices.insert(1, ("ceiling", "LED do teto", "Branco"))
        for dev, name, sub in devices:
            d = st.get(dev, {})
            f, lay = card()
            top = QHBoxLayout()
            status = (f"Acesa · {d.get('bri', 0)}%" if d.get("on") else "Apagada") if d.get("ok") else \
                     f"<span style='color:#ff8d8d'>{d.get('err') or 'Conectando...'}</span>"
            top.addWidget(lbl(f"<b>{name}</b><br><span style='color:#afb9c9'>{sub} · {status}</span>"))
            top.addStretch()
            top.addWidget(Pill(d.get("on"), lambda on, dv=dev: self.run(lambda: self.api.lights(dev=dv, on=on))))
            lay.addLayout(top)
            s = QSlider(Qt.Horizontal)
            s.setRange(3, 100)
            s.setValue(d.get("bri") or 50)
            s.setEnabled(bool(d.get("ok")))
            s.sliderReleased.connect(lambda dv=dev, sl=s: self.run(lambda: self.api.lights(dev=dv, bri=sl.value(), on=True)))
            lay.addWidget(s)
            if dev == "ws":
                sw = QHBoxLayout()
                for cname, rgb in self.L.get("colors", {}).items():
                    c = QPushButton()
                    c.setFixedSize(34, 34)
                    c.setToolTip(COLOR_NAMES.get(cname, cname))
                    sel = list(rgb) == list(d.get("rgb", []))
                    c.setStyleSheet(f"background: rgb({rgb[0]},{rgb[1]},{rgb[2]}); border-radius: 17px;"
                                    f"border: {'3px solid white' if sel else '1px solid #333'};")
                    c.clicked.connect(lambda _=False, cn=cname: self.run(lambda: self.api.lights(dev="ws", color=cn, on=True)))
                    sw.addWidget(c)
                sw.addStretch()
                lay.addLayout(sw)
            body.addWidget(f)

        devs = [x for x in self.L.get("tuya", {}).get("devices", []) if x.get("kind") == "switch" and x.get("online")]
        if devs:
            body.addWidget(lbl("CASA (TUYA)", label=True))
            f, lay = card()
            for x in devs:
                # Interruptor de vários botões: uma linha por botão (com o nome escolhido no celular)
                for g in x.get("gangs") or [None]:
                    r = QHBoxLayout()
                    extra = f" · ⚡ {round(x['meter']['w'])} W" if x.get("meter") else ""
                    name = f"{g['name']} <span style='color:#5b6378'>· {x['name']}</span>" if g else x["name"]
                    r.addWidget(lbl(f"{name}<span style='color:#afb9c9'>{extra}</span>"))
                    r.addStretch()
                    if g:
                        r.addWidget(Pill(g["on"], lambda on, i=x["id"], c=g["code"]: self.run(lambda: self.api.lights(tuya=i, code=c, on=on))))
                    else:
                        r.addWidget(Pill(x.get("on"), lambda on, i=x["id"]: self.run(lambda: self.api.lights(tuya=i, on=on))))
                    lay.addLayout(r)
            body.addWidget(f)
        self.draw_remotes(body)
        body.addStretch()

    def draw_remotes(self, body):
        remotes = self.L.get("remotes")
        if remotes is None:
            return
        heading = QHBoxLayout()
        heading.addWidget(lbl("CONTROLES DE LED", label=True))
        heading.addStretch()
        refresh = QPushButton("Atualizar controles")
        refresh.setEnabled(bool(remotes.get("configured")) and not self.remote_busy)
        refresh.clicked.connect(lambda: self.remote_action(remote_refresh=True))
        heading.addWidget(refresh)
        body.addLayout(heading)

        feedback = self.remote_feedback or {"ok": not bool(remotes.get("err")),
                                            "message": remotes.get("err") or remotes.get("message", "")}
        if feedback.get("message"):
            message = lbl(str(feedback["message"]), wrap=True)
            message.setTextFormat(Qt.PlainText)
            message.setStyleSheet("color:#afb9c9" if feedback.get("ok") else "color:#ff8d8d")
            body.addWidget(message)
        # A falha da atualização automática também precisa aparecer após um envio anterior.
        if remotes.get("err") and remotes["err"] != feedback.get("message"):
            message = lbl(str(remotes["err"]), wrap=True)
            message.setTextFormat(Qt.PlainText)
            message.setStyleSheet("color:#ff8d8d")
            body.addWidget(message)
        if not remotes.get("configured"):
            body.addWidget(lbl("Configure a conta Tuya no site do celular para usar os controles.", dim=True, wrap=True))
            return
        devices = remotes.get("devices", [])
        if not devices and remotes.get("ok"):
            body.addWidget(lbl("Nenhum controle de LED disponível no hub.", dim=True, wrap=True))
        for remote in devices:
            f, lay = card()
            name = lbl(str(remote.get("name") or "Controle de LED"))
            name.setTextFormat(Qt.PlainText)
            lay.addWidget(name)
            if not remote.get("online"):
                lay.addWidget(lbl("Controle Universal fora do ar", dim=True))
            keys = remote.get("keys", [])
            if not keys:
                lay.addWidget(lbl("Nenhum botão disponível para este controle.", dim=True, wrap=True))
            grid = QGridLayout()
            grid.setSpacing(8)
            for i, key in enumerate(keys):
                button = QPushButton(str(key.get("name") or "Botão"))
                button.setEnabled(bool(remotes.get("ok")) and bool(remote.get("online")) and not self.remote_busy)
                command = {"hub_id": remote["hub_id"], "id": remote["id"], "key": key["id"]}
                button.clicked.connect(lambda _=False, c=command: self.remote_action(remote=c))
                grid.addWidget(button, i // 3, i % 3)
            lay.addLayout(grid)
            body.addWidget(f)
        if devices:
            body.addWidget(lbl("Cada toque envia um comando. O LED não informa o estado de volta ao GameHub.", dim=True, wrap=True))

    # ---- Consoles -------------------------------------------------------------

    def console_action(self, console, action, **extra):
        if self.console_busy:
            return
        if action == "sleep":
            answer = QMessageBox.question(self, "Confirmar", "Encerrar a sessão do console e colocá-lo em repouso/desligar?",
                                          QMessageBox.Yes | QMessageBox.No, QMessageBox.No)
            if answer != QMessageBox.Yes:
                return
        self.console_busy = True
        self.console_feedback = "Aguardando resposta..."
        self.draw_consoles()
        def work():
            try:
                result = self.api.post("/api/consoles", {"console": console, "action": action, **extra}, timeout=90)
            except Exception:
                result = {"ok": False, "message": "A conexão caiu. Confira o estado antes de repetir."}
            self.console_done.emit(result)
        QThreadPool.globalInstance().start(Job(work))

    def xbox_login(self):
        if self.login_busy:
            return
        from .xbox_login import connect
        self.login_busy = True
        self.console_feedback = "Conclua o login e a autorização no navegador."
        self.draw_consoles()
        connect(self.api.base, lambda result: self.console_done.emit({**result, "login_done": True}))

    def console_finished(self, result):
        if result.get("login_done"):
            self.login_busy = False
        else:
            self.console_busy = False
        if result.get("consoles"):
            self.console_data = result["consoles"]
        self.console_feedback = result.get("message", "")
        self.draw_consoles()
        self.kick()

    def draw_consoles(self):
        body = self.pages["consoles"]
        clear(body)
        feedback = lbl(self.console_feedback, wrap=True)
        feedback.setTextFormat(Qt.PlainText)
        body.addWidget(feedback)
        if not self.console_data:
            body.addWidget(lbl("Aguardando dados do Pi...", dim=True))
            body.addStretch()
            return
        powers = {"on": "Ligado", "off": "Desligado", "standby": "Em repouso", "unknown": "Estado desconhecido"}
        for key in ("ps5", "xbox"):
            data = self.console_data.get(key, {})
            f, lay = card(data.get("name", key.upper()))
            f, lay = card()
            name = lbl(data.get("name", key))
            name.setTextFormat(Qt.PlainText)
            lay.addWidget(name)
            lay.addWidget(lbl(powers.get(data.get("power"), "Estado desconhecido")))
            if data.get("err"):
                error = lbl(data["err"], wrap=True)
                error.setTextFormat(Qt.PlainText)
                error.setStyleSheet("color:#ff8d8d")
                lay.addWidget(error)
            row = QHBoxLayout()
            def button(text, action, enabled=True, console=key):
                b = QPushButton(text)
                b.setEnabled(enabled and not self.console_busy)
                b.clicked.connect(lambda _=False, c=console, a=action: self.console_action(c, a,
                    passcode=self.ps5_passcode.text() if c == "ps5" and hasattr(self, "ps5_passcode") else ""))
                row.addWidget(b)
            button("Atualizar", "refresh")
            if key == "ps5":
                button("Procurar", "discover")
            if data.get("can_wake"):
                button("Ligar", "wake")
            button("Repouso" if key == "ps5" else "Desligar", "sleep", data.get("can_sleep", False))
            lay.addLayout(row)
            if key == "ps5" and not data.get("paired") and data.get("configured"):
                lay.addWidget(lbl("No PS5: Sistema → Uso remoto → Vincular dispositivo. Use o código de 8 dígitos.", wrap=True))
                self.ps5_pin = QLineEdit()
                self.ps5_pin.setEchoMode(QLineEdit.Password)
                self.ps5_pin.setMaxLength(8)
                self.ps5_pin.setPlaceholderText("PIN temporário")
                lay.addWidget(self.ps5_pin)
                pair = QPushButton("Parear")
                pair.setEnabled(not self.console_busy)
                pair.clicked.connect(lambda: self.console_action("ps5", "pair", pin=self.ps5_pin.text()))
                lay.addWidget(pair)
            if key == "ps5" and data.get("paired"):
                self.ps5_passcode = QLineEdit()
                self.ps5_passcode.setEchoMode(QLineEdit.Password)
                self.ps5_passcode.setMaxLength(4)
                self.ps5_passcode.setPlaceholderText("Código de acesso do usuário, somente se exigido")
                lay.addWidget(self.ps5_passcode)
            if key == "xbox":
                login = QPushButton("Conectar conta Microsoft" if not data.get("authenticated") else "Reconectar conta")
                login.setEnabled(not self.login_busy)
                login.clicked.connect(self.xbox_login)
                lay.addWidget(login)
                for device in data.get("devices", []):
                    if len(data["devices"]) > 1:
                        select = QPushButton("Usar " + device["name"])
                        select.clicked.connect(lambda _=False, i=device["id"]: self.console_action("xbox", "select", id=i))
                        lay.addWidget(select)
                lay.addWidget(lbl("Ative Recursos remotos e Suspensão no console. O login é feito no site da Microsoft.", dim=True, wrap=True))
            body.addWidget(f)
        body.addStretch()

    # ---- TV -------------------------------------------------------------------

    def draw_tv(self):
        body = self.pages["tv"]
        clear(body)
        cur = (self.S.get("display") or {}).get("preset", "")
        body.addWidget(lbl("O QUE A TV MOSTRA", label=True))
        grid = QGridLayout()
        grid.setSpacing(10)
        for i, (key, ico, name) in enumerate(PRESETS):
            b = QPushButton(f"{ico}  {name}")
            b.setMinimumHeight(58)
            b.setProperty("on", "1" if key == cur else "0")
            b.clicked.connect(lambda _=False, k=key: self.run(lambda: self.api.preset(k)))
            grid.addWidget(b, i // 3, i % 3)
        body.addLayout(grid)
        body.addWidget(lbl("Os detalhes (telas do rodízio, horário do descanso) ficam no site do celular, aba 📺 TV.", dim=True, wrap=True))
        body.addStretch()

    # ---- Jogos ----------------------------------------------------------------

    def draw_jogos(self):
        body = self.pages["jogos"]
        clear(body)
        P = self.S.get("profiles", {})
        playing = [(pf, p) for pf, p in P.items() if p.get("ok") and p.get("now_playing")]
        body.addWidget(lbl("JOGANDO AGORA", label=True))
        if playing:
            for pf, p in playing:
                f, lay = card()
                r = QHBoxLayout()
                r.addWidget(self.cover(p.get("now_img"), 72))
                r.addWidget(lbl(f"<span style='color:{PF_COLOR.get(pf)}'>● {NAMES.get(pf, pf)}</span><br>"
                                f"<b style='font-size:15pt'>{p['now_playing']}</b><br>"
                                f"<span style='color:#afb9c9'>{p.get('presence') or ''}</span>", wrap=True), 1)
                lay.addLayout(r)
                body.addWidget(f)
        else:
            body.addWidget(lbl("Ninguém jogando agora.", dim=True))

        body.addWidget(lbl("JOGADOS RECENTEMENTE", label=True))
        f, lay = card()
        for g in self.S.get("games", [])[:12]:
            r = QHBoxLayout()
            r.addWidget(self.cover(g.get("img"), 48))
            mins = g.get("play_min") or 0
            hours = f" · {mins // 60} h" if mins >= 60 else (f" · {mins} min" if mins else "")
            r.addWidget(lbl(f"<b>{g['title']}</b><br><span style='color:{PF_COLOR.get(g['platform'])}'>{NAMES.get(g['platform'], '')}</span>"
                            f"<span style='color:#afb9c9'> · {ago(g.get('last_played'))}{hours}</span>"), 1)
            lay.addLayout(r)
        body.addWidget(f)
        body.addStretch()

    # ---- Ajustes ----------------------------------------------------------------

    def open_server_panel(self):
        from PySide6.QtCore import QUrl
        from PySide6.QtGui import QDesktopServices
        if self.api.host:
            QDesktopServices.openUrl(QUrl(self.api.base + "/#servidor"))
        else:
            QMessageBox.information(self, "Servidor", "Aguarde a conexão com o Pi ou confira o endereço em Ajustes.")

    def build_settings(self):
        body = self.pages["ajustes"]
        s = QSettings(APP, APP)
        f, lay = card("Raspberry Pi")
        lay.addWidget(lbl("Endereço do GameHub na rede (deixe vazio para procurar sozinho):", dim=True))
        r = QHBoxLayout()
        self.host = QLineEdit(s.value("host", ""))
        self.host.setPlaceholderText("gamehub.local ou 192.168.3.33")
        r.addWidget(self.host)
        b = QPushButton("Salvar")
        b.clicked.connect(self.save_host)
        r.addWidget(b)
        lay.addLayout(r)
        # Token de comando: guardado no QSettings deste PC, nunca exibido.
        # A variável de ambiente GAMEHUB_COMMAND_TOKEN, se existir, vence.
        lay.addWidget(lbl("Token de comando (só quando o Pi passar a exigir; o salvo nunca é exibido):", dim=True))
        r = QHBoxLayout()
        self.cmdtoken = QLineEdit()
        self.cmdtoken.setEchoMode(QLineEdit.Password)
        r.addWidget(self.cmdtoken)
        b = QPushButton("Salvar token")
        b.clicked.connect(self.save_cmdtoken)
        r.addWidget(b)
        b = QPushButton("Remover")
        b.clicked.connect(self.remove_cmdtoken)
        r.addWidget(b)
        lay.addLayout(r)
        self.cmdtoken_status = lbl("", dim=True, wrap=True)
        lay.addWidget(self.cmdtoken_status)
        self.draw_cmdtoken()
        server_button = QPushButton("Abrir painel do servidor")
        server_button.clicked.connect(self.open_server_panel)
        lay.addWidget(server_button)
        body.addWidget(f)

        from .pixel_controls import controls as pixel_controls
        body.addWidget(pixel_controls(self))

        f, lay = card("Windows")
        self.auto = QCheckBox("Abrir o GameHub junto com o Windows (fica perto do relógio)")
        self.auto.setChecked(get_autostart())
        self.auto.toggled.connect(set_autostart)
        lay.addWidget(self.auto)
        body.addWidget(f)

        f, lay = card("JBL PartyLight Stick")
        self.stick = QCheckBox("Aplicar as cenas também no PartyLight Stick (Bluetooth deste PC)")
        self.stick.setChecked(s.value("partylight", True, type=bool))
        self.stick.toggled.connect(lambda v: QSettings(APP, APP).setValue("partylight", v))
        lay.addWidget(self.stick)
        body.addWidget(f)

        f, lay = card("Avisos do Windows")
        self.notif = {}
        for key, text, default in (("n_ach", "Conquista nova", True), ("n_gate", "Portão aberto há mais de 10 minutos", True),
                                   ("n_night", "Movimento na escada de madrugada (0h às 6h)", True),
                                   ("n_play", "Alguém começou a jogar", False)):
            c = QCheckBox(text)
            c.setChecked(s.value(key, default, type=bool))
            c.toggled.connect(lambda v, k=key: QSettings(APP, APP).setValue(k, v))
            self.notif[key] = c
            lay.addWidget(c)
        body.addWidget(f)

        f, lay = card("Atalhos de teclado")
        for _, key, text in HOTKEYS:
            lay.addWidget(lbl(f"<b>Ctrl + Alt + {key}</b>  <span style='color:#afb9c9'>{text}</span>"))
        self.hk_note = lbl("", dim=True, wrap=True)
        lay.addWidget(self.hk_note)
        body.addWidget(f)
        body.addStretch()

    def save_host(self):
        QSettings(APP, APP).setValue("host", self.host.text().strip())
        self.api.host = ""
        self.kick()

    def draw_cmdtoken(self):
        saved = bool(QSettings(APP, APP).value("command_token", ""))
        self.cmdtoken.setPlaceholderText(
            "Token salvo neste PC (valor oculto)" if saved
            else "Cole o token para salvar neste PC")
        self.cmdtoken_status.setText(
            "Token salvo neste PC (valor oculto)." if saved
            else "Nenhum token salvo: os comandos vão sem token, como hoje.")

    def save_cmdtoken(self):
        value = self.cmdtoken.text().strip()
        if not value:
            self.cmdtoken_status.setText("Cole o token antes de salvar.")
            return
        QSettings(APP, APP).setValue("command_token", value)
        self.api.token = command_token(saved=value)   # ambiente continua vencendo
        self.cmdtoken.clear()
        self.draw_cmdtoken()

    def remove_cmdtoken(self):
        QSettings(APP, APP).remove("command_token")
        self.api.token = command_token(saved="")
        self.cmdtoken.clear()
        self.draw_cmdtoken()

    def want(self, key):
        return self.notif[key].isChecked()

    def closeEvent(self, e):
        # Fechar a janela só esconde: o GameHub continua perto do relógio.
        e.ignore()
        self.hide()
        s = QSettings(APP, APP)
        if not s.value("hid_once", False, type=bool):
            s.setValue("hid_once", True)
            self.tray.showMessage("GameHub continua aqui", "Ele fica perto do relógio. Clique no ícone para abrir.",
                                  self.tray.icon(), 6000)


# ---------------------------------------------------------------------------
#  Ícone perto do relógio + avisos
# ---------------------------------------------------------------------------

class App(QObject):
    def __init__(self, qapp, start_hidden):
        super().__init__()
        self.qapp = qapp
        self.api = Api(token=QSettings(APP, APP).value("command_token", ""))
        self.tray = QSystemTrayIcon(make_icon())
        self.tray.setToolTip("GameHub")
        self.win = Main(self.api, self.tray)
        self.seen, self.first = {}, True
        self.build_menu()
        self.tray.activated.connect(lambda r: self.show() if r in (QSystemTrayIcon.Trigger, QSystemTrayIcon.DoubleClick) else None)
        self.tray.show()

        self.poller = Poller(self.api)
        self.win.poller = self.poller
        self.thread = QThread()
        self.poller.moveToThread(self.thread)
        self.thread.started.connect(self.poller.run)
        self.poller.data.connect(self.on_data)
        self.poller.offline.connect(self.win.offline)
        self.poller.pc_cmd.connect(self.on_pc_command)
        self.thread.start()

        self.hk = HotkeyFilter(self.on_hotkey)
        qapp.installNativeEventFilter(self.hk)
        ok = register_hotkeys()
        missing = [k for _, k, _ in HOTKEYS if k not in ok]
        if missing:
            self.win.hk_note.setText("Estes atalhos já são usados por outro programa: " + ", ".join(f"Ctrl+Alt+{k}" for k in missing))
        s = QSettings(APP, APP)
        if not s.value("configured_autostart", False, type=bool):
            s.setValue("configured_autostart", True)       # 1ª vez: já liga o "abrir com o Windows"
            set_autostart(True)
            self.win.auto.setChecked(True)
        if not start_hidden:
            self.show()

    def show(self):
        self.win.showNormal()
        self.win.raise_()
        self.win.activateWindow()

    def build_menu(self):
        m = QMenu()
        self.power = QAction("⚡ —")
        self.power.setEnabled(False)
        m.addAction(self.power)
        m.addSeparator()
        m.addAction("Abrir o GameHub", self.show)
        m.addAction("💡 Ligar tudo", lambda: self.win.run(lambda: self.api.lights(dev="all", on=True)))
        m.addAction("⏻ Apagar tudo", lambda: self.win.run(lambda: self.api.lights(dev="all", on=False)))
        sc = m.addMenu("Cenas")
        for key, ico, name in SCENES:
            sc.addAction(f"{ico}  {name}", lambda k=key: self.win.run(lambda: self.win.scene_with_stick(k)))
        tv = m.addMenu("TV")
        for key, ico, name in PRESETS:
            tv.addAction(f"{ico}  {name}", lambda k=key: self.win.run(lambda: self.api.preset(k)))
        m.addSeparator()
        m.addAction("Sair", self.quit)
        self.menu = m
        self.tray.setContextMenu(m)

    def quit(self):
        for hid, _, _ in HOTKEYS:
            ctypes.windll.user32.UnregisterHotKey(None, hid)
        self.tray.hide()
        os._exit(0)

    def on_hotkey(self, hid):
        if hid == 1:
            st = self.win.L.get("state", {})
            any_on = any(st.get(d, {}).get("on") for d in ("cob", "ws"))
            self.win.run(lambda: self.api.lights(dev="all", on=not any_on))
        elif hid in (2, 3, 4):
            self.win.run(lambda: self.win.scene_with_stick({2: "jogar", 3: "filme", 4: "noite"}[hid]))
        elif hid == 5:
            self.show()

    def on_pc_command(self, cmd):
        """Comando vindo do celular/TV pelo Pi. Desligar e reiniciar usam o aviso do
        próprio Windows, com tempo para cancelar."""
        if cmd.startswith("rgb:"):
            QThreadPool.globalInstance().start(Job(lambda: RGB.apply(cmd[4:])))
            return
        log.info("comando para o PC: %s", cmd)
        msg = "Pedido pelo GameHub. Para cancelar, use o celular (PC > Cancelar) ou rode: shutdown /a"
        try:
            if cmd == "off":
                subprocess.run(["shutdown", "/s", "/t", "60", "/c", "Desligando em 60 s. " + msg], creationflags=NO_WINDOW)
            elif cmd == "restart":
                subprocess.run(["shutdown", "/r", "/t", "30", "/c", "Reiniciando em 30 s. " + msg], creationflags=NO_WINDOW)
            elif cmd == "cancel":
                subprocess.run(["shutdown", "/a"], creationflags=NO_WINDOW)
                self.say("💻 PC", "Desligamento cancelado.")
            elif cmd == "sleep":
                self.say("💻 PC", "Suspendendo...")
                QTimer.singleShot(3000, lambda: ctypes.windll.powrprof.SetSuspendState(0, 0, 0))
            elif cmd == "test":
                self.say("💻 Teste do GameHub", "O controle do PC pelo celular está funcionando.")
        except Exception as e:
            log.warning("comando do PC falhou: %s", e)

    def on_data(self, d):
        self.win.update(d)
        S = d["state"]
        plugs = [x for x in S.get("home", []) if x.get("kind") == "plug" and x.get("online")]
        w = round(sum(x["w"] for x in plugs))
        self.power.setText(f"⚡ {w} W agora" if plugs else "⚡ tomadas fora do ar")
        self.tray.setToolTip(f"GameHub · {w} W" if plugs else "GameHub")
        self.notify(S)

    def say(self, title, text):
        self.tray.showMessage(title, text, self.tray.icon(), 8000)

    def notify(self, S):
        """Avisos do Windows. Na primeira leitura só memoriza (não avisa o histórico)."""
        first, self.first = self.first, False
        seen = self.seen
        for pf in NAMES:
            mine = [a for a in S.get("achs", []) if a["platform"] == pf and a.get("unlocked")]
            if not mine:
                continue
            newest = max(a["unlocked"] for a in mine)
            old = seen.get("ach_" + pf)
            seen["ach_" + pf] = newest
            if not first and old and newest > old and self.win.want("n_ach"):
                a = max(mine, key=lambda a: a["unlocked"])
                self.say(f"🏆 Conquista · {NAMES[pf]}", f"{a['title']}\n{a.get('game', '')}")
        for x in S.get("home", []):
            if x.get("kind") == "gate" and x.get("open") and x.get("since") and time.time() - x["since"] > 600:
                k = f"gate_{x['id']}_{x['since']}"
                if k not in seen and not first and self.win.want("n_gate"):
                    self.say("🚪 Portão aberto", f"{x['name']} está aberto {ago(x['since'])}.")
                seen[k] = 1
            if x.get("kind") == "motion" and x.get("last_seen"):
                k = "motion_" + x["id"]
                h = time.localtime(x["last_seen"]).tm_hour
                if not first and seen.get(k) and x["last_seen"] > seen[k] and h < 6 and self.win.want("n_night"):
                    self.say("🚶 Movimento de madrugada", f"{x['name']} às {hhmm(x['last_seen'])}")
                seen[k] = x["last_seen"]
        for pf, p in S.get("profiles", {}).items():
            k, now = "play_" + pf, p.get("now_playing") or ""
            if not first and now and seen.get(k) != now and self.win.want("n_play"):
                self.say(f"🎮 {NAMES.get(pf, pf)}", f"Começou: {now}")
            seen[k] = now


def main():
    app = QApplication(sys.argv)
    app.setApplicationName(APP)
    app.setQuitOnLastWindowClosed(False)
    app.setStyleSheet(STYLE)
    # Só um GameHub aberto: o segundo apenas pede para o primeiro aparecer.
    sock = QLocalSocket()
    sock.connectToServer("GameHubWindows")
    if sock.waitForConnected(300):
        sock.write(b"show")
        sock.flush()
        sock.waitForBytesWritten(300)
        return 0
    QLocalServer.removeServer("GameHubWindows")
    server = QLocalServer()
    server.listen("GameHubWindows")
    gh = App(app, "--tray" in sys.argv)
    server.newConnection.connect(lambda: (server.nextPendingConnection(), gh.show()))
    return app.exec()


if __name__ == "__main__":
    sys.exit(main())
