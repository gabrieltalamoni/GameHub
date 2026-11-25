# GameHub (Raspberry Pi) - busca de dados das plataformas
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Cada função recebe a configuração e devolve (perfil, jogos, conquistas).
# Em erro, o perfil vem com ok=False e uma mensagem em português; o chamador
# mantém na tela os dados anteriores daquela plataforma.

import base64
import calendar
import hashlib
import json
import logging
import os
import re
import secrets
import socket
import struct
import threading
import time
from datetime import datetime, timezone
from urllib.parse import quote, urlencode

import requests

import store

log = logging.getLogger("gamehub")
http = requests.Session()
http.headers["User-Agent"] = "GameHub/2.0 (Raspberry Pi)"
TIMEOUT = 20


class FetchError(Exception):
    pass


def profile(configured=True):
    return {"configured": configured, "ok": False, "error": "", "name": "", "avatar": "",
            "now_playing": "", "presence": "", "now_img": "", "now_wide": False,
            "stat_a": "", "stat_b": ""}


def game(pf, title, **kw):
    g = {"platform": pf, "title": title, "subtitle": "", "img": "", "wide": False,
         "last_played": 0, "play_min": 0, "play2w_min": 0, "achieved": -1, "total": -1}
    g.update(kw)
    return g


def ach(pf, title, **kw):
    a = {"platform": pf, "title": title, "desc": "", "game": "", "game_title": "", "img": "",
         "unlocked": 0, "points": 0, "hardcore": False, "kind": ""}
    a.update(kw)
    return a


def parse_time(s):
    """'2024-05-01 18:22:10', '2024-05-01T18:22:10.123Z' (UTC) -> epoch."""
    if not s:
        return 0
    m = re.match(r"(\d+)-(\d+)-(\d+)[T ](\d+):(\d+):(\d+)", s)
    if not m:
        return 0
    return calendar.timegm(tuple(int(x) for x in m.groups()) + (0, 0, 0))


def iso_minutes(s):
    """'PT12H34M56S' / 'P1DT2H' -> minutos."""
    if not s:
        return 0
    d = re.search(r"(\d+)D", s)
    t = s.split("T", 1)[1] if "T" in s else ""
    h = re.search(r"(\d+)H", t)
    m = re.search(r"(\d+)M", t)
    return (int(d.group(1)) * 1440 if d else 0) + (int(h.group(1)) * 60 if h else 0) + (int(m.group(1)) if m else 0)


def get_json(url, **kw):
    r = http.get(url, timeout=TIMEOUT, **kw)
    if r.status_code != 200:
        raise FetchError(r.status_code)
    return r.json()


# ---------------------------------------------------------------------------
#  Steam (API oficial)
# ---------------------------------------------------------------------------

STEAM = "https://api.steampowered.com"
_steam_resolved = {}


def steam_header(appid):
    return f"https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/{appid}/header.jpg"


