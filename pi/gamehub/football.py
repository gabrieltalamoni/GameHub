# GameHub (Raspberry Pi) - Football Hub: ligas, classificação, notícias
# SPDX-License-Identifier: GPL-3.0-or-later
"""Football Hub: dados de futebol com fontes honestas e cache local.

Fontes (nesta ordem):
1. football-data.org v4 (licenciada, plano gratuito): exige token gratuito
   no cabeçalho X-Auth-Token, lido SOMENTE da variável de ambiente
   GAMEHUB_FOOTBALL_DATA_TOKEN (nunca do código nem de config versionada;
   o repositório é público). Limite do plano gratuito: 10 pedidos/min e
   placar atrasado em relação ao tempo real.
2. Sem token, fallback sem chave: TheSportsDB (chave pública gratuita
   "123"; Champions League l=4480 e Palmeiras por time id=134465 foram
   verificados em 13/12/2026 — próximo jogo do Palmeiras já era do
   Paulista e o último, da Copa Intercontinental; dados colaborativos,
   truncados no plano gratuito e sem ao vivo). A tabela da Champions
   não veio da TheSportsDB na verificação: fica indisponível honesta
   sem token, sem inventar dado.
3. Ao vivo: a única fonte em tempo real conhecida é o scoreboard não
   oficial da ESPN, cujos termos proíbem automatizar. Por isso vem
   DESLIGADO por padrão e só liga com GAMEHUB_FOOTBALL_LIVE_ESPN=1 no
   ambiente do serviço, sempre rotulado "fonte não oficial", com consulta
   educada (só ligas com jogo hoje/ao vivo, a cada 60 s) e parada com
   backoff em 403/429.
4. Notícias: RSS da DW Brasil e do Guardian, filtrados só para
   Palmeiras e Champions League. Só manchete, resumo do feed, fonte e
   link; consulta a cada 30 min.

Escopo definido pelo dono (13/12/2026): somente UEFA Champions League
e partidas do Palmeiras em qualquer competição. Nenhuma outra liga ou
clube é exibido, mesmo que uma fonte o traga.

Cache em disco (store.save_json "football_cache.json") com dado e carimbo
por liga/fonte: falha mantém o último dado bom com idade e selo de
desatualizado; sem dado, o estado é "indisponível", nunca fictício.
Favoritos e o interruptor de notificações ficam em
"football_favorites.json". Notificações (início, gol e fim de partidas de
favoritos) são detectadas comparando snapshots, deduplicadas por id do
evento e limitadas; events.bump() só é chamado quando o dado visível muda.
Nenhum dispositivo é acionado por este módulo.
"""
import hashlib
import html
import json
import logging
import os
import re
import threading
import time
import unicodedata
import xml.etree.ElementTree as ET
from datetime import datetime, timezone

import requests
from flask import Blueprint, jsonify, request

import events
import store

log = logging.getLogger("gamehub.football")

bp = Blueprint("football", __name__)

USER_AGENT = "GameHub-FootballHub/1.0 (painel domestico pessoal; uso nao comercial)"
TIMEOUT = 8

# codigo football-data.org -> nome pt-BR, slug ESPN, id TheSportsDB
# verificado (ou None), arquivo openfootball verificado (ou None).
# Escopo do dono: só Champions League e Palmeiras (qualquer competição).
# "PAL" é a seção do Palmeiras, não uma liga: cada partida guarda o nome
# real da competição (Brasileirão, Paulista, Copa do Brasil etc.).
LIGAS = [
    {"codigo": "CL", "nome": "UEFA Champions League", "espn": "uefa.champions",
     "thesportsdb": "4480", "openfootball": None},
    {"codigo": "PAL", "nome": "Palmeiras", "espn": "bra.1",
     "thesportsdb": None, "openfootball": None},
]
PALMEIRAS_TSDB_ID = "134465"  # verificado em searchteams.php (13/12/2026)
LIGA_POR_CODIGO = {liga["codigo"]: liga for liga in LIGAS}

FD_BASE = "https://api.football-data.org/v4"
TSDB_BASE = "https://www.thesportsdb.com/api/v1/json/123"  # chave pública gratuita
OPENFOOTBALL_BASE = "https://raw.githubusercontent.com/openfootball/football.json/master"
ESPN_BASE = "https://site.api.espn.com/apis/site/v2/sports/soccer"
DW_RSS = "https://rss.dw.com/rdf/rss-br-br"
GUARDIAN_RSS = "https://www.theguardian.com/football/rss"

FONTE_FD = "football-data.org"
FONTE_TSDB = "TheSportsDB"
FONTE_OPENFOOTBALL = "openfootball (CC0)"
FONTE_ESPN = "ESPN (fonte não oficial)"
ROTULO_LIVE = ("Ao vivo pela ESPN, fonte não oficial: os termos da Disney "
               "proíbem automatizar; ligado só por decisão do dono "
               "(GAMEHUB_FOOTBALL_LIVE_ESPN=1).")
AVISO_LIVE_DESLIGADO = ("Ao vivo em tempo real desligado: a única fonte "
                        "conhecida é o scoreboard não oficial da ESPN, "
                        "cujos termos proíbem automatizar. Sem ele, o "
                        "placar pode atrasar (plano gratuito da "
                        "football-data.org) ou nem existir (fontes sem chave).")

# Intervalos (segundos)
INTERVALO_LIVE = 60
INTERVALO_DIA_DE_JOGO = 30 * 60
INTERVALO_SEM_JOGO = 6 * 3600
INTERVALO_NOTICIAS = 30 * 60
INTERVALO_MANUAL_MINIMO = 180
FD_INTERVALO_MINIMO = 6.1  # 10 pedidos/min do plano gratuito, com folga
TSDB_INTERVALO_MINIMO = 1.1  # TheSportsDB gratuita limita rajadas (429)
BACKOFF_TETO = 6 * 3600
MAX_NOTIFICACOES = 50
MAX_EVENTOS_VISTOS = 500

_lock = threading.RLock()
_refreshing = False
_state = None          # cache carregado do disco (dict)
_favorites = None      # {"favoritos": [...], "notificacoes_ligadas": bool}
_last_fd_request = 0.0
_last_tsdb_request = 0.0
_last_manual_refresh = 0.0
_live_blocked_until = 0.0
_live_failures = 0

# Substituíveis em teste (sem rede e sem espera real).
sleep = time.sleep


class FootballError(Exception):
    def __init__(self, message, status=None):
        super().__init__(message)
        self.status = status


def http_get(url, headers=None, params=None):
    """GET único e substituível em teste. Devolve resposta tipo requests."""
    merged = {"User-Agent": USER_AGENT, "Accept": "application/json, */*"}
    if headers:
        merged.update(headers)
    return requests.get(url, headers=merged, params=params, timeout=TIMEOUT)


def _get_json(url, headers=None, params=None):
    global _last_tsdb_request
    if "thesportsdb.com" in url:
        espera = TSDB_INTERVALO_MINIMO - (time.monotonic()
                                          - _last_tsdb_request)
        if _last_tsdb_request and espera > 0:
            sleep(espera)
        _last_tsdb_request = time.monotonic()
    try:
        resp = http_get(url, headers=headers, params=params)
    except Exception as exc:  # rede fora, DNS, timeout
        raise FootballError(f"Falha de rede: {exc}") from exc
    status = getattr(resp, "status_code", 0)
    if status == 429:
        raise FootballError("Limite de pedidos da fonte atingido (429).", status)
    if status == 403:
        raise FootballError("Fonte recusou o acesso (403).", status)
    if status >= 400:
        raise FootballError(f"Fonte respondeu HTTP {status}.", status)
    try:
        return resp.json()
    except Exception as exc:
        raise FootballError("Resposta da fonte não é JSON válido.") from exc


