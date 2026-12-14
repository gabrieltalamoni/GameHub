# GameHub - JBL PartyLight Stick: modo de CONTROLE INDIVIDUAL (opt-in).
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Objetivo: pintar cada barra com uma cor própria (ex.: duas magenta, duas ciano).
#
# Por que este modo existe e quando funciona
# -------------------------------------------
# O firmware das barras usa o esquema de fones TWS da Airoha: dentro de um grupo
# há UM "agent" e os demais são "partner", que ESPELHAM a cor do agent. O comando
# de luz (AA33) não tem campo de "qual barra" — por isso, com as barras pareadas
# entre si, não há como pintar só uma. Confirmado por engenharia reversa do
# firmware 0.6.1 (ver PARTYLIGHT-ANALISE-2026-12-07.md e PARTYLIGHT-EXPERIMENTOS.md).
#
# Para ter cor individual é preciso que cada barra seja um "agent" sozinho (sem
# partner) ou que existam dois pares separados. Este módulo NÃO quebra o vínculo —
# ele assume que você já isolou as barras (Experimento A/B do guia) e então
# endereça cada barra pelo SERIAL, uma de cada vez, gravando a cor de cada uma.
#
# Como funciona (robusto num único adaptador BT)
# ----------------------------------------------
# Para cada barra: conecta -> lê o serial (identidade estável; o MAC BLE rotaciona)
# -> manda a cor -> lê de volta para conferir -> desconecta. A cor estática ("freeze")
# fica gravada na barra mesmo desconectado, então o resultado 2+2 é fixo sem manter
# conexões simultâneas (mais confiável que segurar 4 links no mesmo dongle).
#
# A verificação é o próprio diagnóstico do isolamento:
#   - cada barra ficou com a SUA cor  -> isolamento OK, controle individual funciona.
#   - todas ficaram com a ÚLTIMA cor  -> ainda estão pareadas (espelhando); refazer
#                                        o isolamento (Experimento A) antes de usar.
#
# Este módulo é aditivo: não altera partylight.py (modo grupo) nem suas APIs. Só é
# usado se algo o chamar (CLI abaixo, ou um endpoint que você conecte de propósito).

import argparse
import asyncio
import logging
import time

import partylight as pl

log = logging.getLogger("gamehub")

# Cores nomeadas convenientes (RGB 0-255). Aceita-se também tupla/lista RGB direta.
COLORS = {
    "magenta": (255, 0, 255), "ciano": (0, 255, 255), "cyan": (0, 255, 255),
    "vermelho": (255, 0, 0), "verde": (0, 255, 0), "azul": (0, 0, 255),
    "amarelo": (255, 255, 0), "branco": (255, 255, 255), "laranja": (255, 90, 0),
    "roxo": (140, 0, 255), "turquesa": (0, 180, 170), "rosa": (255, 0, 160),
    "preto": (0, 0, 0),
}

DEFAULT_PATTERN = "freeze"   # estático: a cor fica gravada mesmo após desconectar
DEFAULT_BRI = 60
SCAN_ROUNDS = 3              # a busca de 5 s pode ver só parte do grupo
CONNECT_TRIES = 3

state = {"ok": None, "at": 0, "busy": False, "adapter": "", "err": "",
         "results": [], "isolated": None, "sync": "individual"}


def _rgb(color):
    if isinstance(color, str):
        rgb = COLORS.get(color.strip().lower())
        if rgb is None:
            raise ValueError("Cor desconhecida: %r" % color)
        return tuple(rgb)
    if isinstance(color, (tuple, list)) and len(color) == 3:
        return tuple(max(0, min(255, int(c))) for c in color)
    raise ValueError("Cor inválida: %r" % (color,))


def _look(color, bri=DEFAULT_BRI, pattern=DEFAULT_PATTERN):
    """Visual estático de uma barra. Reaproveita o builder de quadros do grupo."""
    rgb = _rgb(color)
    on = any(rgb)
    pattern = pl.ALIASES.get(pattern, pattern)
    if pattern not in pl.PATTERNS:
        pattern = DEFAULT_PATTERN
    return {"on": on, "rgb": rgb, "bri": max(3, min(100, int(bri))), "pattern": pattern}