def steam(cfg):
    key, sid = cfg["steam_key"], cfg["steam_id"].strip().rstrip("/")
    p = profile(bool(key and sid))
    if not p["configured"]:
        return p, [], []
    try:
        if "/profiles/" in sid:
            sid = sid.split("/profiles/")[1]
        elif "/id/" in sid:
            sid = sid.split("/id/")[1]
        if not (sid.isdigit() and len(sid) == 17):
            if sid not in _steam_resolved:
                j = get_json(f"{STEAM}/ISteamUser/ResolveVanityURL/v1/", params={"key": key, "vanityurl": sid})
                if j["response"].get("success") != 1:
                    p["error"] = "Perfil Steam não encontrado"
                    return p, [], []
                _steam_resolved[sid] = j["response"]["steamid"]
            sid = _steam_resolved[sid]

        pl = get_json(f"{STEAM}/ISteamUser/GetPlayerSummaries/v2/", params={"key": key, "steamids": sid})
        pl = pl["response"]["players"][0]
        p["name"] = pl.get("personaname", "")
        p["avatar"] = pl.get("avatarfull", "")
        p["now_playing"] = pl.get("gameextrainfo", "")
        if pl.get("gameid"):
            p["now_img"], p["now_wide"] = steam_header(pl["gameid"]), True
        if pl.get("communityvisibilitystate") != 3:
            p["error"] = "Perfil Steam está privado"
            return p, [], []

        j = get_json(f"{STEAM}/IPlayerService/GetOwnedGames/v1/",
                     params={"key": key, "steamid": sid, "include_appinfo": 1, "include_played_free_games": 1})
        owned = j["response"].get("games")
        if owned is None:
            p["error"] = "Detalhes de jogos da Steam estão privados"
            return p, [], []
        total = sum(o.get("playtime_forever", 0) for o in owned)
        two = sum(o.get("playtime_2weeks", 0) for o in owned)
        games = [game("steam", o["name"], appid=o["appid"], img=steam_header(o["appid"]), wide=True,
                      last_played=o.get("rtime_last_played", 0), play_min=o.get("playtime_forever", 0),
                      play2w_min=o.get("playtime_2weeks", 0))
                 for o in owned if o.get("rtime_last_played")]
        games.sort(key=lambda g: -g["last_played"])
        games = games[:20]
        p["stat_a"] = f"{len(owned)} jogos  |  {total // 60} h jogadas"
        p["stat_b"] = f"{two // 60} h {two % 60} min nas últimas 2 semanas"

        achs = []
        for g in games[:8]:
            r = http.get(f"{STEAM}/ISteamUserStats/GetPlayerAchievements/v1/", timeout=TIMEOUT,
                         params={"key": key, "steamid": sid, "appid": g["appid"], "l": "brazilian"})
            if r.status_code != 200:
                continue   # jogo sem conquistas responde 400
            lst = r.json().get("playerstats", {}).get("achievements") or []
            got = [a for a in lst if a.get("achieved") == 1]
            g["achieved"], g["total"] = len(got), len(lst)
            for a in got:
                achs.append(ach("steam", a.get("name") or a["apiname"], desc=a.get("description", ""),
                                game=g["title"], game_title=g["title"], unlocked=a.get("unlocktime", 0),
                                api=a["apiname"], appid=g["appid"]))
        achs.sort(key=lambda a: -a["unlocked"])
        achs = achs[:40]
        for appid in {a["appid"] for a in achs}:
            try:
                sch = get_json(f"{STEAM}/ISteamUserStats/GetSchemaForGame/v2/", params={"key": key, "appid": appid})
                icons = {x["name"]: x.get("icon", "") for x in
                         sch.get("game", {}).get("availableGameStats", {}).get("achievements", [])}
                for a in achs:
                    if a["appid"] == appid:
                        a["img"] = icons.get(a["api"], "")
            except Exception:
                pass
        p["ok"] = True
        return p, games, achs
    except FetchError as e:
        p["error"] = "Chave da Steam recusada" if e.args[0] == 403 else f"Steam fora do ar ({e.args[0]})"
    except Exception as e:
        p["error"] = f"Erro na Steam: {e.__class__.__name__}"
    return p, [], []


# ---------------------------------------------------------------------------
#  RetroAchievements (API oficial)
# ---------------------------------------------------------------------------

RA = "https://retroachievements.org/API/"
RA_MEDIA = "https://media.retroachievements.org"


def retro(cfg):
    user, key = cfg["ra_user"], cfg["ra_key"]
    p = profile(bool(user and key))
    if not p["configured"]:
        return p, [], []
    auth = {"u": user, "y": key}
    try:
        j = get_json(RA + "API_GetUserProfile.php", params=auth)
        p["name"] = j.get("User", user)
        p["avatar"] = RA_MEDIA + (j.get("UserPic") or "")
        p["presence"] = j.get("RichPresenceMsg") or ""
        p["stat_a"] = f"{j.get('TotalPoints', 0)} pontos hardcore  |  {j.get('TotalTruePoints', 0)} RetroPoints"
        try:
            r = get_json(RA + "API_GetUserRankAndScore.php", params=auth)
            if r.get("Rank"):
                p["stat_b"] = f"Posição #{r['Rank']} de {r.get('TotalRanked', '?')}"
        except Exception:
            pass
        lst = get_json(RA + "API_GetUserRecentlyPlayedGames.php", params={**auth, "c": 20})
        games = []
        for o in lst:
            games.append(game("ra", o["Title"], subtitle=o.get("ConsoleName", ""),
                              img=RA_MEDIA + (o.get("ImageIcon") or ""), last_played=parse_time(o.get("LastPlayed")),
                              total=o.get("NumPossibleAchievements") or 0,
                              achieved=max(o.get("NumAchieved") or 0, o.get("NumAchievedHardcore") or 0)))
        if games and time.time() - games[0]["last_played"] < 15 * 60:
            p["now_playing"] = f"{games[0]['title']} ({games[0]['subtitle']})"
            p["now_img"] = games[0]["img"]
        achs = []
        for o in get_json(RA + "API_GetUserRecentAchievements.php", params={**auth, "m": 525600}):
            achs.append(ach("ra", o["Title"], desc=o.get("Description", ""),
                            game=f"{o.get('GameTitle', '')} ({o.get('ConsoleName', '')})",
                            game_title=o.get("GameTitle", ""), img=RA_MEDIA + (o.get("BadgeURL") or ""),
                            unlocked=parse_time(o.get("Date")), points=o.get("Points", 0),
                            hardcore=o.get("HardcoreMode") in (1, True, "1")))
        p["ok"] = True
        return p, games, achs
    except FetchError as e:
        p["error"] = "Usuário ou chave do RA incorretos" if e.args[0] in (401, 403) else f"RetroAchievements fora do ar ({e.args[0]})"
    except Exception as e:
        p["error"] = f"Erro no RA: {e.__class__.__name__}"
    return p, [], []