def _get_text(url):
    try:
        resp = http_get(url)
    except Exception as exc:
        raise FootballError(f"Falha de rede: {exc}") from exc
    status = getattr(resp, "status_code", 0)
    if status >= 400:
        raise FootballError(f"Fonte respondeu HTTP {status}.", status)
    return resp.text or ""


def token():
    return os.environ.get("GAMEHUB_FOOTBALL_DATA_TOKEN", "").strip()


def live_enabled():
    return os.environ.get("GAMEHUB_FOOTBALL_LIVE_ESPN", "").strip() == "1"


# ---------------------------------------------------------------------------
#  Normalização
# ---------------------------------------------------------------------------

def _sem_acento(texto):
    return "".join(c for c in unicodedata.normalize("NFKD", str(texto or ""))
                   if not unicodedata.combining(c))


_PREFIXOS_TIME = {"cr", "ca", "sc", "ec", "fc", "afc", "cf", "ac", "as", "ss",
                  "us", "rc", "cd", "ud", "sd", "se", "gr", "aa", "ad"}


def chave_time(nome):
    """Chave comparável entre fontes: 'CR Flamengo' e 'Flamengo' coincidem."""
    palavras = re.findall(r"[a-z0-9]+", _sem_acento(nome).lower())
    while palavras and palavras[0] in _PREFIXOS_TIME:
        palavras.pop(0)
    while palavras and palavras[-1] in _PREFIXOS_TIME:
        palavras.pop()
    return " ".join(palavras)


def _id_partida(liga, mandante, visitante, inicio_iso):
    dia = str(inicio_iso or "")[:10]
    return (f"{liga}:{chave_time(mandante).replace(' ', '-')}"
            f"-x-{chave_time(visitante).replace(' ', '-')}:{dia}")


def _partida(liga, mandante, visitante, placar_m, placar_v, status,
             inicio_iso, minuto, fonte, competicao=None):
    return {
        "id": _id_partida(liga["codigo"], mandante, visitante, inicio_iso),
        "liga": liga["codigo"], "liga_nome": competicao or liga["nome"],
        "mandante": mandante or "?", "visitante": visitante or "?",
        "placar_mandante": placar_m, "placar_visitante": placar_v,
        "status": status, "inicio": inicio_iso or "",
        "minuto": minuto, "fonte": fonte,
    }


