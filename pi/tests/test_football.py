"""Football Hub: normalização, cache, favoritos, notificações e rotas.

HTTP sempre simulado com respostas gravadas embutidas; nenhuma rede.
"""
import json
import os
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path
from unittest import mock
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import command_token
import football
import store
from flask import Flask

AGORA = int(datetime(2026, 12, 13, 15, 0, tzinfo=timezone.utc).timestamp())

FD_PARTIDAS = {"matches": [
    {"id": 1, "utcDate": "2026-12-12T21:00:00Z", "status": "FINISHED",
     "homeTeam": {"name": "CR Flamengo", "shortName": "Flamengo"},
     "awayTeam": {"name": "SE Palmeiras", "shortName": "Palmeiras"},
     "score": {"fullTime": {"home": 2, "away": 1}}},
    {"id": 2, "utcDate": "2026-12-13T14:00:00Z", "status": "IN_PLAY", "minute": 67,
     "homeTeam": {"name": "São Paulo FC", "shortName": "São Paulo"},
     "awayTeam": {"name": "SC Corinthians Paulista", "shortName": "Corinthians"},
     "score": {"fullTime": {"home": 1, "away": 1}}},
    {"id": 3, "utcDate": "2026-12-14T21:00:00Z", "status": "TIMED",
     "homeTeam": {"name": "CR Flamengo", "shortName": "Flamengo"},
     "awayTeam": {"name": "Botafogo FR", "shortName": "Botafogo"},
     "score": {"fullTime": {"home": None, "away": None}}},
    {"id": 4, "utcDate": "2026-12-15T21:00:00Z", "status": "POSTPONED",
     "homeTeam": {"name": "Grêmio FBPA", "shortName": "Grêmio"},
     "awayTeam": {"name": "SC Internacional", "shortName": "Internacional"},
     "score": {"fullTime": {"home": None, "away": None}}},
]}
FD_CLASSIFICACAO = {"standings": [{"type": "TOTAL", "table": [
    {"position": 1, "team": {"name": "CR Flamengo", "shortName": "Flamengo"},
     "points": 70, "playedGames": 35, "won": 21, "draw": 7, "lost": 7,
     "goalsFor": 60, "goalsAgainst": 30, "goalDifference": 30, "form": "W,W,D"},
    {"position": 2, "team": {"name": "SE Palmeiras", "shortName": "Palmeiras"},
     "points": 68, "playedGames": 35, "won": 20, "draw": 8, "lost": 7,
     "goalsFor": 55, "goalsAgainst": 32, "goalDifference": 23, "form": "L,W,W"},
]}]}
FD_ARTILHARIA = {"scorers": [
    {"player": {"name": "Pedro"}, "team": {"shortName": "Flamengo"},
     "goals": 18, "assists": 4, "penalties": 3},
    {"player": {"name": "Estêvão"}, "team": {"shortName": "Palmeiras"},
     "goals": 15, "assists": 9, "penalties": 1},
]}

TSDB_TABELA = {"table": [
    {"intRank": "1", "strTeam": "Flamengo", "intPoints": "70", "intPlayed": "35",
     "intWin": "21", "intDraw": "7", "intLoss": "7", "intGoalsFor": "60",
     "intGoalsAgainst": "30", "intGoalDifference": "30", "strForm": "WWD"},
]}
TSDB_PROXIMOS = {"events": [
    {"strHomeTeam": "Arsenal", "strAwayTeam": "Bayern Munich",
     "strLeague": "UEFA Champions League",
     "strTimestamp": "2027-01-19T21:00:00", "intHomeScore": None,
     "intAwayScore": None, "strStatus": "Not Started"}]}
TSDB_PASSADOS = {"results": [
    {"strHomeTeam": "Real Madrid", "strAwayTeam": "Liverpool",
     "strLeague": "UEFA Champions League",
     "strTimestamp": "2026-12-09T21:00:00", "intHomeScore": "2",
     "intAwayScore": "1", "strStatus": "Match Finished"}]}