# ---------------------------------------------------------------------------
#  Xbox (OpenXBL, plano grátis: 150 pedidos/hora)
# ---------------------------------------------------------------------------

XBL = "https://xbl.io/api/v2"
_xbox_cache = {"t": 0, "data": None}
XBOX_MIN_INTERVAL = 15 * 60


def _xbl(url, key):
    r = http.get(XBL + url, timeout=TIMEOUT,
                 headers={"X-Authorization": key, "Accept": "application/json", "Accept-Language": "pt-BR"})
    if r.status_code != 200:
        raise FetchError(r.status_code)
    j = r.json()
    if isinstance(j, dict) and "content" in j:   # às vezes vem embrulhado
        j = j["content"]
    if isinstance(j, dict) and "limitType" in j:
        raise FetchError(429)
    return j


def xbox(cfg):
    key = cfg["xbl_key"]
    p = profile(bool(key))
    if not p["configured"]:
        return p, [], []
    if _xbox_cache["data"] and time.time() - _xbox_cache["t"] < XBOX_MIN_INTERVAL:
        return _xbox_cache["data"]
    try:
        acc = _xbl("/account", key)["profileUsers"][0]
        xuid = acc["id"]
        st = {s["id"]: s["value"] for s in acc.get("settings", [])}
        p["name"] = st.get("Gamertag", "")
        p["avatar"] = (st.get("GameDisplayPicRaw", "").replace("http://", "https://") + "&w=208&h=208&format=png") \
            if st.get("GameDisplayPicRaw") else ""
        p["stat_a"] = f"{st.get('Gamerscore', '?')} de Gamerscore"
        hist = _xbl("/player/titleHistory", key).get("titles", [])
        p["stat_b"] = f"{len(hist)} jogos e apps no histórico"
        games = []
        for t in hist:
            if t.get("type", "Game") != "Game":
                continue
            a = t.get("achievement") or {}
            g = game("xbox", t["name"], appid=t.get("titleId"), img=(t.get("displayImage") or "").replace("http://", "https://"),
                     last_played=parse_time((t.get("titleHistory") or {}).get("lastTimePlayed")))
            if a.get("totalAchievements"):
                g["achieved"], g["total"] = a.get("currentAchievements", 0), a["totalAchievements"]
            elif a.get("totalGamerscore"):
                g["achieved"], g["total"] = a.get("currentGamerscore", 0), a["totalGamerscore"]
            if a.get("totalGamerscore"):
                g["subtitle"] = f"{a.get('currentGamerscore', 0)} / {a['totalGamerscore']} G"
            games.append(g)
            if len(games) >= 20:
                break
        try:
            pres = _xbl(f"/{xuid}/presence", key)
            pres = pres[0] if isinstance(pres, list) else pres
            for d in pres.get("devices", []):
                for t in d.get("titles", []):
                    if t.get("name") and t["name"] not in ("Home", "Início") and t.get("placement") != "Background":
                        p["now_playing"] = t["name"]
                        p["now_img"] = next((g["img"] for g in games if g["title"] == t["name"]), "")
        except Exception:
            pass
        achs = []
        for g in [g for g in games if g["achieved"] > 0][:3]:
            try:
                lst = _xbl(f"/achievements/player/{xuid}/{g['appid']}", key).get("achievements", [])
            except FetchError:
                continue
            for a in lst:
                if a.get("progressState") != "Achieved":
                    continue
                rw = (a.get("rewards") or [{}])[0]
                img = ((a.get("mediaAssets") or [{}])[0].get("url") or "")
                achs.append(ach("xbox", a.get("name", ""), desc=a.get("description", ""), game=g["title"],
                                game_title=g["title"], img=img,
                                unlocked=parse_time((a.get("progression") or {}).get("timeUnlocked")),
                                points=int(rw.get("value", 0)) if rw.get("type") == "Gamerscore" else 0))
        p["ok"] = True
        _xbox_cache.update(t=time.time(), data=(p, games, achs))
        return p, games, achs
    except FetchError as e:
        c = e.args[0]
        p["error"] = ("Chave do OpenXBL recusada" if c in (401, 403) else
                      "Limite de pedidos do OpenXBL; volta em até 1 h" if c == 429 else f"Xbox fora do ar ({c})")
    except Exception as e:
        p["error"] = f"Erro no Xbox: {e.__class__.__name__}"
    return p, [], []