def _iso_de_epoch(epoch):
    if not epoch:
        return ""
    return datetime.fromtimestamp(epoch, timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def _epoch_de_iso(texto):
    if not texto:
        return 0
    try:
        dt = datetime.fromisoformat(str(texto).replace("Z", "+00:00"))
    except ValueError:
        return 0
    if dt.tzinfo is None:
        dt = dt.replace(tzinfo=timezone.utc)
    return int(dt.timestamp())


def _int_ou_none(valor):
    try:
        return int(valor)
    except (TypeError, ValueError):
        return None


_COMPETICOES_PT = {
    "brazilian campeonato paulista": "Campeonato Paulista",
    "brazilian serie a": "Brasileirão Série A",
    "brazilian serie b": "Brasileirão Série B",
    "brazilian copa do brasil": "Copa do Brasil",
    "copa do brasil": "Copa do Brasil",
    "conmebol libertadores": "Copa Libertadores",
    "copa libertadores": "Copa Libertadores",
    "fifa intercontinental cup": "Copa Intercontinental da FIFA",
    "uefa champions league": "UEFA Champions League",
    "campeonato brasileiro serie a": "Brasileirão Série A",
}


def nome_competicao(nome, padrao=""):
    limpo = re.sub(r"\s+", " ", str(nome or "")).strip()
    return _COMPETICOES_PT.get(_sem_acento(limpo).lower(), limpo or padrao)


def eh_palmeiras(nome):
    return "palmeiras" in chave_time(nome).split()


def partida_no_escopo(partida):
    """Só Champions League ou jogo do Palmeiras, em qualquer competição."""
    if partida.get("liga") == "CL":
        return True
    return eh_palmeiras(partida.get("mandante")) or eh_palmeiras(
        partida.get("visitante"))


def _filtrar_escopo(partidas, liga):
    if liga["codigo"] == "PAL":
        return [p for p in partidas if eh_palmeiras(p["mandante"])
                or eh_palmeiras(p["visitante"])]
    if liga["codigo"] == "CL":
        return [p for p in partidas
                if "champions" in _sem_acento(p["liga_nome"]).lower()]
    return []


# ---- football-data.org ------------------------------------------------------

_FD_STATUS = {
    "SCHEDULED": "agendado", "TIMED": "agendado",
    "IN_PLAY": "ao_vivo", "PAUSED": "ao_vivo",
    "FINISHED": "encerrado", "AWARDED": "encerrado",
    "POSTPONED": "adiado", "SUSPENDED": "adiado", "CANCELLED": "adiado",
}


def normalizar_fd_partidas(dados, liga):
    partidas = []
    for m in dados.get("matches") or []:
        placar = ((m.get("score") or {}).get("fullTime") or {})
        competicao = nome_competicao(
            (m.get("competition") or {}).get("name"), liga["nome"])
        if liga["codigo"] == "CL":
            competicao = "UEFA Champions League"
        partidas.append(_partida(
            liga,
            (m.get("homeTeam") or {}).get("shortName")
            or (m.get("homeTeam") or {}).get("name"),
            (m.get("awayTeam") or {}).get("shortName")
            or (m.get("awayTeam") or {}).get("name"),
            _int_ou_none(placar.get("home")), _int_ou_none(placar.get("away")),
            _FD_STATUS.get(m.get("status"), "agendado"),
            m.get("utcDate") or "", _int_ou_none(m.get("minute")), FONTE_FD,
            competicao=competicao))
    return _filtrar_escopo(partidas, liga)


def normalizar_fd_classificacao(dados, liga):
    tabelas = dados.get("standings") or []
    total = next((t for t in tabelas if t.get("type") == "TOTAL"),
                 tabelas[0] if tabelas else {})
    linhas = []
    for row in total.get("table") or []:
        linhas.append({
            "posicao": _int_ou_none(row.get("position")),
            "time": (row.get("team") or {}).get("shortName")
                    or (row.get("team") or {}).get("name") or "?",
            "pontos": _int_ou_none(row.get("points")) or 0,
            "jogos": _int_ou_none(row.get("playedGames")) or 0,
            "vitorias": _int_ou_none(row.get("won")) or 0,
            "empates": _int_ou_none(row.get("draw")) or 0,
            "derrotas": _int_ou_none(row.get("lost")) or 0,
            "gols_pro": _int_ou_none(row.get("goalsFor")) or 0,
            "gols_contra": _int_ou_none(row.get("goalsAgainst")) or 0,
            "saldo": _int_ou_none(row.get("goalDifference")) or 0,
            "forma": _forma_da_fonte(row.get("form")),
        })
    return linhas


def _forma_da_fonte(form):
    mapa = {"W": "V", "D": "E", "L": "D"}
    if not form:
        return []
    return [mapa[c] for c in str(form).replace(",", "") if c in mapa][-5:]


def normalizar_fd_artilharia(dados, liga):
    artilheiros = []
    for i, item in enumerate(dados.get("scorers") or [], 1):
        artilheiros.append({
            "posicao": i,
            "jogador": (item.get("player") or {}).get("name") or "?",
            "time": (item.get("team") or {}).get("shortName")
                    or (item.get("team") or {}).get("name") or "?",
            "gols": _int_ou_none(item.get("goals")) or 0,
            "assistencias": _int_ou_none(item.get("assists")),
            "penaltis": _int_ou_none(item.get("penalties")),
        })
    return artilheiros


# ---- TheSportsDB ------------------------------------------------------------

def normalizar_tsdb_partidas(dados, liga):
    partidas = []
    for ev in dados.get("events") or dados.get("results") or []:
        inicio = ev.get("strTimestamp") or ""
        if inicio and "T" not in inicio:
            inicio = inicio.replace(" ", "T")
        if inicio and not inicio.endswith("Z") and "+" not in inicio[10:]:
            inicio += "Z"
        if not inicio and ev.get("dateEvent"):
            inicio = f"{ev['dateEvent']}T{ev.get('strTime') or '00:00:00'}Z"
        pm = _int_ou_none(ev.get("intHomeScore"))
        pv = _int_ou_none(ev.get("intAwayScore"))
        status_bruto = str(ev.get("strStatus") or "").lower()
        if "postpon" in status_bruto:
            status = "adiado"
        elif pm is not None and pv is not None:
            status = "encerrado"
        else:
            status = "agendado"
        competicao = nome_competicao(ev.get("strLeague"), liga["nome"])
        if liga["codigo"] == "CL":
            competicao = "UEFA Champions League"
        partidas.append(_partida(
            liga, ev.get("strHomeTeam"), ev.get("strAwayTeam"),
            pm, pv, status, inicio, None, FONTE_TSDB,
            competicao=competicao))
    return _filtrar_escopo(partidas, liga)


def normalizar_tsdb_classificacao(dados, liga):
    linhas = []
    for row in dados.get("table") or []:
        linhas.append({
            "posicao": _int_ou_none(row.get("intRank")),
            "time": row.get("strTeam") or "?",
            "pontos": _int_ou_none(row.get("intPoints")) or 0,
            "jogos": _int_ou_none(row.get("intPlayed")) or 0,
            "vitorias": _int_ou_none(row.get("intWin")) or 0,
            "empates": _int_ou_none(row.get("intDraw")) or 0,
            "derrotas": _int_ou_none(row.get("intLoss")) or 0,
            "gols_pro": _int_ou_none(row.get("intGoalsFor")) or 0,
            "gols_contra": _int_ou_none(row.get("intGoalsAgainst")) or 0,
            "saldo": _int_ou_none(row.get("intGoalDifference")) or 0,
            "forma": _forma_da_fonte(row.get("strForm")),
        })
    return linhas


# ---- openfootball (CC0, só en.1 verificado) ---------------------------------

def temporada_openfootball(now=None):
    dt = datetime.fromtimestamp(now or time.time(), timezone.utc)
    inicio = dt.year if dt.month >= 7 else dt.year - 1
    return f"{inicio}-{str(inicio + 1)[-2:]}"


def normalizar_openfootball(dados, liga):
    partidas = []
    for m in dados.get("matches") or []:
        placar = ((m.get("score") or {}).get("ft") or [None, None])
        pm = _int_ou_none(placar[0]) if len(placar) > 0 else None
        pv = _int_ou_none(placar[1]) if len(placar) > 1 else None
        hora = m.get("time") or "00:00"
        inicio = f"{m.get('date') or ''}T{hora}:00Z" if m.get("date") else ""
        status = "encerrado" if pm is not None and pv is not None else "agendado"
        partidas.append(_partida(
            liga, m.get("team1"), m.get("team2"), pm, pv, status,
            inicio, None, FONTE_OPENFOOTBALL))
    return partidas


def classificacao_dos_resultados(partidas):
    """Tabela calculada só dos resultados encerrados conhecidos."""
    tabela = {}
    for p in partidas:
        for time_nome in (p["mandante"], p["visitante"]):
            tabela.setdefault(chave_time(time_nome), {
                "posicao": None, "time": time_nome, "pontos": 0, "jogos": 0,
                "vitorias": 0, "empates": 0, "derrotas": 0,
                "gols_pro": 0, "gols_contra": 0, "saldo": 0, "forma": []})
        if p["status"] != "encerrado" or p["placar_mandante"] is None:
            continue
        casa = tabela[chave_time(p["mandante"])]
        fora = tabela[chave_time(p["visitante"])]
        pm, pv = p["placar_mandante"], p["placar_visitante"]
        for linha, pro, contra in ((casa, pm, pv), (fora, pv, pm)):
            linha["jogos"] += 1
            linha["gols_pro"] += pro
            linha["gols_contra"] += contra
        if pm > pv:
            casa.update(pontos=casa["pontos"] + 3, vitorias=casa["vitorias"] + 1)
            fora["derrotas"] += 1
        elif pm < pv:
            fora.update(pontos=fora["pontos"] + 3, vitorias=fora["vitorias"] + 1)
            casa["derrotas"] += 1
        else:
            for linha in (casa, fora):
                linha["pontos"] += 1
                linha["empates"] += 1
    linhas = sorted(tabela.values(),
                    key=lambda l: (-l["pontos"], -l["vitorias"],
                                   -(l["gols_pro"] - l["gols_contra"]),
                                   -l["gols_pro"], l["time"]))
    for i, linha in enumerate(linhas, 1):
        linha["posicao"] = i
        linha["saldo"] = linha["gols_pro"] - linha["gols_contra"]
    return linhas


def aplicar_forma(classificacao, partidas):
    """Forma (últimos 5, do mais antigo ao mais recente) dos resultados."""
    encerradas = sorted(
        (p for p in partidas if p["status"] == "encerrado"
         and p["placar_mandante"] is not None),
        key=lambda p: p["inicio"])
    formas = {}
    for p in encerradas:
        pm, pv = p["placar_mandante"], p["placar_visitante"]
        resultado_casa = "V" if pm > pv else "D" if pm < pv else "E"
        resultado_fora = "V" if pv > pm else "D" if pv < pm else "E"
        formas.setdefault(chave_time(p["mandante"]), []).append(resultado_casa)
        formas.setdefault(chave_time(p["visitante"]), []).append(resultado_fora)
    for linha in classificacao:
        calculada = formas.get(chave_time(linha["time"]))
        if calculada:
            linha["forma"] = calculada[-5:]
    return classificacao


# ---- ESPN (não oficial, desligado por padrão) -------------------------------

def normalizar_espn(dados, liga):
    partidas = []
    for ev in dados.get("events") or []:
        comp = (ev.get("competitions") or [{}])[0]
        competidores = comp.get("competitors") or []
        casa = next((c for c in competidores if c.get("homeAway") == "home"), {})
        fora = next((c for c in competidores if c.get("homeAway") == "away"), {})
        status_info = ev.get("status") or comp.get("status") or {}
        tipo = status_info.get("type") or {}
        descricao = str(tipo.get("description") or tipo.get("name") or "").lower()
        estado = str(tipo.get("state") or "").lower()
        if "postpon" in descricao or "cancel" in descricao:
            status = "adiado"
        elif estado == "in":
            status = "ao_vivo"
        elif estado == "post" or tipo.get("completed"):
            status = "encerrado"
        else:
            status = "agendado"
        minuto = None
        if status == "ao_vivo":
            achado = re.search(r"(\d+)", str(status_info.get("displayClock") or ""))
            minuto = int(achado.group(1)) if achado else None
        nome = lambda c: ((c.get("team") or {}).get("shortDisplayName")
                          or (c.get("team") or {}).get("displayName"))
        competicao = nome_competicao(
            ((ev.get("league") or {}).get("name")), liga["nome"])
        if liga["codigo"] == "CL":
            competicao = "UEFA Champions League"
        elif liga["codigo"] == "PAL" and competicao == "Palmeiras":
            competicao = "Brasileirão Série A"
        partidas.append(_partida(
            liga, nome(casa), nome(fora),
            _int_ou_none(casa.get("score")) if status != "agendado" else None,
            _int_ou_none(fora.get("score")) if status != "agendado" else None,
            status, ev.get("date") or "", minuto, FONTE_ESPN,
            competicao=competicao))
    return _filtrar_escopo(partidas, liga)


# ---- Notícias (RSS) ----------------------------------------------------------

_PALAVRAS_FUTEBOL = re.compile(
    r"\b(palmeiras|verd[aã]o|champions league|liga dos campe[õo]es|"
    r"uefa champions)\b", re.IGNORECASE)


def _texto_limpo(texto, limite=280):
    sem_tags = re.sub(r"<[^>]+>", " ", html.unescape(str(texto or "")))
    limpo = re.sub(r"\s+", " ", sem_tags).strip()
    return limpo[:limite].rstrip() + ("…" if len(limpo) > limite else "")


def _filho(item, nomes):
    for filho in item:
        tag = filho.tag.rsplit("}", 1)[-1]
        if tag in nomes and filho.text:
            return filho.text.strip()
    return ""


def normalizar_rss(xml_texto, fonte, filtrar_futebol=False):
    try:
        raiz = ET.fromstring(xml_texto)
    except ET.ParseError as exc:
        raise FootballError(f"Feed de notícias ilegível ({fonte}).") from exc
    itens = []
    for item in raiz.iter():
        if item.tag.rsplit("}", 1)[-1] != "item":
            continue
        titulo = _texto_limpo(_filho(item, {"title"}), 200)
        link = _filho(item, {"link"})
        if not titulo or not link.startswith(("http://", "https://")):
            continue
        resumo = _texto_limpo(_filho(item, {"description", "summary"}))
        if filtrar_futebol and not _PALAVRAS_FUTEBOL.search(f"{titulo} {resumo}"):
            continue
        publicado = _filho(item, {"pubDate", "date", "published"})
        itens.append({"titulo": titulo, "resumo": resumo, "fonte": fonte,
                      "link": link, "publicado_em": _iso_rss(publicado)})
    return itens


def _iso_rss(texto):
    if not texto:
        return ""
    try:
        from email.utils import parsedate_to_datetime
        dt = parsedate_to_datetime(texto)
        if dt is not None:
            return dt.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    except (TypeError, ValueError):
        pass
    epoch = _epoch_de_iso(texto)
    return _iso_de_epoch(epoch) if epoch else ""


# ---------------------------------------------------------------------------
#  Estado em disco
# ---------------------------------------------------------------------------

def _estado_vazio():
    return {"version": 1, "ligas": {}, "noticias": {}, "live": {},
            "notificacoes": [], "eventos_vistos": [], "snapshot": {},
            "falhas_seguidas": 0}


def _carregar(force=False):
    global _state, _favorites
    with _lock:
        if _state is None or force:
            dados = store.load_json("football_cache.json", {})
            _state = {**_estado_vazio(), **(dados if isinstance(dados, dict) else {})}
        if _favorites is None or force:
            dados = store.load_json("football_favorites.json", {})
            dados = dados if isinstance(dados, dict) else {}
            favoritos_salvos = [
                f for f in dados.get("favoritos") or []
                if isinstance(f, dict) and f.get("time")
                and f.get("liga") in LIGA_POR_CODIGO]
            # Favorito inicial do dono: Palmeiras, sem escolha manual.
            # A marca evita recriar se ele remover depois.
            if not favoritos_salvos and not dados.get("padrao_aplicado"):
                favoritos_salvos = [{"time": "Palmeiras", "liga": "PAL"}]
            _favorites = {
                "favoritos": favoritos_salvos,
                "notificacoes_ligadas": bool(dados.get("notificacoes_ligadas", True)),
                "padrao_aplicado": True,
            }
        return _state


def _salvar_cache():
    with _lock:
        os.makedirs(store.DATA_DIR, exist_ok=True)
        store.save_json("football_cache.json", _state)


def _salvar_favoritos():
    with _lock:
        _favorites["padrao_aplicado"] = True
        os.makedirs(store.DATA_DIR, exist_ok=True)
        store.save_json("football_favorites.json", _favorites)


def favoritos():
    _carregar()
    with _lock:
        return [dict(f) for f in _favorites["favoritos"]]


def _eh_favorito(partida, lista=None):
    lista = favoritos() if lista is None else lista
    times = {chave_time(partida["mandante"]), chave_time(partida["visitante"])}
    for f in lista:
        if chave_time(f["time"]) not in times:
            continue
        # Palmeiras favorito vale em qualquer competição; outro favorito
        # só dentro da Champions League.
        if eh_palmeiras(f["time"]) or f["liga"] == partida["liga"] == "CL":
            return True
    return False


def alternar_favorito(time_nome, liga_codigo):
    """Adiciona ou remove favorito por nome de time + liga. Devolve (lista, ativo)."""
    _carregar()
    with _lock:
        lista = _favorites["favoritos"]
        chave = chave_time(time_nome)
        existente = next((f for f in lista if f["liga"] == liga_codigo
                          and chave_time(f["time"]) == chave), None)
        if existente:
            lista.remove(existente)
            ativo = False
        else:
            lista.append({"time": time_nome, "liga": liga_codigo})
            ativo = True
        _salvar_favoritos()
        return [dict(f) for f in lista], ativo


def notificacoes_ligadas():
    _carregar()
    with _lock:
        return bool(_favorites["notificacoes_ligadas"])


def definir_notificacoes(ligadas):
    _carregar()
    with _lock:
        _favorites["notificacoes_ligadas"] = bool(ligadas)
        _salvar_favoritos()
        return bool(ligadas)


# ---------------------------------------------------------------------------
#  Coleta por fonte
# ---------------------------------------------------------------------------

def _fd_get(caminho):
    """football-data.org respeitando 10 pedidos/min (espaça os pedidos)."""
    global _last_fd_request
    espera = FD_INTERVALO_MINIMO - (time.monotonic() - _last_fd_request)
    if _last_fd_request and espera > 0:
        sleep(espera)
    _last_fd_request = time.monotonic()
    return _get_json(f"{FD_BASE}{caminho}",
                     headers={"X-Auth-Token": token()})


def _coletar_fd(liga):
    codigo = liga["codigo"]
    if codigo == "PAL":
        # Descobre o id do Palmeiras na fonte em vez de presumir número.
        dados_times = _fd_get("/teams?name=Palmeiras")
        time_id = None
        for t in dados_times.get("teams") or []:
            if eh_palmeiras(t.get("shortName") or t.get("name")):
                time_id = t.get("id")
                break
        if not time_id:
            raise FootballError(
                "Palmeiras não encontrado na football-data.org.")
        partidas = normalizar_fd_partidas(
            _fd_get(f"/teams/{time_id}/matches"), liga)
        return {"fonte": FONTE_FD, "partidas": partidas,
                "classificacao": [],
                "classificacao_motivo": (
                    "Sem tabela única: o Palmeiras aparece em várias "
                    "competições; a classificação exibida é a da "
                    "Champions League."),
                "artilharia": None,
                "artilharia_motivo": (
                    "Artilharia exibida só da Champions League.")}
    partidas = normalizar_fd_partidas(
        _fd_get(f"/competitions/{codigo}/matches"), liga)
    classificacao = aplicar_forma(normalizar_fd_classificacao(
        _fd_get(f"/competitions/{codigo}/standings"), liga), partidas)
    artilharia, motivo = None, ""
    try:
        artilharia = normalizar_fd_artilharia(
            _fd_get(f"/competitions/{codigo}/scorers?limit=20"), liga)
    except FootballError as exc:
        motivo = f"Artilharia indisponível agora: {exc}"
    return {"fonte": FONTE_FD, "partidas": partidas,
            "classificacao": classificacao, "classificacao_motivo": "",
            "artilharia": artilharia, "artilharia_motivo": motivo}


def _temporada_tsdb(now=None):
    dt = datetime.fromtimestamp(now or time.time(), timezone.utc)
    inicio = dt.year if dt.month >= 7 else dt.year - 1
    return f"{inicio}-{inicio + 1}"


def _coletar_tsdb(liga, now=None):
    if liga["codigo"] == "PAL":
        partidas = []
        for endpoint in ("eventsnext.php", "eventslast.php"):
            dados = _get_json(f"{TSDB_BASE}/{endpoint}",
                              params={"id": PALMEIRAS_TSDB_ID})
            partidas += normalizar_tsdb_partidas(dados, liga)
        partidas = list({p["id"]: p for p in partidas}.values())
        if not partidas:
            raise FootballError(
                "TheSportsDB não trouxe jogos do Palmeiras agora.")
        return {"fonte": FONTE_TSDB, "partidas": partidas,
                "classificacao": [],
                "classificacao_motivo": (
                    "Sem tabela única: o Palmeiras aparece em várias "
                    "competições; a classificação exibida é a da "
                    "Champions League."),
                "artilharia": None,
                "artilharia_motivo": (
                    "Artilharia exibida só da Champions League.")}
    liga_id = liga["thesportsdb"]
    classificacao, motivo_tabela = [], ""
    try:
        classificacao = normalizar_tsdb_classificacao(
            _get_json(f"{TSDB_BASE}/lookuptable.php",
                      params={"l": liga_id}), liga)
    except FootballError:
        classificacao = []
    if not classificacao:
        motivo_tabela = (
            "Classificação da Champions League indisponível na fonte "
            "gratuita sem token; com o token da football-data.org ela "
            "aparece aqui.")
    partidas = []
    for endpoint in ("eventsnextleague.php", "eventspastleague.php"):
        dados = _get_json(f"{TSDB_BASE}/{endpoint}", params={"id": liga_id})
        partidas += normalizar_tsdb_partidas(dados, liga)
    # Rodadas completas da temporada (o next/past gratuito é truncado).
    for rodada in range(1, 9):
        try:
            dados = _get_json(f"{TSDB_BASE}/eventsround.php",
                              params={"id": liga_id, "r": rodada,
                                      "s": _temporada_tsdb(now)})
        except FootballError:
            continue
        partidas += normalizar_tsdb_partidas(dados, liga)
    partidas = list({p["id"]: p for p in partidas}.values())
    if not partidas:
        raise FootballError(
            "TheSportsDB não trouxe jogos da Champions League agora.")
    return {"fonte": FONTE_TSDB, "partidas": partidas,
            "classificacao": aplicar_forma(classificacao, partidas),
            "classificacao_motivo": motivo_tabela,
            "artilharia": None,
            "artilharia_motivo": ("Artilharia da Champions League "
                                  "indisponível sem o token gratuito da "
                                  "football-data.org.")}


def _coletar_openfootball(liga, now=None):
    url = (f"{OPENFOOTBALL_BASE}/{temporada_openfootball(now)}"
           f"/{liga['openfootball']}.json")
    partidas = normalizar_openfootball(_get_json(url), liga)
    return {"fonte": FONTE_OPENFOOTBALL, "partidas": partidas,
            "classificacao": aplicar_forma(
                classificacao_dos_resultados(partidas), partidas),
            "artilharia": None,
            "artilharia_motivo": ("Artilharia indisponível sem o token "
                                  "gratuito da football-data.org.")}


def _coletar_liga(liga, now=None):
    """Primária com token; fallback TheSportsDB sem token ou em falha."""
    erros = []
    if token():
        try:
            return _coletar_fd(liga)
        except FootballError as exc:
            erros.append(str(exc))
    try:
        return _coletar_tsdb(liga, now)
    except FootballError as exc:
        erros.append(str(exc))
    raise FootballError(" ".join(erros) or
                        "Fonte gratuita indisponível para este escopo.")


def _coletar_noticias():
    itens, erros = [], []
    try:
        itens += normalizar_rss(_get_text(DW_RSS), "DW Brasil",
                                filtrar_futebol=True)
    except FootballError as exc:
        erros.append(str(exc))
    try:
        itens += normalizar_rss(_get_text(GUARDIAN_RSS), "The Guardian",
                                filtrar_futebol=True)
    except FootballError as exc:
        erros.append(str(exc))
    if not itens and erros:
        raise FootballError(" ".join(erros))
    vistos, unicos = set(), []
    for item in sorted(itens, key=lambda i: i["publicado_em"], reverse=True):
        chave = item["link"]
        titulo_chave = _sem_acento(item["titulo"]).lower()
        if chave not in vistos and titulo_chave not in vistos:
            vistos.add(chave)
            vistos.add(titulo_chave)
            unicos.append(item)
    return unicos[:20]


def _ligas_para_live(now):
    """Consulta educada: só ligas com jogo hoje, ao vivo ou começando logo."""
    estado = _carregar()
    escolhidas = []
    for liga in LIGAS:
        bloco = estado["ligas"].get(liga["codigo"]) or {}
        partidas = list(bloco.get("partidas") or [])
        partidas += [p for p in (estado.get("live") or {}).get("partidas") or []
                     if p["liga"] == liga["codigo"]]
        if not partidas:
            escolhidas.append(liga)  # sem cache, não dá para saber
            continue
        for p in partidas:
            inicio = _epoch_de_iso(p["inicio"])
            if p["status"] == "ao_vivo" or (inicio and now - 3 * 3600 <= inicio <= now + 3 * 3600):
                escolhidas.append(liga)
                break
    return escolhidas


def _coletar_live(now):
    """ESPN não oficial. 403/429 para com backoff exponencial (teto 6 h)."""
    global _live_blocked_until, _live_failures
    if now < _live_blocked_until:
        raise FootballError(
            "Ao vivo pausado após recusa da fonte não oficial (backoff).")
    partidas = []
    try:
        for liga in _ligas_para_live(now):
            dados = _get_json(f"{ESPN_BASE}/{liga['espn']}/scoreboard")
            partidas += normalizar_espn(dados, liga)
    except FootballError as exc:
        if exc.status in (403, 429):
            _live_failures += 1
            espera = min(BACKOFF_TETO, 300 * (2 ** (_live_failures - 1)))
            _live_blocked_until = now + espera
            log.warning("Football Hub: ESPN respondeu %s; live pausado por %s s",
                        exc.status, espera)
        raise
    _live_failures = 0
    return partidas


# ---------------------------------------------------------------------------
#  Notificações por comparação de snapshots
# ---------------------------------------------------------------------------

def _todas_partidas(estado):
    """Partidas das ligas com o ao vivo (quando ligado) por cima."""
    por_id = {}
    for codigo, bloco in estado["ligas"].items():
        if codigo not in LIGA_POR_CODIGO:
            continue  # cache antigo de ligas fora do escopo
        for p in bloco.get("partidas") or []:
            if partida_no_escopo(p):
                por_id[p["id"]] = p
    if live_enabled():
        for p in (estado.get("live") or {}).get("partidas") or []:
            if partida_no_escopo(p):
                por_id[p["id"]] = p
    return list(por_id.values())


def _detectar_notificacoes(estado, agora):
    """Compara snapshot anterior x atual; devolve notificações novas."""
    partidas = _todas_partidas(estado)
    anterior = estado.get("snapshot") or {}
    vistos = set(estado.get("eventos_vistos") or [])
    lista_favoritos = favoritos()
    ligadas = notificacoes_ligadas()
    novas = []

    def registrar(evento_id, tipo, partida, texto):
        if evento_id in vistos:
            return
        vistos.add(evento_id)
        if ligadas and _eh_favorito(partida, lista_favoritos):
            novas.append({
                "id": evento_id, "tipo": tipo, "liga": partida["liga"],
                "liga_nome": partida["liga_nome"],
                "mandante": partida["mandante"],
                "visitante": partida["visitante"],
                "placar_mandante": partida["placar_mandante"],
                "placar_visitante": partida["placar_visitante"],
                "texto": texto, "criado_em": int(agora),
                "partida_id": partida["id"],
            })

    for p in partidas:
        antes = anterior.get(p["id"])
        placar = (f"{p['mandante']} {p['placar_mandante']} x "
                  f"{p['placar_visitante']} {p['visitante']}")
        if antes is not None and antes.get("status") == "agendado" \
                and p["status"] == "ao_vivo":
            registrar(f"{p['id']}:inicio", "inicio", p,
                      f"Começou: {p['mandante']} x {p['visitante']} "
                      f"({p['liga_nome']})")
        placar_antes = (antes.get("placar_mandante") or 0,
                        antes.get("placar_visitante") or 0) if antes else (0, 0)
        if antes is not None and p["status"] in ("ao_vivo", "encerrado") \
                and None not in (p["placar_mandante"], p["placar_visitante"]) \
                and (p["placar_mandante"] > placar_antes[0]
                     or p["placar_visitante"] > placar_antes[1]):
            registrar(f"{p['id']}:gol:{p['placar_mandante']}x{p['placar_visitante']}",
                      "gol", p, f"Gol! {placar} ({p['liga_nome']})")
        if antes is not None and antes.get("status") in ("ao_vivo", "agendado") \
                and p["status"] == "encerrado":
            registrar(f"{p['id']}:fim:{p['placar_mandante']}x{p['placar_visitante']}",
                      "fim", p, f"Fim de jogo: {placar} ({p['liga_nome']})")

    estado["snapshot"] = {
        p["id"]: {"status": p["status"],
                  "placar_mandante": p["placar_mandante"],
                  "placar_visitante": p["placar_visitante"]}
        for p in partidas}
    estado["eventos_vistos"] = sorted(vistos)[-MAX_EVENTOS_VISTOS:]
    if novas:
        estado["notificacoes"] = (novas + list(estado.get("notificacoes") or [])
                                  )[:MAX_NOTIFICACOES]
    return novas


def _impressao_visivel(estado):
    visivel = {
        "ligas": {codigo: {k: bloco.get(k) for k in
                           ("fonte", "partidas", "classificacao", "artilharia",
                            "desatualizado", "erro")}
                  for codigo, bloco in estado["ligas"].items()},
        "noticias": {k: (estado.get("noticias") or {}).get(k)
                     for k in ("itens", "desatualizado", "erro")},
        "live": (estado.get("live") or {}).get("partidas") if live_enabled() else None,
        "notificacoes": estado.get("notificacoes"),
    }
    texto = json.dumps(visivel, ensure_ascii=False, sort_keys=True)
    return hashlib.sha256(texto.encode("utf-8")).hexdigest()


# ---------------------------------------------------------------------------
#  Atualização
# ---------------------------------------------------------------------------

def refresh(now=None, force=False, escopo="completo"):
    """Atualiza ligas (escalonado), notícias e/ou ao vivo.

    Falha por liga mantém o último dado bom com selo de desatualizado.
    Devolve resumo; chama events.bump() só se o dado visível mudou.
    """
    global _refreshing
    with _lock:
        if _refreshing:
            return {"ok": False, "ligas_ok": 0, "ligas_falha": 0,
                    "noticias_ok": False, "live_ok": False, "mudou": False,
                    "notificacoes_novas": 0, "ja_atualizando": True}
        _refreshing = True
    try:
        return _refresh(now=now, force=force, escopo=escopo)
    finally:
        with _lock:
            _refreshing = False


def _refresh(now=None, force=False, escopo="completo"):
    agora = time.time() if now is None else now
    estado = _carregar()
    antes = _impressao_visivel(estado)
    resumo = {"ok": False, "ligas_ok": 0, "ligas_falha": 0,
              "noticias_ok": False, "live_ok": False, "mudou": False,
              "notificacoes_novas": 0}

    if escopo in ("completo", "ligas"):
        with _lock:
            estado["ligas"] = {k: v for k, v in estado["ligas"].items()
                               if k in LIGA_POR_CODIGO}
        for liga in sorted(LIGAS, key=lambda l: l["codigo"] != "PAL"):
            codigo = liga["codigo"]
            try:
                coletado = _coletar_liga(liga, agora)
            except FootballError as exc:
                resumo["ligas_falha"] += 1
                with _lock:
                    bloco = estado["ligas"].get(codigo)
                    if bloco:
                        bloco["desatualizado"] = True
                        bloco["erro"] = str(exc)
                        bloco["ultima_tentativa"] = int(agora)
                    else:
                        estado["ligas"][codigo] = {
                            "fonte": "", "partidas": [], "classificacao": [],
                            "classificacao_motivo": "",
                            "artilharia": None,
                            "artilharia_motivo": ("Artilharia indisponível sem "
                                                  "o token gratuito da "
                                                  "football-data.org."),
                            "atualizado_em": 0, "desatualizado": True,
                            "erro": str(exc), "ultima_tentativa": int(agora)}
                log.info("Football Hub: %s indisponível (%s)", codigo, exc)
                continue
            resumo["ligas_ok"] += 1
            with _lock:
                estado["ligas"][codigo] = {
                    **coletado, "atualizado_em": int(agora),
                    "desatualizado": False, "erro": "",
                    "ultima_tentativa": int(agora)}

    if escopo in ("completo", "noticias"):
        bloco_noticias = estado.get("noticias") or {}
        vencido = agora - (bloco_noticias.get("atualizado_em") or 0) \
            >= INTERVALO_NOTICIAS
        if force or vencido or not bloco_noticias.get("itens"):
            try:
                itens = _coletar_noticias()
            except FootballError as exc:
                with _lock:
                    if bloco_noticias.get("itens"):
                        bloco_noticias["desatualizado"] = True
                        bloco_noticias["erro"] = str(exc)
                        estado["noticias"] = bloco_noticias
                    else:
                        estado["noticias"] = {
                            "itens": [], "atualizado_em": 0,
                            "desatualizado": True, "erro": str(exc)}
            else:
                resumo["noticias_ok"] = True
                with _lock:
                    estado["noticias"] = {
                        "itens": itens, "atualizado_em": int(agora),
                        "desatualizado": False, "erro": ""}

    if live_enabled() and escopo in ("completo", "live"):
        try:
            partidas_live = _coletar_live(agora)
        except FootballError as exc:
            with _lock:
                bloco_live = estado.get("live") or {}
                if bloco_live.get("partidas"):
                    bloco_live["desatualizado"] = True
                    bloco_live["erro"] = str(exc)
                    estado["live"] = bloco_live
                else:
                    estado["live"] = {"partidas": [], "atualizado_em": 0,
                                      "desatualizado": True, "erro": str(exc)}
        else:
            resumo["live_ok"] = True
            with _lock:
                estado["live"] = {"partidas": partidas_live,
                                  "atualizado_em": int(agora),
                                  "desatualizado": False, "erro": ""}

    with _lock:
        novas = _detectar_notificacoes(estado, agora)
        resumo["notificacoes_novas"] = len(novas)
        tentou_ligas = escopo in ("completo", "ligas")
        sucesso = (resumo["ligas_ok"] > 0 or resumo["noticias_ok"]
                   or resumo["live_ok"])
        if tentou_ligas or escopo == "noticias":
            estado["falhas_seguidas"] = 0 if sucesso \
                else int(estado.get("falhas_seguidas") or 0) + 1
        resumo["ok"] = sucesso
        _salvar_cache()
        resumo["mudou"] = _impressao_visivel(estado) != antes
    if resumo["mudou"]:
        events.bump()
    return resumo


def _dia_de_jogo(estado, agora):
    hoje = datetime.fromtimestamp(agora, timezone.utc).strftime("%Y-%m-%d")
    for p in _todas_partidas(estado):
        if p["status"] == "ao_vivo" or p["inicio"][:10] == hoje:
            return True
    return False


def intervalo_proximo(now=None):
    """Intervalo adaptativo do loop, em segundos."""
    agora = time.time() if now is None else now
    estado = _carregar()
    partidas = _todas_partidas(estado)
    if live_enabled() and any(
            p["status"] == "ao_vivo"
            or (p["status"] == "agendado"
                and agora - 3 * 3600 <= _epoch_de_iso(p["inicio"]) <= agora + 900)
            for p in partidas):
        return INTERVALO_LIVE
    if _dia_de_jogo(estado, agora):
        return INTERVALO_DIA_DE_JOGO
    return INTERVALO_SEM_JOGO


def _passo_loop(now=None):
    """Um ciclo do loop; devolve quantos segundos dormir."""
    agora = time.time() if now is None else now
    estado = _carregar()
    partidas = _todas_partidas(estado)
    ao_vivo = any(p["status"] == "ao_vivo"
                  or (p["status"] == "agendado"
                      and agora - 3 * 3600 <= _epoch_de_iso(p["inicio"]) <= agora + 900)
                  for p in partidas)
    mais_recente = max(
        [b.get("atualizado_em") or 0 for b in estado["ligas"].values()] or [0])
    idade_ligas = agora - mais_recente if mais_recente else None
    dia_de_jogo = _dia_de_jogo(estado, agora)

    if live_enabled() and ao_vivo and (idade_ligas is None
                                       or idade_ligas < INTERVALO_DIA_DE_JOGO):
        refresh(now=agora, escopo="live")
        return INTERVALO_LIVE
    limite = INTERVALO_DIA_DE_JOGO if dia_de_jogo else INTERVALO_SEM_JOGO
    if idade_ligas is None or idade_ligas >= limite:
        resumo = refresh(now=agora, escopo="completo")
        falhas = int(_carregar().get("falhas_seguidas") or 0)
        if not resumo["ok"] and falhas:
            return min(BACKOFF_TETO, 60 * (2 ** min(falhas, 9)))
        return intervalo_proximo(agora)
    # Ligas em dia: notícias vencem a cada 30 min.
    bloco_noticias = estado.get("noticias") or {}
    if agora - (bloco_noticias.get("atualizado_em") or 0) >= INTERVALO_NOTICIAS:
        refresh(now=agora, escopo="noticias")
    return min(intervalo_proximo(agora), INTERVALO_NOTICIAS)


def loop():
    """Thread do servidor: coleta inicial e ciclos adaptativos."""
    while True:
        try:
            espera = _passo_loop()
        except Exception:
            log.exception("Football Hub: ciclo de coleta falhou")
            espera = min(BACKOFF_TETO, INTERVALO_DIA_DE_JOGO)
        sleep(max(30, espera))


# ---------------------------------------------------------------------------
#  Saída para site e Guition
# ---------------------------------------------------------------------------

FONTES = [
    {"nome": FONTE_FD, "url": "https://www.football-data.org",
     "atribuicao": "Champions League e jogos do Palmeiras: "
                   "football-data.org (plano gratuito, placar atrasado), "
                   "quando o token está configurado."},
    {"nome": FONTE_TSDB, "url": "https://www.thesportsdb.com",
     "atribuicao": "Sem token: TheSportsDB (colaborativo, truncado no "
                   "gratuito, sem ao vivo e sem tabela da Champions). "
                   "Palmeiras por time, em qualquer competição que a "
                   "fonte trouxer (Paulista incluído na verificação)."},
    {"nome": "DW Brasil / The Guardian",
     "url": "https://www.dw.com/pt-br",
     "atribuicao": "Manchetes dos feeds RSS da DW Brasil e do Guardian, "
                   "filtradas só para Palmeiras e Champions League; "
                   "texto completo no link."},
]


def _idade(atualizado_em, agora):
    if not atualizado_em:
        return None
    return max(0, int(agora - atualizado_em))


def _desatualizado(bloco, agora):
    if bloco.get("desatualizado"):
        return True
    idade = _idade(bloco.get("atualizado_em") or 0, agora)
    return idade is not None and idade > INTERVALO_SEM_JOGO


def _com_favorito(partidas, lista_favoritos):
    saida = []
    for p in partidas:
        copia = dict(p)
        copia["favorito"] = _eh_favorito(p, lista_favoritos)
        saida.append(copia)
    return saida


def _ordenar_proximas(partidas):
    return sorted(partidas, key=lambda p: (not p.get("favorito"), p["inicio"]))


def payload(now=None):
    """GET /api/football completo para o site."""
    agora = time.time() if now is None else now
    estado = _carregar()
    lista_favoritos = favoritos()
    ligas_saida = []
    todas = _com_favorito(_todas_partidas(estado), lista_favoritos)
    por_liga = {}
    for p in todas:
        por_liga.setdefault(p["liga"], []).append(p)

    for liga in LIGAS:
        bloco = estado["ligas"].get(liga["codigo"]) or {}
        partidas = por_liga.get(liga["codigo"], [])
        proximas = sorted(
            (p for p in partidas if p["status"] == "agendado"
             and _epoch_de_iso(p["inicio"]) >= agora - 3600),
            key=lambda p: p["inicio"])[:15]
        recentes = sorted(
            (p for p in partidas if p["status"] == "encerrado"),
            key=lambda p: p["inicio"], reverse=True)[:15]
        ao_vivo = [p for p in partidas if p["status"] == "ao_vivo"]
        atualizado = bloco.get("atualizado_em") or 0
        ligas_saida.append({
            "codigo": liga["codigo"], "nome": liga["nome"],
            "disponivel": bool(bloco.get("partidas")
                               or bloco.get("classificacao")),
            "fonte": bloco.get("fonte") or "",
            "atualizado_em": int(atualizado),
            "idade_segundos": _idade(atualizado, agora),
            "desatualizado": _desatualizado(bloco, agora) if atualizado else True,
            "erro": bloco.get("erro") or "",
            "ao_vivo": ao_vivo, "proximas": proximas, "recentes": recentes,
            "classificacao": bloco.get("classificacao") or [],
            "classificacao_motivo": bloco.get("classificacao_motivo") or "",
            "artilharia": bloco.get("artilharia"),
            "artilharia_disponivel": bloco.get("artilharia") is not None,
            "artilharia_motivo": bloco.get("artilharia_motivo") or "",
        })

    bloco_noticias = estado.get("noticias") or {}
    bloco_live = estado.get("live") or {}
    atualizado_geral = max(
        [l["atualizado_em"] for l in ligas_saida]
        + [bloco_noticias.get("atualizado_em") or 0,
           bloco_live.get("atualizado_em") or 0])
    fontes = list(FONTES)
    if live_enabled():
        fontes.append({"nome": FONTE_ESPN, "url": "https://www.espn.com/soccer",
                       "atribuicao": ROTULO_LIVE})
    return {
        "ok": any(l["disponivel"] for l in ligas_saida)
              or bool(bloco_noticias.get("itens")),
        "atualizado_em": int(atualizado_geral),
        "idade_segundos": _idade(atualizado_geral, agora),
        "token_configurado": bool(token()),
        "live_ativo": live_enabled(),
        "live_rotulo": ROTULO_LIVE if live_enabled() else "",
        "live_aviso": "" if live_enabled() else AVISO_LIVE_DESLIGADO,
        "live_erro": bloco_live.get("erro") or "" if live_enabled() else "",
        "escopo": "UEFA Champions League e Palmeiras (qualquer competição)",
        "ligas": ligas_saida,
        "ao_vivo": [p for p in todas if p["status"] == "ao_vivo"],
        "proximas": sorted(
            (p for p in todas if p["status"] == "agendado"
             and _epoch_de_iso(p["inicio"]) >= agora - 3600),
            key=lambda p: p["inicio"])[:30],
        "recentes": sorted(
            (p for p in todas if p["status"] == "encerrado"),
            key=lambda p: p["inicio"], reverse=True)[:30],
        "noticias": {
            "itens": [i for i in bloco_noticias.get("itens") or []
                      if _PALAVRAS_FUTEBOL.search(
                          f"{i.get('titulo', '')} {i.get('resumo', '')}")],
            "atualizado_em": int(bloco_noticias.get("atualizado_em") or 0),
            "idade_segundos": _idade(bloco_noticias.get("atualizado_em") or 0, agora),
            "desatualizado": _desatualizado(bloco_noticias, agora)
                             if bloco_noticias.get("atualizado_em") else True,
            "erro": bloco_noticias.get("erro") or "",
            "fonte": "DW Brasil / The Guardian (RSS)",
        },
        "favoritos": lista_favoritos,
        "notificacoes": [n for n in estado.get("notificacoes") or []
                         if n.get("liga") in LIGA_POR_CODIGO
                         and (n.get("liga") == "CL"
                              or eh_palmeiras(n.get("mandante"))
                              or eh_palmeiras(n.get("visitante")))],
        "notificacoes_ligadas": notificacoes_ligadas(),
        "fontes": fontes,
    }


_STATUS_PAINEL = {"ao_vivo": "ao vivo", "agendado": "agendado",
                  "encerrado": "encerrado", "adiado": "adiado"}


def _partida_compacta(p):
    # Chaves em pt-BR e os aliases em inglês que o firmware da Guition lê
    # (PanelParse.h); status já vai como texto de exibição.
    return {"liga": p["liga_nome"], "league": p["liga_nome"],
            "codigo": p["liga"],
            "mandante": p["mandante"], "home": p["mandante"],
            "visitante": p["visitante"], "away": p["visitante"],
            "placar_mandante": p["placar_mandante"],
            "home_goals": p["placar_mandante"],
            "placar_visitante": p["placar_visitante"],
            "away_goals": p["placar_visitante"],
            "status": _STATUS_PAINEL.get(p["status"], p["status"]),
            "inicio": p["inicio"], "start": _epoch_de_iso(p["inicio"]),
            "minuto": p["minuto"], "minute": p["minuto"],
            "favorito": bool(p.get("favorito")),
            "favorite": bool(p.get("favorito"))}


def panel_block(now=None):
    """Bloco compacto para a Guition, sem segundos voláteis."""
    agora = time.time() if now is None else now
    dados = payload(now=agora)
    classificacao = {"liga": "", "codigo": "", "linhas": []}
    for liga in sorted(dados["ligas"],
                       key=lambda l: l["codigo"] != "CL"):
        if liga["classificacao"]:
            classificacao = {
                "liga": liga["nome"], "codigo": liga["codigo"],
                "linhas": [{"posicao": l["posicao"], "time": l["time"],
                            "pontos": l["pontos"], "jogos": l["jogos"],
                            "saldo": l["saldo"],
                            "forma": "".join(l.get("forma") or [])}
                           for l in liga["classificacao"][:5]],
            }
            break
    fonte = ""
    if dados["ao_vivo"] and dados["live_ativo"]:
        fonte = FONTE_ESPN
    else:
        fonte = next((l["fonte"] for l in dados["ligas"] if l["fonte"]), "")
    idade = dados["idade_segundos"]
    ao_vivo = [_partida_compacta(p) for p in dados["ao_vivo"][:3]]
    proximos = [_partida_compacta(p)
                for p in _ordenar_proximas(dados["proximas"])[:4]]
    recentes = [_partida_compacta(p) for p in dados["recentes"][:3]]
    notificacao = dados["notificacoes"][0] if dados["notificacoes"] else None
    return {
        "ok": dados["ok"],
        "at": dados["atualizado_em"],
        # Idade em minutos (sem segundos voláteis); o firmware deriva a
        # idade precisa de "at" quando precisa.
        "idade_min": None if idade is None else idade // 60,
        "ao_vivo": ao_vivo, "live": ao_vivo,
        "proximos": proximos, "next": proximos,
        "recentes": recentes, "recent": recentes,
        "classificacao": classificacao,
        "standings": {
            "league": classificacao["liga"],
            "rows": [{"pos": l["posicao"], "team": l["time"],
                      "points": l["pontos"], "played": l["jogos"],
                      "saldo": l["saldo"], "forma": l["forma"]}
                     for l in classificacao["linhas"]]},
        "notificacao": notificacao,
        "notification": ({"text": notificacao["texto"],
                          "at": notificacao["criado_em"]}
                         if notificacao else None),
        "fonte": fonte, "source": fonte,
        "live_ativo": dados["live_ativo"],
    }


# ---------------------------------------------------------------------------
#  Rotas
# ---------------------------------------------------------------------------

@bp.get("/api/football")
def api_football():
    return jsonify(payload())


@bp.post("/api/football/favorites")
def api_favorites():
    dados = request.get_json(silent=True) or {}
    time_nome = str(dados.get("time") or "").strip()
    liga_codigo = str(dados.get("liga") or "").strip().upper()
    if not time_nome or len(time_nome) > 80:
        return jsonify(ok=False, message="Informe o nome do time."), 400
    if liga_codigo not in LIGA_POR_CODIGO:
        return jsonify(ok=False, message="Liga desconhecida."), 400
    lista, ativo = alternar_favorito(time_nome, liga_codigo)
    return jsonify(ok=True, favoritos=lista, favorito=ativo,
                   message=("Favorito adicionado." if ativo
                            else "Favorito removido."))


@bp.post("/api/football/notifications")
def api_notifications():
    dados = request.get_json(silent=True) or {}
    if "ligadas" in dados:
        ligadas = bool(dados["ligadas"])
    elif "ativas" in dados:
        ligadas = bool(dados["ativas"])
    elif "enabled" in dados:
        ligadas = bool(dados["enabled"])
    else:
        ligadas = not notificacoes_ligadas()
    definir_notificacoes(ligadas)
    return jsonify(ok=True, notificacoes_ligadas=ligadas,
                   message=("Notificações ligadas." if ligadas
                            else "Notificações desligadas."))


@bp.post("/api/football/refresh")
def api_refresh():
    global _last_manual_refresh
    agora = time.time()
    restante = INTERVALO_MANUAL_MINIMO - (agora - _last_manual_refresh)
    if _last_manual_refresh and restante > 0:
        return jsonify(
            ok=False,
            message=f"Aguarde {int(restante) + 1} s para atualizar de novo "
                    "(respeito ao limite das fontes).",
            tentar_em_segundos=int(restante) + 1), 429
    if _refreshing:
        return jsonify(ok=True, iniciado=False,
                       message="Já há uma atualização em andamento.")
    _last_manual_refresh = agora

    def _trabalho():
        try:
            refresh(force=True)
        except Exception:
            log.exception("Football Hub: atualização manual falhou")

    threading.Thread(target=_trabalho, daemon=True).start()
    return jsonify(ok=True, iniciado=True,
                   message="Atualização iniciada em segundo plano.")