async def _discover_unique(adapter, preferred="", rounds=SCAN_ROUNDS):
    """Lista barras anunciando, unidas pelo identificador do anúncio (não o MAC)."""
    from bleak import BleakScanner
    by_id = {}
    for _ in range(rounds):
        found = await BleakScanner.discover(timeout=5, return_adv=True, adapter=adapter)
        for device, adv in found.values():
            ident = pl.advert_identity(device, adv)
            if ident is None:
                continue
            key = ident["id"] or ident["address"]
            # Mantém o de melhor sinal quando o mesmo id aparece com MACs diferentes.
            prev = by_id.get(key)
            if prev is None or (ident["rssi"] or -127) > (prev[1]["rssi"] or -127):
                by_id[key] = (device, ident)
    items = list(by_id.values())
    items.sort(key=lambda di: (di[1]["id"] == preferred if preferred else False,
                               (di[1]["rssi"] if di[1]["rssi"] is not None else -127)),
               reverse=True)
    return items


async def _open(adapter, device):
    """Conecta, ativa notificações, lê o serial. Devolve (client, proto, info)."""
    from bleak import BleakClient
    client = BleakClient(device, timeout=15, adapter=adapter)
    await client.connect()
    try:
        proto = pl.Protocol()
        await client.start_notify(pl.NOTIFY_UUID, proto.notify)
        await asyncio.sleep(pl.SETTLE_SECONDS)
        info = {}
        try:
            info = pl.decode_device(await proto.request(client, pl.encode(0x11), 0x12))
        except (OSError, ValueError, asyncio.TimeoutError):
            pass
        return client, proto, info
    except BaseException:
        try:
            await client.disconnect()
        except Exception:
            pass
        raise


async def _probe_serial(adapter, device, ident):
    """Abre a barra só para ler o serial (identidade estável). Fecha a conexão.
    Devolve o serial ("" se indisponível) ou None em caso de erro de conexão."""
    client = None
    try:
        client, _proto, info = await _open(adapter, device)
        return info.get("serial", "") or ""
    except Exception:
        return None
    finally:
        if client is not None:
            try:
                await client.disconnect()
            except Exception:
                pass


async def _paint_one(adapter, device, ident, look):
    """Pinta uma barra (envia os quadros de cor). Devolve o dicionário de resultado."""
    res = {"id": ident["id"], "address": ident["address"], "serial": "",
           "rgb": list(look["rgb"]), "ok": False, "reported": None,
           "final_rgb": None, "err": ""}
    client = None
    try:
        client, proto, info = await _open(adapter, device)
        res["serial"] = info.get("serial", "") or ""
        for frame in pl.look_frames(look):
            await proto.request(client, frame)
            await asyncio.sleep(0.15)
        res["ok"] = True
    except Exception as e:
        res["err"] = str(e) or type(e).__name__
    finally:
        if client is not None:
            try:
                await client.disconnect()
            except Exception:
                pass
    return res


async def _read_one(adapter, device, ident):
    """Abre a barra, lê a cor atual, fecha. Devolve (serial, rgb) — rgb pode ser None."""
    client = None
    try:
        client, proto, info = await _open(adapter, device)
        serial = info.get("serial", "") or ""
        rgb = None
        try:
            obs = pl.decode_light(await proto.request(client, pl.encode(0x31), 0x32))
            rgb = obs.get("rgb")
        except (OSError, ValueError, asyncio.TimeoutError):
            pass
        return serial, rgb
    except Exception:
        return "", None
    finally:
        if client is not None:
            try:
                await client.disconnect()
            except Exception:
                pass