# ---------------------------------------------------------------------------
#  PlayStation (mesmos serviços do app PlayStation; entrada: código npsso)
# ---------------------------------------------------------------------------

PSN_AUTH = "https://ca.account.sony.com/api/authz/v3/oauth"
PSN_API = "https://m.np.playstation.com/api"
PSN_BASIC = "Basic MDk1MTUxNTktNzIzNy00MzcwLTliNDAtMzgwNmU2N2MwODkxOnVjUGprYTV0bnRCMktxc1A="
PSN_REDIRECT = "com.scee.psxandroid.scecompcall://redirect"
PSN_SCOPE = "psn:mobile.v2.core psn:clientapp"
_psn = {"access": "", "exp": 0}
TROPHY_PT = {"platinum": "Platina", "gold": "Ouro", "silver": "Prata", "bronze": "Bronze"}


def _psn_token(data):
    r = http.post(PSN_AUTH + "/token", data=data, timeout=TIMEOUT,
                  headers={"Authorization": PSN_BASIC})
    if r.status_code != 200:
        return False
    j = r.json()
    _psn["access"], _psn["exp"] = j["access_token"], time.time() + j.get("expires_in", 3600) - 120
    if j.get("refresh_token"):
        tag = hashlib.sha256(_psn["npsso"].encode()).hexdigest()[:16]
        store.save_json("psn_token.json", {"tag": tag, "refresh": j["refresh_token"]}, private=True)
    return True


def _psn_login(npsso):
    if _psn["access"] and time.time() < _psn["exp"]:
        return
    _psn["npsso"] = npsso
    tag = hashlib.sha256(npsso.encode()).hexdigest()[:16]
    saved = store.load_json("psn_token.json", {})
    if saved.get("tag") == tag and _psn_token({"refresh_token": saved["refresh"], "grant_type": "refresh_token",
                                               "scope": PSN_SCOPE, "token_format": "jwt"}):
        return
    r = http.get(PSN_AUTH + "/authorize", allow_redirects=False, timeout=TIMEOUT,
                 headers={"Cookie": "npsso=" + npsso},
                 params={"access_type": "offline", "client_id": "09515159-7237-4370-9b40-3806e67c0891",
                         "redirect_uri": PSN_REDIRECT, "response_type": "code", "scope": PSN_SCOPE})
    m = re.search(r"[?&]code=([^&]+)", r.headers.get("Location", ""))
    if not m:
        raise FetchError("npsso")
    if not _psn_token({"code": m.group(1), "redirect_uri": PSN_REDIRECT,
                       "grant_type": "authorization_code", "token_format": "jwt"}):
        raise FetchError("login")


def _psn_get(path):
    r = http.get(PSN_API + path, timeout=TIMEOUT,
                 headers={"Authorization": "Bearer " + _psn["access"], "Accept-Language": "pt-BR"})
    if r.status_code == 401:
        _psn["access"] = ""
    if r.status_code != 200:
        raise FetchError(r.status_code)
    return r.json()


