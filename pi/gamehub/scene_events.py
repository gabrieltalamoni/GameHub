# GameHub (Raspberry Pi) - eventos que disparam cenas de exibição
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Detecção somente leitura a partir de sinais que o Pi já coleta para o
# /api/panel: "jogando agora" das plataformas, energia dos consoles e app
# aberto na TV do quarto. Nenhuma consulta nova a equipamento ou serviço
# externo, e nenhum comando é enviado: o evento só escolhe a apresentação
# (display_scenes.resolve), nunca aciona luz, TV, PC nem console.
#
# Limitação conhecida: a TV informa o app aberto, não se há reprodução em
# andamento. "Filme" significa TV ligada com app de vídeo em primeiro plano.

# Apps de vídeo da TCL (pacotes do protocolo Google TV; ver tv.APP_NAMES).
VIDEO_APPS = {
    "com.google.android.youtube.tv", "com.netflix.ninja",
    "com.amazon.amazonvideo.livingroom", "com.disney.disneyplus",
    "com.wbd.stream", "com.hbo.hbonow", "com.globo.globotv",
    "com.plexapp.android", "com.apple.atve.androidtv.appletv",
}
VIDEO_APP_NAMES = {"YouTube", "Netflix", "Prime Video", "Disney+", "Max",
                   "Globoplay", "Plex", "Apple TV"}

# Histerese: o sinal precisa ficar estável para entrar e sumir por um tempo
# maior para sair. Sem isso, uma oscilação de presença/energia trocaria a
# cena da Guition a cada consulta do painel.
ENTER_SECONDS = 20
EXIT_SECONDS = 90


def detect(signals):
    """Evento bruto ("jogar", "filme" ou None) a partir dos sinais atuais.

    signals: {"playing": bool, "console_on": bool,
              "tv_on": bool, "tv_app": pacote, "tv_app_name": nome}
    Jogar vence filme quando os dois sinais coexistem (console ligado com a
    TV num app de vídeo continua sendo sessão de jogo).
    """
    if signals.get("playing") or signals.get("console_on"):
        return "jogar"
    if signals.get("tv_on") and (signals.get("tv_app") in VIDEO_APPS
                                 or signals.get("tv_app_name") in VIDEO_APP_NAMES):
        return "filme"
    return None


class EventTracker:
    """Confirma o evento bruto com histerese de entrada e de saída.

    update() é chamado a cada /api/panel (a Guition consulta a cada poucos
    segundos); o relógio é injetado para o teste de host não dormir.
    """

    def __init__(self, enter_seconds=ENTER_SECONDS, exit_seconds=EXIT_SECONDS):
        self.enter_seconds = enter_seconds
        self.exit_seconds = exit_seconds
        self.current = None        # evento confirmado
        self._candidate = None     # evento bruto aguardando estabilidade
        self._candidate_since = None
        self._absent_since = None  # desde quando o sinal confirmado sumiu

    def update(self, raw, now):
        if raw == self.current:
            self._candidate = self._candidate_since = self._absent_since = None
            return self.current
        if raw is None:
            self._candidate = self._candidate_since = None
            if self.current is None:
                return None
            if self._absent_since is None:
                self._absent_since = now
            elif now - self._absent_since >= self.exit_seconds:
                self.current = None
                self._absent_since = None
            return self.current
        # Evento bruto diferente do confirmado: precisa estabilizar para
        # entrar, mantendo o confirmado (se houver) até lá.
        self._absent_since = None
        if self._candidate != raw:
            self._candidate = raw
            self._candidate_since = now
        elif now - self._candidate_since >= self.enter_seconds:
            self.current = raw
            self._candidate = self._candidate_since = None
        return self.current