async def _run_assignments(adapter, assignments, preferred, rounds):
    """Pinta cada barra com sua cor, uma de cada vez, e depois RELÊ todas para
    diagnosticar o isolamento. assignments: lista de (match, look); match=None casa
    na ordem de sinal, match=str casa por id do anúncio OU por serial."""
    items = await _discover_unique(adapter, preferred, rounds)
    if not items:
        raise OSError("Nenhum PartyLight Stick anunciou")

    explicit = [(m, lk) for m, lk in assignments if m]
    anyorder = [lk for m, lk in assignments if not m]

    # 1) sonda cada candidato para ler o serial e deduplicar MAC rotativo.
    seen, plan = set(), []
    for device, ident in items:
        serial = await _probe_serial(adapter, device, ident)
        if serial is None:
            continue
        if serial and serial in seen:
            continue
        if serial:
            seen.add(serial)
        plan.append((device, ident, serial))

    # 2) resolve a cor de cada barra (id explícito, serial explícito, ou ordem).
    assigned = []
    for device, ident, serial in plan:
        if not explicit and not anyorder:
            break
        look, matched = None, None
        for idx, (m, lk) in enumerate(explicit):
            if m.lower() in ((ident["id"] or "").lower(), serial.lower()):
                look, matched = lk, idx
                break
        if look is None and anyorder:
            look = anyorder.pop(0)
        if look is None:
            continue
        if matched is not None:
            explicit.pop(matched)
        assigned.append((device, ident, serial, look))

    # 3) PINTA todas (uma conexão por vez). A cor estática fica gravada na barra.
    results = []
    for device, ident, serial, look in assigned:
        r = await _paint_one(adapter, device, ident, look)
        if not r.get("serial"):
            r["serial"] = serial
        results.append(r)
        state["results"] = list(results)

    # 4) RELÊ todas (nova busca; o MAC pode ter rotacionado). Só agora dá para
    #    ver espelhamento: se estivessem pareadas, todas mostram a ÚLTIMA cor.
    want = {serial: list(look["rgb"]) for _, _, serial, look in assigned if serial}
    final = {}
    if want:
        try:
            seen2 = set()
            for device, ident in await _discover_unique(adapter, preferred, rounds):
                s, rgb = await _read_one(adapter, device, ident)
                if s and s not in seen2 and s in want:
                    seen2.add(s)
                    final[s] = rgb
        except Exception:
            pass
    for r in results:
        s = r.get("serial")
        if s in final:
            r["final_rgb"] = final[s]
            if final[s] is not None:
                r["reported"] = final[s] == r["rgb"]

    # Diagnóstico de isolamento, a partir da releitura:
    distinct_req = {tuple(v) for v in want.values()}
    distinct_final = {tuple(v) for v in final.values() if v is not None}
    if len(distinct_final) >= 1 and len(distinct_req) >= 2 and len(final) >= 2:
        state["isolated"] = len(distinct_final) >= 2
    else:
        state["isolated"] = None
    return results


def _normalize(assignments):
    """Aceita: lista de cores (ordem de sinal) OU dict {serial_ou_id: cor}.
    Devolve lista de (match, look)."""
    out = []
    if isinstance(assignments, dict):
        for match, spec in assignments.items():
            out.append((str(match), _look_from_spec(spec)))
    elif isinstance(assignments, (list, tuple)):
        for spec in assignments:
            out.append((None, _look_from_spec(spec)))
    else:
        raise ValueError("assignments deve ser lista de cores ou dict {serial: cor}")
    return out


def _look_from_spec(spec):
    if isinstance(spec, dict):
        return _look(spec.get("color") or spec.get("rgb"),
                     spec.get("bri", DEFAULT_BRI), spec.get("pattern", DEFAULT_PATTERN))
    return _look(spec)


def set_individual(cfg, assignments, rounds=SCAN_ROUNDS):
    """Pinta barras com cores próprias (BLOQUEIA; chame numa thread).
    assignments: ["magenta","magenta","ciano","ciano"]  (casa por ordem de sinal)
                 ou {"RT0065-...":"magenta", "RT0066-...":"ciano"}  (por serial/id).
    Nunca levanta erro; devolve o state com 'results' e 'isolated'."""
    if cfg.get("partylight") is False:
        return state
    adapter = pl.pick_adapter(cfg)
    state.update(adapter=adapter)
    if not adapter:
        state.update(ok=False, err="Sem adaptador Bluetooth compatível", busy=False)
        return state
    try:
        norm = _normalize(assignments)
    except ValueError as e:
        state.update(ok=False, err=str(e))
        return state
    preferred = str(cfg.get("partylight_preferred_id", "")).lower()
    state.update(busy=True, results=[], isolated=None, err="")
    try:
        results = asyncio.run(_run_assignments(adapter, norm, preferred, rounds))
        ok = bool(results) and all(r["ok"] for r in results)
        state.update(ok=ok, at=int(time.time()),
                     err="" if ok else "Uma ou mais barras não responderam")
        log.info("PartyLight individual: %d barra(s), isolado=%s", len(results), state["isolated"])
    except Exception as e:
        state.update(ok=False, err=str(e) or type(e).__name__)
        log.warning("PartyLight individual: %s", e or type(e).__name__)
    finally:
        state["busy"] = False
    return state