def psn(cfg):
    npsso = cfg["psn_npsso"]
    p = profile(bool(npsso))
    if not p["configured"]:
        return p, [], []
    try:
        _psn_login(npsso)
        s = _psn_get("/trophy/v1/users/me/trophySummary")
        acc = s.get("accountId", "")
        e = s.get("earnedTrophies", {})
        p["stat_a"] = f"Nível {s.get('trophyLevel', '?')}  |  {e.get('platinum', 0)} platinas"
        p["stat_b"] = f"{e.get('gold', 0)} ouro · {e.get('silver', 0)} prata · {e.get('bronze', 0)} bronze"
        try:
            pr = _psn_get(f"/userProfile/v1/internal/users/{acc}/profiles")
            p["name"] = pr.get("onlineId", "")
            if pr.get("avatars"):
                p["avatar"] = pr["avatars"][-1]["url"]
        except FetchError:
            p["name"] = "PlayStation"
        lst = _psn_get("/gamelist/v2/users/me/titles?categories=ps4_game,ps5_native_game&limit=20&offset=0")
        games = [game("psn", t["name"], subtitle="PS5" if t.get("category") == "ps5_native_game" else "PS4",
                      img=t.get("imageUrl", ""), last_played=parse_time(t.get("lastPlayedDateTime")),
                      play_min=iso_minutes(t.get("playDuration")))
                 for t in lst.get("titles", [])]
        try:
            bp = _psn_get(f"/userProfile/v1/internal/users/{acc}/basicPresences?type=primary")["basicPresence"]
            gi = (bp.get("gameTitleInfoList") or [{}])[0]
            if gi.get("titleName"):
                p["now_playing"], p["now_img"] = gi["titleName"], gi.get("conceptIconUrl", "")
        except Exception:
            pass
        tt = _psn_get("/trophy/v1/users/me/trophyTitles?limit=20").get("trophyTitles", [])
        recent = []
        for t in tt:
            earned = sum(t.get("earnedTrophies", {}).values())
            defined = sum(t.get("definedTrophies", {}).values())
            for g in games:
                if g["title"].lower() == t["trophyTitleName"].lower():
                    g["achieved"], g["total"] = earned, defined
            if earned and len(recent) < 3:
                recent.append(t)
        achs = []
        for t in recent:
            q = f"/trophyGroups/all/trophies?npServiceName={t['npServiceName']}"
            try:
                mine = _psn_get(f"/trophy/v1/users/me/npCommunicationIds/{t['npCommunicationId']}{q}")["trophies"]
                defs = {d["trophyId"]: d for d in
                        _psn_get(f"/trophy/v1/npCommunicationIds/{t['npCommunicationId']}{q}")["trophies"]}
            except FetchError:
                continue
            for m in mine:
                if not m.get("earned"):
                    continue
                d = defs.get(m["trophyId"], {})
                achs.append(ach("psn", d.get("trophyName", ""), desc=d.get("trophyDetail", ""),
                                game=f"{t['trophyTitleName']} · {TROPHY_PT.get(m.get('trophyType'), 'Bronze')}",
                                game_title=t["trophyTitleName"], img=d.get("trophyIconUrl", ""),
                                unlocked=parse_time(m.get("earnedDateTime")), kind=m.get("trophyType", "")))
        achs.sort(key=lambda a: -a["unlocked"])
        p["ok"] = True
        return p, games, achs[:40]
    except FetchError as e:
        c = e.args[0]
        p["error"] = ("Código npsso expirou: gere outro na página de configuração" if c == "npsso" else
                      "Login PSN falhou" if c == "login" else f"PSN fora do ar ({c})")
    except Exception as e:
        p["error"] = f"Erro na PSN: {e.__class__.__name__}"
    return p, [], []


# ---------------------------------------------------------------------------
#  Switch 1 (desbloqueado): SwitchPresence-Rewritten, TCP 0xCAFE
# ---------------------------------------------------------------------------

SW1_PORT = 0xCAFE
sw1 = {"now": "", "id": 0, "online": False, "games": store.load_json("sw1_games.json", [])}
sw1_changed = threading.Event()
# Menus de homebrew aparecem como "jogo" na presença, mas não são jogos.
SW1_IGNORE = {"hbmenu", "nx-hbmenu", "hbloader"}


def sw1_icon(pid):
    return f"https://tinfoil.media/ti/{pid:016X}/256/256/"


def _sw1_touch(title, pid, add_min):
    for g in sw1["games"]:
        if g["id"] == pid:
            g.update(title=title, last=int(time.time()), minutes=g["minutes"] + add_min)
            break
    else:
        sw1["games"].append({"title": title, "id": pid, "last": int(time.time()), "minutes": add_min})
    sw1["games"].sort(key=lambda g: -g["last"])
    del sw1["games"][30:]
    store.save_json("sw1_games.json", sw1["games"])


def _sw1_set(title, pid):
    with store.lock:
        if title == sw1["now"]:
            return
        sw1["now"], sw1["id"] = title, pid
        if title:
            _sw1_touch(title, pid, 0)
    log.info("[SWITCH1] %s", title or "nenhum jogo aberto")
    sw1_changed.set()


def switch1_loop(get_ip):
    """Fica conectado ao Switch 1 e acompanha o jogo aberto (roda numa thread)."""
    last_minute = time.time()
    while True:
        ip = get_ip()
        if not ip:
            time.sleep(10)
            continue
        try:
            with socket.create_connection((ip, SW1_PORT), timeout=5) as s:
                sw1["online"] = True
                s.settimeout(10)
                buf = b""
                while True:
                    chunk = s.recv(4096)
                    if not chunk:
                        break
                    buf += chunk
                    while len(buf) >= 628:
                        pkt, buf = buf[:628], buf[628:]
                        magic, pid = struct.unpack("<QQ", pkt[:16])
                        if magic != 0xFFAADD23:
                            raise OSError("pacote inválido")
                        name = pkt[16:].split(b"\0", 1)[0].decode("utf-8", "replace")
                        _sw1_set("" if pid == 0 or name == "SNULL" or name.lower() in SW1_IGNORE else name, pid)
                    if time.time() - last_minute >= 60:
                        last_minute = time.time()
                        with store.lock:
                            if sw1["now"]:
                                _sw1_touch(sw1["now"], sw1["id"], 1)
        except OSError:
            pass
        sw1["online"] = False
        _sw1_set("", 0)
        time.sleep(20)