TSDB_PALMEIRAS_PROXIMO = {"events": [
    {"strHomeTeam": "Capivariano", "strAwayTeam": "Palmeiras",
     "strLeague": "Brazilian Campeonato Paulista",
     "strTimestamp": "2027-01-10T21:00:00", "intHomeScore": None,
     "intAwayScore": None, "strStatus": "Not Started"},
    {"strHomeTeam": "Flamengo", "strAwayTeam": "Botafogo",
     "strLeague": "Brazilian Serie A",
     "strTimestamp": "2027-01-11T21:00:00", "intHomeScore": None,
     "intAwayScore": None, "strStatus": "Not Started"}]}
TSDB_PALMEIRAS_ULTIMO = {"results": [
    {"strHomeTeam": "Palmeiras", "strAwayTeam": "Mamelodi Sundowns",
     "strLeague": "FIFA Intercontinental Cup",
     "strTimestamp": "2026-12-12T21:00:00", "intHomeScore": "0",
     "intAwayScore": "0", "strStatus": "Match Finished"}]}

OPENFOOTBALL = {"name": "English Premier League 2026/27", "matches": [
    {"round": "Matchday 1", "date": "2026-08-15", "time": "16:00",
     "team1": "Arsenal FC", "team2": "Chelsea FC", "score": {"ft": [2, 0]}},
    {"round": "Matchday 1", "date": "2026-08-16", "time": "16:00",
     "team1": "Liverpool FC", "team2": "Arsenal FC", "score": {"ft": [1, 1]}},
    {"round": "Matchday 2", "date": "2026-12-20", "time": "16:00",
     "team1": "Chelsea FC", "team2": "Liverpool FC"},
]}

ESPN = {"events": [{
    "id": "704001", "date": "2026-12-13T14:00Z",
    "status": {"displayClock": "67'", "type": {"state": "in",
                                               "description": "In Progress"}},
    "competitions": [{"competitors": [
        {"homeAway": "home", "score": "2",
         "team": {"displayName": "Palmeiras", "shortDisplayName": "Palmeiras"}},
        {"homeAway": "away", "score": "1",
         "team": {"displayName": "Corinthians", "shortDisplayName": "Corinthians"}},
    ]}],
}]}

DW_RSS = """<?xml version="1.0" encoding="UTF-8"?>
<rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#"
         xmlns="http://purl.org/rss/1.0/" xmlns:dc="http://purl.org/dc/elements/1.1/">
 <item><title>Palmeiras vence e lidera o Brasileirão</title>
  <link>https://www.dw.com/pt-br/flamengo/a-1</link>
  <description>O Verdão fez 2 a 1 no campeonato brasileiro.</description>
  <dc:date>2026-12-13T12:00:00Z</dc:date></item>
 <item><title>Bolsa fecha em alta</title>
  <link>https://www.dw.com/pt-br/bolsa/a-2</link>
  <description>Mercado financeiro sem relação com esporte.</description>
  <dc:date>2026-12-13T11:00:00Z</dc:date></item>
</rdf:RDF>"""

GUARDIAN_RSS = """<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0"><channel><title>Football</title>
 <item><title>Champions League: Arsenal win again</title>
  <link>https://www.theguardian.com/football/2026/dec/13/arsenal</link>
  <description>Match report summary.</description>
  <pubDate>Sun, 13 Dec 2026 10:00:00 GMT</pubDate></item>
</channel></rss>"""

RSS_VAZIO = ('<?xml version="1.0"?><rss version="2.0"><channel>'
             '<title>vazio</title></channel></rss>')


class Resposta:
    def __init__(self, dados=None, texto="", status=200):
        self._dados = dados
        self.text = texto
        self.status_code = status

    def json(self):
        if self._dados is None:
            raise ValueError("sem json")
        return self._dados


class FootballTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.data_dir_antigo = store.DATA_DIR
        store.DATA_DIR = self.tmp.name
        self.http_antigo = football.http_get
        self.sleep_antigo = football.sleep
        football.sleep = lambda segundos: None
        self.env_antigo = {k: os.environ.get(k) for k in
                           ("GAMEHUB_FOOTBALL_DATA_TOKEN",
                            "GAMEHUB_FOOTBALL_LIVE_ESPN",
                            "GAMEHUB_COMMAND_TOKEN")}
        for chave in self.env_antigo:
            os.environ.pop(chave, None)
        football._last_fd_request = 0.0
        football._last_tsdb_request = 0.0
        football._last_manual_refresh = 0.0
        football._live_blocked_until = 0.0
        football._live_failures = 0
        football._refreshing = False
        football._carregar(force=True)
        self.chamadas = []

    def tearDown(self):
        football.http_get = self.http_antigo
        football.sleep = self.sleep_antigo
        store.DATA_DIR = self.data_dir_antigo
        for chave, valor in self.env_antigo.items():
            if valor is None:
                os.environ.pop(chave, None)
            else:
                os.environ[chave] = valor
        football._state = None
        football._favorites = None
        self.tmp.cleanup()

    def instalar_http(self, roteador):
        def http_get(url, headers=None, params=None):
            self.chamadas.append((url, headers or {}, params or {}))
            return roteador(url, headers or {}, params or {})
        football.http_get = http_get

    def roteador_fd(self, url, headers, params):
        if "rss.dw.com" in url:
            return Resposta(texto=DW_RSS)
        if "theguardian.com" in url:
            return Resposta(texto=GUARDIAN_RSS)
        if "/competitions/CL/matches" in url:
            return Resposta(FD_PARTIDAS)
        if "/competitions/CL/standings" in url:
            return Resposta(FD_CLASSIFICACAO)
        if "/competitions/CL/scorers" in url:
            return Resposta(FD_ARTILHARIA)
        if "/teams?name=" in url:
            return Resposta({"teams": [
                {"id": 1769, "name": "SE Palmeiras",
                 "shortName": "Palmeiras"}]})
        if "/teams/1769/matches" in url:
            return Resposta({"matches": [{
                "id": 21, "utcDate": "2027-01-10T21:00:00Z",
                "status": "TIMED",
                "competition": {"name": "Campeonato Paulista"},
                "homeTeam": {"shortName": "Capivariano"},
                "awayTeam": {"shortName": "Palmeiras"},
                "score": {"fullTime": {"home": None, "away": None}}}]})
        if url.endswith("/matches"):
            return Resposta({"matches": []})
        if url.endswith("/standings"):
            return Resposta({"standings": [{"type": "TOTAL", "table": []}]})
        if "/scorers" in url:
            return Resposta({"scorers": []})
        return Resposta(status=404)

    # ---- normalização -------------------------------------------------------

    def test_normalizacao_football_data(self):
        liga = football.LIGA_POR_CODIGO["CL"]
        partidas = football.normalizar_fd_partidas(FD_PARTIDAS, liga)
        self.assertEqual([p["status"] for p in partidas],
                         ["encerrado", "ao_vivo", "agendado", "adiado"])
        self.assertEqual(partidas[1]["minuto"], 67)
        self.assertIsNone(partidas[2]["placar_mandante"])
        self.assertEqual(partidas[0]["liga_nome"], "UEFA Champions League")
        tabela = football.aplicar_forma(
            football.normalizar_fd_classificacao(FD_CLASSIFICACAO, liga), partidas)
        self.assertEqual(tabela[0]["pontos"], 70)
        self.assertEqual(tabela[0]["forma"], ["V"])       # calculada dos resultados
        self.assertEqual(tabela[1]["forma"], ["D"])
        artilharia = football.normalizar_fd_artilharia(FD_ARTILHARIA, liga)
        self.assertEqual(artilharia[0]["jogador"], "Pedro")
        self.assertEqual(artilharia[0]["gols"], 18)

    def test_normalizacao_espn_e_openfootball(self):
        liga = football.LIGA_POR_CODIGO["PAL"]
        partidas = football.normalizar_espn(ESPN, liga)
        self.assertEqual(partidas[0]["status"], "ao_vivo")
        self.assertEqual(partidas[0]["minuto"], 67)
        self.assertEqual(partidas[0]["placar_mandante"], 2)
        self.assertEqual(partidas[0]["fonte"], "ESPN (fonte não oficial)")

        liga_pl = {"codigo": "PL", "nome": "Premier League"}
        partidas = football.normalizar_openfootball(OPENFOOTBALL, liga_pl)
        tabela = football.aplicar_forma(
            football.classificacao_dos_resultados(partidas), partidas)
        self.assertEqual(tabela[0]["time"], "Arsenal FC")
        self.assertEqual(tabela[0]["pontos"], 4)
        self.assertEqual(tabela[0]["forma"], ["V", "E"])

    # ---- coleta primária e fallback -----------------------------------------

    def test_refresh_com_token_usa_cabecalho_e_nao_vaza_token(self):
        os.environ["GAMEHUB_FOOTBALL_DATA_TOKEN"] = "token-de-teste"
        self.instalar_http(self.roteador_fd)
        resumo = football.refresh(now=AGORA, force=True)
        self.assertTrue(resumo["ok"])
        self.assertEqual(resumo["ligas_ok"], 2)
        cabecalhos = [h for url, h, _ in self.chamadas if "football-data" in url]
        self.assertTrue(cabecalhos)
        self.assertTrue(all(h.get("X-Auth-Token") == "token-de-teste"
                            for h in cabecalhos))
        dados = football.payload(now=AGORA)
        bsa = next(l for l in dados["ligas"] if l["codigo"] == "CL")
        self.assertTrue(bsa["disponivel"])
        self.assertEqual(bsa["fonte"], "football-data.org")
        self.assertTrue(bsa["artilharia_disponivel"])
        pal = next(l for l in dados["ligas"] if l["codigo"] == "PAL")
        self.assertTrue(pal["disponivel"])
        self.assertEqual(pal["proximas"][0]["liga_nome"],
                         "Campeonato Paulista")
        self.assertEqual([l["codigo"] for l in dados["ligas"]], ["CL", "PAL"])
        self.assertEqual(len(dados["ao_vivo"]), 1)
        self.assertTrue(dados["token_configurado"])
        self.assertNotIn("token-de-teste", json.dumps(dados))

    def test_fallback_thesportsdb_sem_token_so_champions_e_palmeiras(self):
        def roteador(url, headers, params):
            if "lookuptable" in url:
                return Resposta(texto="")  # tabela CL vazia na fonte real
            if "eventsnextleague" in url:
                return Resposta(TSDB_PROXIMOS)
            if "eventspastleague" in url:
                return Resposta(TSDB_PASSADOS)
            if "eventsround" in url:
                return Resposta({"events": []})
            if "eventsnext.php" in url:
                return Resposta(TSDB_PALMEIRAS_PROXIMO)
            if "eventslast.php" in url:
                return Resposta(TSDB_PALMEIRAS_ULTIMO)
            if "rss" in url or "theguardian" in url:
                return Resposta(texto=RSS_VAZIO)
            return Resposta(status=404)
        self.instalar_http(roteador)
        football.refresh(now=AGORA, force=True)
        dados = football.payload(now=AGORA)
        por_codigo = {l["codigo"]: l for l in dados["ligas"]}
        self.assertEqual(list(por_codigo), ["CL", "PAL"])
        self.assertTrue(por_codigo["CL"]["disponivel"])
        self.assertEqual(por_codigo["CL"]["fonte"], "TheSportsDB")
        self.assertEqual(por_codigo["CL"]["classificacao"], [])
        self.assertIn("indisponível",
                      por_codigo["CL"]["classificacao_motivo"])
        self.assertIsNone(por_codigo["CL"]["artilharia"])
        pal = por_codigo["PAL"]
        self.assertTrue(pal["disponivel"])
        self.assertEqual(pal["proximas"][0]["liga_nome"],
                         "Campeonato Paulista")
        self.assertEqual(pal["recentes"][0]["liga_nome"],
                         "Copa Intercontinental da FIFA")
        # Flamengo x Botafogo da fonte não entra: só Palmeiras.
        todos = dados["proximas"] + dados["recentes"]
        self.assertFalse(any(p["mandante"] == "Flamengo" for p in todos))
        self.assertFalse(dados["token_configurado"])
        self.assertEqual(dados["favoritos"],
                         [{"time": "Palmeiras", "liga": "PAL"}])

    def test_sem_fonte_indisponivel_honesto(self):
        self.instalar_http(lambda url, h, p: Resposta(status=500))
        football.refresh(now=AGORA, force=True)
        dados = football.payload(now=AGORA)
        self.assertTrue(all(not l["disponivel"] for l in dados["ligas"]))
        self.assertTrue(all(l["erro"] for l in dados["ligas"]))

    # ---- cache, idade e falha -----------------------------------------------

    def test_falha_mantem_ultimo_dado_bom_com_idade_e_selo(self):
        os.environ["GAMEHUB_FOOTBALL_DATA_TOKEN"] = "token-de-teste"
        self.instalar_http(self.roteador_fd)
        football.refresh(now=AGORA, force=True)
        self.assertTrue(Path(self.tmp.name, "football_cache.json").exists())

        self.instalar_http(lambda url, h, p: Resposta(status=503))
        football.refresh(now=AGORA + 3600, force=True)
        dados = football.payload(now=AGORA + 3600)
        bsa = next(l for l in dados["ligas"] if l["codigo"] == "CL")
        self.assertTrue(bsa["disponivel"])               # dado bom mantido
        self.assertTrue(bsa["desatualizado"])            # com selo
        self.assertEqual(bsa["idade_segundos"], 3600)
        self.assertEqual(len(bsa["recentes"]), 1)
        self.assertIn("503", bsa["erro"])

        football._carregar(force=True)                   # relê do disco
        dados = football.payload(now=AGORA + 3600)
        self.assertTrue(next(l for l in dados["ligas"]
                             if l["codigo"] == "CL")["disponivel"])

    def test_sem_dado_e_indisponivel_honesto(self):
        self.instalar_http(lambda url, h, p: Resposta(status=503))
        resumo = football.refresh(now=AGORA, force=True)
        self.assertFalse(resumo["ok"])
        dados = football.payload(now=AGORA)
        self.assertFalse(dados["ok"])
        self.assertTrue(all(not l["disponivel"] for l in dados["ligas"]))
        self.assertEqual(dados["ao_vivo"], [])
        self.assertEqual(dados["noticias"]["itens"], [])

    # ---- favoritos e notificações -------------------------------------------

    def test_favoritos_persistidos_e_padrao_palmeiras(self):
        self.assertEqual(football.favoritos(),
                         [{"time": "Palmeiras", "liga": "PAL"}])
        lista, ativo = football.alternar_favorito("Arsenal", "CL")
        self.assertTrue(ativo)
        self.assertIn({"time": "Arsenal", "liga": "CL"}, lista)
        self.assertTrue(Path(self.tmp.name, "football_favorites.json").exists())
        football._carregar(force=True)
        self.assertIn({"time": "Arsenal", "liga": "CL"}, football.favoritos())
        lista, ativo = football.alternar_favorito("Arsenal", "CL")
        self.assertFalse(ativo)
        # Remover o Palmeiras não o recria na releitura.
        football.alternar_favorito("Palmeiras", "PAL")
        football._carregar(force=True)
        self.assertEqual(football.favoritos(), [])

    def test_notificacao_de_gol_deduplicada_e_bump_so_quando_muda(self):
        os.environ["GAMEHUB_FOOTBALL_DATA_TOKEN"] = "token-de-teste"
        estado_jogo = {"status": "IN_PLAY", "home": 0, "away": 0}

        def roteador(url, headers, params):
            if "/competitions/CL/matches" in url:
                return Resposta({"matches": [{
                    "id": 9, "utcDate": "2026-12-13T14:00:00Z",
                    "status": estado_jogo["status"], "minute": 30,
                    "homeTeam": {"shortName": "Flamengo"},
                    "awayTeam": {"shortName": "Palmeiras"},
                    "score": {"fullTime": {"home": estado_jogo["home"],
                                           "away": estado_jogo["away"]}}}]})
            return self.roteador_fd(url, headers, params)
        self.instalar_http(roteador)

        with mock.patch.object(football.events, "bump") as bump:
            football.refresh(now=AGORA, force=True)       # semeia snapshot 0x0
            self.assertEqual(football.payload(now=AGORA)["notificacoes"], [])
            bumps_apos_primeira = bump.call_count
            football.refresh(now=AGORA + 60, force=True)  # nada mudou
            self.assertEqual(bump.call_count, bumps_apos_primeira)

            estado_jogo["home"] = 1                       # gol do favorito
            football.refresh(now=AGORA + 120, force=True)
            self.assertGreater(bump.call_count, bumps_apos_primeira)
            notificacoes = football.payload(now=AGORA + 120)["notificacoes"]
            self.assertEqual(len(notificacoes), 1)
            self.assertEqual(notificacoes[0]["tipo"], "gol")
            self.assertIn("Gol!", notificacoes[0]["texto"])

            football.refresh(now=AGORA + 180, force=True)  # mesmo placar
            notificacoes = football.payload(now=AGORA + 180)["notificacoes"]
            self.assertEqual(len(notificacoes), 1)         # deduplicada

            estado_jogo["status"] = "FINISHED"
            football.refresh(now=AGORA + 240, force=True)
            tipos = [n["tipo"] for n in
                     football.payload(now=AGORA + 240)["notificacoes"]]
            self.assertEqual(tipos, ["fim", "gol"])

    def test_notificacoes_desligadas_nao_geram_nem_repetem(self):
        football.definir_notificacoes(False)
        football._carregar(force=True)
        self.assertFalse(football.notificacoes_ligadas())
        football.definir_notificacoes(True)
        self.assertTrue(football.notificacoes_ligadas())

    # ---- ao vivo ESPN --------------------------------------------------------

    def test_live_desligado_por_padrao_nao_consulta_espn(self):
        os.environ["GAMEHUB_FOOTBALL_DATA_TOKEN"] = "token-de-teste"
        self.instalar_http(self.roteador_fd)
        football.refresh(now=AGORA, force=True)
        self.assertFalse(any("espn" in url for url, _, _ in self.chamadas))
        dados = football.payload(now=AGORA)
        self.assertFalse(dados["live_ativo"])
        self.assertIn("não oficial", dados["live_aviso"])
        self.assertNotIn("ESPN", football.panel_block(now=AGORA)["fonte"])

    def test_live_ligado_rotulado_e_backoff_em_403(self):
        os.environ["GAMEHUB_FOOTBALL_LIVE_ESPN"] = "1"
        modo = {"espn_status": 200}

        def roteador(url, headers, params):
            if "espn" in url:
                if modo["espn_status"] != 200:
                    return Resposta(status=modo["espn_status"])
                return Resposta(ESPN if "bra.1" in url else {"events": []})
            return Resposta(texto=RSS_VAZIO)
        self.instalar_http(roteador)
        football.refresh(now=AGORA, force=True)
        dados = football.payload(now=AGORA)
        self.assertTrue(dados["live_ativo"])
        self.assertIn("fonte não oficial", dados["live_rotulo"])
        self.assertEqual(len(dados["ao_vivo"]), 1)
        self.assertEqual(dados["ao_vivo"][0]["fonte"],
                         "ESPN (fonte não oficial)")

        modo["espn_status"] = 403
        football.refresh(now=AGORA + 60, escopo="live")
        chamadas_espn = sum(1 for url, _, _ in self.chamadas if "espn" in url)
        football.refresh(now=AGORA + 120, escopo="live")   # em backoff
        self.assertEqual(sum(1 for url, _, _ in self.chamadas if "espn" in url),
                         chamadas_espn)

    def test_intervalo_adaptativo(self):
        self.assertEqual(football.intervalo_proximo(AGORA),
                         football.INTERVALO_SEM_JOGO)
        estado = football._carregar()
        estado["ligas"]["PAL"] = {"partidas": [
            football._partida(football.LIGA_POR_CODIGO["PAL"], "Flamengo",
                              "Palmeiras", None, None, "agendado",
                              "2026-12-13T21:00:00Z", None, "teste")]}
        self.assertEqual(football.intervalo_proximo(AGORA),
                         football.INTERVALO_DIA_DE_JOGO)
        estado["ligas"]["PAL"]["partidas"][0]["status"] = "ao_vivo"
        # Live desligado: mesmo com jogo ao vivo na fonte atrasada, 30 min.
        self.assertEqual(football.intervalo_proximo(AGORA),
                         football.INTERVALO_DIA_DE_JOGO)
        os.environ["GAMEHUB_FOOTBALL_LIVE_ESPN"] = "1"
        self.assertEqual(football.intervalo_proximo(AGORA),
                         football.INTERVALO_LIVE)

    # ---- notícias -------------------------------------------------------------

    def test_noticias_dw_filtrada_e_guardian(self):
        def roteador(url, headers, params):
            if "rss.dw.com" in url:
                return Resposta(texto=DW_RSS)
            if "theguardian.com" in url:
                return Resposta(texto=GUARDIAN_RSS)
            return Resposta(status=404)
        self.instalar_http(roteador)
        football.refresh(now=AGORA, force=True, escopo="noticias")
        itens = football.payload(now=AGORA)["noticias"]["itens"]
        titulos = [i["titulo"] for i in itens]
        self.assertIn("Palmeiras vence e lidera o Brasileirão", titulos)
        self.assertIn("Champions League: Arsenal win again", titulos)
        self.assertNotIn("Bolsa fecha em alta", titulos)   # filtro DW
        self.assertTrue(all(i["link"].startswith("https://") for i in itens))
        self.assertEqual({i["fonte"] for i in itens},
                         {"DW Brasil", "The Guardian"})

    # ---- blueprint e painel ---------------------------------------------------

    def test_blueprint_via_test_client(self):
        app = Flask(__name__)
        app.register_blueprint(football.bp)
        cliente = app.test_client()

        resposta = cliente.get("/api/football")
        self.assertEqual(resposta.status_code, 200)
        self.assertIn("ligas", resposta.get_json())

        resposta = cliente.post("/api/football/favorites",
                                json={"time": "Arsenal", "liga": "CL"})
        self.assertTrue(resposta.get_json()["favorito"])
        resposta = cliente.post("/api/football/favorites",
                                json={"time": "Flamengo", "liga": "BSA"})
        self.assertEqual(resposta.status_code, 400)

        resposta = cliente.post("/api/football/notifications",
                                json={"ligadas": False})
        self.assertFalse(resposta.get_json()["notificacoes_ligadas"])

        with mock.patch.object(football, "refresh",
                               return_value={"ok": True}) as refresh:
            resposta = cliente.post("/api/football/refresh", json={})
            self.assertEqual(resposta.status_code, 200)
            self.assertTrue(resposta.get_json()["iniciado"])
            for _ in range(50):
                if refresh.called:
                    break
                time.sleep(0.02)
            self.assertTrue(refresh.called)
            resposta = cliente.post("/api/football/refresh", json={})
            self.assertEqual(resposta.status_code, 429)   # trava de intervalo

    def test_token_de_comando_cobre_football_sem_barrar_get(self):
        self.assertIn("/api/football", command_token.COMMAND_PREFIXES)
        os.environ["GAMEHUB_COMMAND_TOKEN"] = "segredo-de-teste"
        app = Flask(__name__)
        with app.test_request_context("/api/football", method="GET"):
            self.assertIsNone(command_token.check())
        with app.test_request_context("/api/football/favorites", method="POST"):
            resposta, status = command_token.check()
            self.assertEqual(status, 401)
        with app.test_request_context(
                "/api/football/favorites", method="POST",
                headers={"X-GameHub-Token": "segredo-de-teste"}):
            self.assertIsNone(command_token.check())

    def test_panel_block_limitado_e_sem_segundos_volateis(self):
        liga = football.LIGA_POR_CODIGO["CL"]
        partidas = []
        for i in range(6):
            partidas.append(football._partida(
                liga, f"Casa {i}", f"Fora {i}", 1, 0, "ao_vivo",
                "2026-12-13T14:00:00Z", 50 + i, "teste"))
            partidas.append(football._partida(
                liga, f"Recente {i}", f"Visitante {i}", 2, 1, "encerrado",
                f"2026-12-{12 - i:02d}T21:00:00Z", None, "teste"))
            partidas.append(football._partida(
                liga, f"Futuro {i}", f"Rival {i}", None, None, "agendado",
                f"2026-12-{14 + i:02d}T21:00:00Z", None, "teste"))
        football.alternar_favorito("Futuro 5", "CL")   # favorito por último no relógio
        estado = football._carregar()
        estado["ligas"]["CL"] = {
            "fonte": "football-data.org", "partidas": partidas,
            "classificacao": [
                {"posicao": i + 1, "time": f"Time {i}", "pontos": 70 - i,
                 "jogos": 35, "vitorias": 20, "empates": 5, "derrotas": 10,
                 "gols_pro": 50, "gols_contra": 30, "saldo": 20,
                 "forma": ["V", "E"]} for i in range(10)],
            "artilharia": [], "atualizado_em": AGORA - 600,
            "desatualizado": False, "erro": ""}
        estado["notificacoes"] = [{"id": "x", "tipo": "gol", "liga": "CL",
                                   "mandante": "Casa", "visitante": "Fora",
                                   "texto": "Gol! Casa 1 x 0 Fora",
                                   "criado_em": AGORA - 300}]
        bloco = football.panel_block(now=AGORA)
        self.assertTrue(bloco["ok"])
        self.assertEqual(bloco["at"], AGORA - 600)
        self.assertEqual(bloco["idade_min"], 10)
        self.assertNotIn("idade_segundos", bloco)
        self.assertEqual(len(bloco["ao_vivo"]), 3)
        self.assertEqual(len(bloco["proximos"]), 4)
        self.assertEqual(bloco["proximos"][0]["mandante"], "Futuro 5")
        self.assertTrue(bloco["proximos"][0]["favorito"])
        self.assertEqual(len(bloco["recentes"]), 3)
        self.assertEqual(bloco["classificacao"]["liga"], "UEFA Champions League")
        self.assertEqual(len(bloco["classificacao"]["linhas"]), 5)
        self.assertEqual(bloco["notificacao"]["tipo"], "gol")
        self.assertEqual(bloco["fonte"], "football-data.org")
        # Aliases que o firmware da Guition lê (PanelParse.h).
        self.assertEqual(bloco["live"], bloco["ao_vivo"])
        self.assertEqual(bloco["next"], bloco["proximos"])
        self.assertEqual(bloco["recent"], bloco["recentes"])
        self.assertEqual(bloco["source"], bloco["fonte"])
        self.assertEqual(bloco["standings"]["league"], "UEFA Champions League")
        self.assertEqual(bloco["standings"]["rows"][0]["team"], "Time 0")
        self.assertEqual(bloco["notification"]["text"],
                         "Gol! Casa 1 x 0 Fora")
        self.assertEqual(bloco["proximos"][0]["home"], "Futuro 5")
        self.assertTrue(bloco["proximos"][0]["favorite"])
        self.assertGreater(bloco["proximos"][0]["start"], AGORA)
        self.assertEqual(bloco["ao_vivo"][0]["status"], "ao vivo")


if __name__ == "__main__":
    unittest.main()