def discover(cfg, rounds=SCAN_ROUNDS):
    """Lista as barras visíveis com serial+id+sinal, para você rotular qual é qual.
    BLOQUEIA; abre cada barra uma vez para ler o serial."""
    adapter = pl.pick_adapter(cfg)
    if not adapter:
        return {"ok": False, "adapter": "", "err": "Sem adaptador", "sticks": []}
    async def work():
        items = await _discover_unique(adapter, "", rounds)
        sticks, seen = [], set()
        for device, ident in items:
            serial = ""
            for _ in range(2):
                serial = await _probe_serial(adapter, device, ident) or ""
                if serial:
                    break
            if serial and serial in seen:
                continue
            if serial:
                seen.add(serial)
            sticks.append({"id": ident["id"], "address": ident["address"],
                           "rssi": ident["rssi"], "serial": serial})
        return sticks
    try:
        sticks = asyncio.run(work())
        return {"ok": True, "adapter": adapter, "sticks": sticks}
    except Exception as e:
        return {"ok": False, "adapter": adapter, "err": str(e) or type(e).__name__, "sticks": []}


def status():
    return dict(state)


def _load_cfg(path):
    import json
    import os
    for p in ([path] if path else ["/var/lib/gamehub/config.json",
                                    os.path.expanduser("~/.config/gamehub/config.json")]):
        try:
            with open(p) as f:
                return json.load(f)
        except OSError:
            continue
    return {}


def main(argv=None):
    ap = argparse.ArgumentParser(description="Controle individual das barras JBL PartyLight.")
    ap.add_argument("--config", default="", help="caminho do config.json do GameHub")
    ap.add_argument("--adapter", default="", help="forçar hciN (senão, autodetecta)")
    ap.add_argument("--rounds", type=int, default=SCAN_ROUNDS, help="rodadas de busca BLE")
    ap.add_argument("--bri", type=int, default=DEFAULT_BRI, help="brilho 3-100")
    ap.add_argument("--discover", action="store_true", help="só listar barras (serial/id/sinal)")
    ap.add_argument("colors", nargs="*", help="cores por barra, ex.: magenta magenta ciano ciano")
    args = ap.parse_args(argv)

    logging.basicConfig(level=logging.INFO, format="%(message)s")
    cfg = _load_cfg(args.config)
    if args.adapter:
        cfg["partylight_adapter"] = args.adapter

    if args.discover or not args.colors:
        d = discover(cfg, args.rounds)
        if not d["ok"]:
            print("Falha na busca:", d.get("err"))
            return 1
        print("Adaptador:", d["adapter"])
        if not d["sticks"]:
            print("Nenhuma barra encontrada.")
        for i, s in enumerate(d["sticks"], 1):
            print("  %d) serial=%s  id=%s  sinal=%sdBm" %
                  (i, s["serial"] or "?", s["id"] or "?", s["rssi"]))
        print("\nUse:  python partylight_individual.py magenta magenta ciano ciano")
        return 0

    assignments = [{"color": c, "bri": args.bri} for c in args.colors]
    st = set_individual(cfg, assignments, args.rounds)
    print("Adaptador:", st.get("adapter"))
    for i, r in enumerate(st.get("results", []), 1):
        tag = "OK" if r["ok"] else "FALHOU"
        final = r.get("final_rgb")
        print("  %d) serial=%s  pedido=%s  relido=%s  %s%s" %
              (i, r.get("serial") or "?", r["rgb"], final, tag,
               "  (%s)" % r["err"] if r.get("err") else ""))
    iso = st.get("isolated")
    if iso is True:
        print("\nISOLAMENTO OK: as barras aceitaram cores diferentes. Controle individual funciona.")
    elif iso is False:
        print("\nAINDA PAREADAS: as barras espelharam a mesma cor. Refaça o isolamento (Experimento A).")
    else:
        print("\n(Não foi possível decidir o isolamento: poucas barras ou leitura indisponível.)")
    return 0 if st.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