def switch1(cfg):
    p = profile(bool(cfg["sw1_ip"]))
    if not p["configured"]:
        return p, [], []
    with store.lock:
        p["name"] = "Switch 1"
        p["now_playing"] = sw1["now"]
        p["now_img"] = sw1_icon(sw1["id"]) if sw1["now"] else ""
        games = [game("sw1", g["title"], img=sw1_icon(g["id"]), last_played=g["last"], play_min=g["minutes"])
                 for g in sw1["games"] if g["title"].lower() not in SW1_IGNORE]
    p["stat_a"] = "Conectado" if sw1["online"] else "Desligado ou fora da rede"
    p["stat_b"] = f"{len(games)} jogos  |  {sum(g['play_min'] for g in games) // 60} h registradas"
    p["ok"] = True
    return p, games, []


# ---------------------------------------------------------------------------
#  Switch 2: Controle Parental da Nintendo
# ---------------------------------------------------------------------------

NX_CLIENT = "54789befb391a838"
NX_REDIRECT = "npf54789befb391a838://auth"
NX_ACCOUNTS = "https://accounts.nintendo.com/connect/1.0.0"
NX_MOON = "https://app.lp1.znma.srv.nintendo.net"
NX_SCOPES = ("openid user moonUser:administration moonDevice:create moonOwnedDevice:administration "
             "moonParentalControlSetting moonParentalControlSetting:update moonParentalControlSettingState "
             "moonPairingState moonSmartDevice:administration moonDailySummary moonMonthlySummary")
_nx = {"verifier": "", "id_token": "", "exp": 0, "nick": ""}


def _b64url(b):
    return base64.urlsafe_b64encode(b).rstrip(b"=").decode()


def nx_login_url():
    _nx["verifier"] = _b64url(secrets.token_bytes(32))
    challenge = _b64url(hashlib.sha256(_nx["verifier"].encode()).digest())
    return NX_ACCOUNTS + "/authorize?" + urlencode({
        "state": _b64url(secrets.token_bytes(32)), "redirect_uri": NX_REDIRECT, "client_id": NX_CLIENT,
        "scope": NX_SCOPES, "response_type": "session_token_code",
        "session_token_code_challenge": challenge, "session_token_code_challenge_method": "S256",
        "theme": "login_form"}, quote_via=quote)


def nx_finish_login(pasted):
    """Recebe o link copiado do botão 'Selecionar esta pessoa'. Devolve (token, erro)."""
    m = re.search(r"session_token_code=([^&]+)", pasted)
    if not m:
        return "", "O link colado não tem o código de login"
    if not _nx["verifier"]:
        return "", "Toque de novo em 'Entrar na conta Nintendo' e repita"
    r = http.post(NX_ACCOUNTS + "/api/session_token", timeout=TIMEOUT,
                  data={"client_id": NX_CLIENT, "session_token_code": m.group(1),
                        "session_token_code_verifier": _nx["verifier"]})
    if r.status_code != 200 or "session_token" not in r.json():
        return "", f"A Nintendo recusou o login ({r.status_code}). Gere o link de novo."
    _nx["verifier"], _nx["id_token"] = "", ""
    return r.json()["session_token"], ""


def _moon_headers():
    return {"Authorization": "Bearer " + _nx["id_token"],
            "User-Agent": "moon_ANDROID/2.6.0 (com.nintendo.znma; build:700; ANDROID 34)",
            "X-Moon-App-Id": "com.nintendo.znma", "X-Moon-Os": "ANDROID", "X-Moon-Os-Version": "34",
            "X-Moon-Model": "Pixel 4 XL", "X-Moon-App-Display-Version": "2.6.0",
            "X-Moon-App-Internal-Version": "700", "X-Moon-TimeZone": "America/Sao_Paulo",
            "X-Moon-Os-Language": "pt-BR", "X-Moon-App-Language": "pt-BR", "Accept": "application/json"}


def switch2(cfg):
    """Devolve (perfil, jogos, conquistas, linhas_diarias)."""
    tok = cfg["nx_session"]
    p = profile(bool(tok))
    if not p["configured"]:
        return p, [], [], []
    try:
        if not _nx["id_token"] or time.time() > _nx["exp"]:
            r = http.post(NX_ACCOUNTS + "/api/token", timeout=TIMEOUT, json={
                "client_id": NX_CLIENT, "session_token": tok,
                "grant_type": "urn:ietf:params:oauth:grant-type:jwt-bearer-session-token"})
            if r.status_code != 200:
                p["error"] = ("Login da Nintendo expirou: entre de novo na configuração"
                              if r.status_code in (400, 401) else f"Nintendo fora do ar ({r.status_code})")
                return p, [], [], []
            j = r.json()
            _nx["id_token"], _nx["exp"] = j["id_token"], time.time() + j.get("expires_in", 900) - 60
            try:
                me = get_json("https://api.accounts.nintendo.com/2.0.0/users/me",
                              headers={"Authorization": "Bearer " + j["access_token"]})
                _nx["nick"] = me.get("nickname", "")
            except Exception:
                pass
        p["name"] = _nx["nick"] or "Nintendo"
        devs = get_json(NX_MOON + "/v2/actions/user/fetchOwnedDevices", headers=_moon_headers()).get("ownedDevices", [])
        if not devs:
            p["error"] = "Nenhum console no Controle Parental"
            return p, [], [], []
        agg, daily, today, week = {}, [], 0, 0
        now = time.time()
        for d in devs:
            j = get_json(NX_MOON + "/v2/actions/playSummary/fetchDailySummaries",
                         params={"deviceId": d["deviceId"]}, headers=_moon_headers())
            for day in j.get("dailySummaries", []):
                when = calendar.timegm(time.strptime(day["date"], "%Y-%m-%d")) + 15 * 3600   # 12h em Brasília
                mins = day.get("playingTime", 0)   # a Nintendo manda em minutos
                if now - when < 86400:
                    today += mins
                if now - when < 7 * 86400:
                    week += mins
                for pl in day.get("players", []):
                    for g in pl.get("playedGames", []):
                        meta = g.get("meta", {})
                        title = meta.get("title", "")
                        if not title:
                            continue
                        img = meta.get("imageUri")
                        img = img if isinstance(img, str) else (img or {}).get("large", "")
                        a = agg.setdefault(title, {"img": img, "console": d.get("label", "Switch 2"), "last": 0, "min": 0})
                        a["min"] += g.get("playingTime", 0)
                        a["last"] = max(a["last"], when)
                        daily.append((day["date"], "sw2", title, g.get("playingTime", 0)))
        games = [game("sw2", t, subtitle=a["console"], img=a["img"], last_played=a["last"], play_min=a["min"])
                 for t, a in agg.items()]
        games.sort(key=lambda g: -g["last_played"])
        p["stat_a"] = f"Hoje: {today} min  |  7 dias: {week // 60} h {week % 60} min"
        p["stat_b"] = f"{len(games)} jogos no período que a Nintendo guarda"
        p["ok"] = True
        return p, games, [], daily
    except FetchError as e:
        if e.args[0] == 401:
            _nx["id_token"] = ""
        p["error"] = f"Erro no Controle Parental ({e.args[0]})"
    except Exception as e:
        p["error"] = f"Erro no Switch 2: {e.__class__.__name__}"
    return p, [], [], []


# ---------------------------------------------------------------------------
#  MiSTer FPGA, pelo Zaparoo Core (WebSocket na porta 7497). O Zaparoo avisa na
#  hora quando um jogo abre ou fecha; o GameHub guarda os jogos e o tempo.
# ---------------------------------------------------------------------------

MISTER_PORT = 7497
mister = {"now": "", "key": "", "system": "", "system_name": "", "online": False,
          "games": store.load_json("mister_games.json", [])}
mister_changed = threading.Event()

# Nome da pasta de capas do Libretro para cada sistema (pelo nome que o Zaparoo dá).
LIBRETRO = [
    ("super nintendo", "Nintendo - Super Nintendo Entertainment System"), ("snes", "Nintendo - Super Nintendo Entertainment System"),
    ("nintendo 64", "Nintendo - Nintendo 64"), ("game boy advance", "Nintendo - Game Boy Advance"),
    ("game boy color", "Nintendo - Game Boy Color"), ("game boy", "Nintendo - Game Boy"),
    ("famicom disk", "Nintendo - Family Computer Disk System"), ("nintendo entertainment", "Nintendo - Nintendo Entertainment System"),
    ("nes", "Nintendo - Nintendo Entertainment System"), ("mega cd", "Sega - Mega-CD - Sega CD"), ("sega cd", "Sega - Mega-CD - Sega CD"),
    ("32x", "Sega - 32X"), ("genesis", "Sega - Mega Drive - Genesis"), ("mega drive", "Sega - Mega Drive - Genesis"),
    ("master system", "Sega - Master System - Mark III"), ("game gear", "Sega - Game Gear"), ("saturn", "Sega - Saturn"),
    ("sg-1000", "Sega - SG-1000"), ("playstation", "Sony - PlayStation"), ("pc engine cd", "NEC - PC Engine CD - TurboGrafx-CD"),
    ("turbografx-cd", "NEC - PC Engine CD - TurboGrafx-CD"), ("pc engine", "NEC - PC Engine - TurboGrafx 16"),
    ("turbografx", "NEC - PC Engine - TurboGrafx 16"), ("neo geo pocket color", "SNK - Neo Geo Pocket Color"),
    ("neo geo", "SNK - Neo Geo"), ("atari 2600", "Atari - 2600"), ("atari 7800", "Atari - 7800"), ("lynx", "Atari - Lynx"),
    ("wonderswan color", "Bandai - WonderSwan Color"), ("wonderswan", "Bandai - WonderSwan"), ("colecovision", "Coleco - ColecoVision"),
    ("msx", "Microsoft - MSX"), ("vectrex", "GCE - Vectrex"), ("intellivision", "Mattel - Intellivision"),
]


def mister_cover(system_name, path):
    """Capa da coleção do Libretro (usa o mesmo nome do arquivo da ROM)."""
    folder = next((f for k, f in LIBRETRO if re.search(r"\b" + re.escape(k) + r"\b", (system_name or "").lower())), "")
    stem = os.path.splitext(os.path.basename(path or ""))[0]
    if not folder or not stem:
        return ""
    for ch in '&*/:`<>?\\|"':
        stem = stem.replace(ch, "_")
    return "https://thumbnails.libretro.com/" + quote(folder) + "/Named_Boxarts/" + quote(stem) + ".png"


def _mister_touch(add_min):
    for g in mister["games"]:
        if g["key"] == mister["key"]:
            g.update(last=int(time.time()), minutes=g["minutes"] + add_min)
            break
    else:
        mister["games"].append({"key": mister["key"], "title": mister["now"], "system": mister["system_name"],
                                "img": mister.get("img", ""), "last": int(time.time()), "minutes": add_min})
    mister["games"].sort(key=lambda g: -g["last"])
    del mister["games"][40:]
    store.save_json("mister_games.json", mister["games"])


def _mister_set(media):
    """media: o objeto do Zaparoo (mediaName, systemName, mediaPath...) ou None."""
    title = (media or {}).get("mediaName") or (media or {}).get("name") or ""
    path = (media or {}).get("mediaPath") or ""
    key = f'{(media or {}).get("systemId", "")}|{path or title}'
    with store.lock:
        if key == mister["key"] and title == mister["now"]:
            return
        mister.update(now=title, key=key if title else "", system=(media or {}).get("systemId", ""),
                      system_name=(media or {}).get("systemName", ""),
                      img=mister_cover((media or {}).get("systemName", ""), path) if title else "")
        if title:
            _mister_touch(0)
    log.info("[MISTER] %s", f'{title} ({mister["system_name"]})' if title else "nenhum jogo aberto")
    mister_changed.set()


def mister_loop(get_host):
    """Fica conectado ao Zaparoo do MiSTer e acompanha o jogo aberto (roda numa thread)."""
    import uuid
    import websocket
    while True:
        host = get_host()
        if not host:
            time.sleep(10)
            continue
        try:
            ws = websocket.create_connection(f"ws://{host}:{MISTER_PORT}/api/v0.1", timeout=10)
            mister["online"] = True
            ask = str(uuid.uuid4())
            ws.send(json.dumps({"jsonrpc": "2.0", "id": ask, "method": "media.active"}))
            ws.settimeout(15)
            last_ping = last_minute = time.time()
            while True:
                try:
                    msg = ws.recv()
                except websocket.WebSocketTimeoutException:
                    msg = ""
                if msg and msg != "pong":
                    m = json.loads(msg)
                    if m.get("id") == ask:
                        _mister_set(m.get("result"))
                    elif m.get("method") == "media.started":
                        _mister_set(m.get("params"))
                    elif m.get("method") == "media.stopped" and (m.get("params") or {}).get("slot", "primary") == "primary":
                        _mister_set(None)
                if time.time() - last_ping > 20:
                    ws.send("ping")
                    last_ping = time.time()
                if time.time() - last_minute >= 60:
                    last_minute = time.time()
                    with store.lock:
                        if mister["now"]:
                            _mister_touch(1)
        except Exception as e:
            if mister["online"]:
                log.info("[MISTER] desconectado: %s", e)
        mister["online"] = False
        _mister_set(None)
        time.sleep(20)


def mister_fetch(cfg):
    p = profile(bool(cfg.get("mister_ip")))
    if not p["configured"]:
        return p, [], []
    with store.lock:
        p["name"] = "MiSTer FPGA"
        p["now_playing"] = mister["now"]
        p["presence"] = mister["system_name"]
        p["now_img"] = mister.get("img", "") if mister["now"] else ""
        games = [game("mister", g["title"], subtitle=g.get("system", ""), img=g.get("img", ""),
                      last_played=g["last"], play_min=g["minutes"]) for g in mister["games"]]
    p["ok"] = True
    p["stat_a"] = "Conectado" if mister["online"] else "Desligado ou sem o Zaparoo"
    p["stat_b"] = f"{len(games)} jogos registrados"
    return p, games, []
