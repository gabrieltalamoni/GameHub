# GameHub (Raspberry Pi) - cenas de exibição dos alvos Guition e HDMI
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Cena de exibição é apresentação de dados. Não comanda luz, TV, PC nem console.
# A cena de automação (Setup, Filme, Noite, Apagar) continua em lights.py e só
# altera a exibição quando o vínculo é habilitado explicitamente aqui.
#
# O documento é versionado por `revision`, que só cresce. A Guition guarda a
# última cópia válida e reconcilia pela revisão, sem sobrescrever seleção manual
# com dados atrasados.

import copy
import re
import time

import store

SCHEMA_VERSION = 1
LAYOUTS = ("spatial", "command_deck", "ambient", "gaming", "cinema",
           "security", "energy", "custom")
LAYOUT_NAMES = {
    "spatial": "Spatial",
    "command_deck": "Command Deck",
    "ambient": "Ambient",
    "gaming": "Gaming",
    "cinema": "Cinema",
    "security": "Security",
    "energy": "Energy",
    "custom": "Personalizado",
}
TARGETS = ("guition", "hdmi")
TARGET_NAMES = {"guition": "Guition", "hdmi": "Raspberry Pi — HDMI"}
# O HDMI só expõe as apresentações que o site já implementa. As oito telas
# novas são da Guition; não inventar suporte no HDMI.
HDMI_LAYOUTS = tuple(store.SCREENS)

WIDGETS = ("clock", "weather", "climate_indoor", "climate_outdoor", "power_now",
           "energy_today", "windows", "motion", "device_pc", "device_tv",
           "device_ps5", "device_xbox", "light_desk", "light_consoles",
           "light_ceiling", "room_spatial", "camera_preview")
GRID_COLS, GRID_ROWS = 12, 4
MIN_W, MIN_H = 2, 1

_ID = re.compile(r"^[a-z0-9][a-z0-9_-]{0,31}$")
FILE = "display_scenes.json"


def _scene(sid, name, layout, priority, **extra):
    item = {"id": sid, "name": name, "layout": layout, "enabled": True,
            "brightness": 80, "idle_seconds": 0, "idle_scene": None,
            "wake_policy": "previous", "priority": priority,
            "schedule": {"enabled": False, "from": 0, "to": 0},
            "trigger": {"enabled": False, "event": ""},
            "widgets": []}
    item.update(extra)
    return item


def default_config():
    guition = [
        _scene("spatial", "Spatial", "spatial", 10, brightness=80, idle_seconds=300,
               idle_scene="ambient"),
        _scene("command_deck", "Command Deck", "command_deck", 10),
        _scene("ambient", "Ambient", "ambient", 5, brightness=35),
        _scene("gaming", "Gaming", "gaming", 20, trigger={"enabled": True, "event": "jogar"}),
        _scene("cinema", "Cinema", "cinema", 20, trigger={"enabled": True, "event": "filme"}),
        _scene("security", "Security", "security", 30),
        _scene("energy", "Energy", "energy", 10),
        _scene("custom", "Personalizado", "custom", 10, widgets=[
            {"id": "relogio", "widget": "clock", "col": 0, "row": 0, "w": 4, "h": 2},
            {"id": "clima", "widget": "weather", "col": 4, "row": 0, "w": 4, "h": 2},
            {"id": "consumo", "widget": "power_now", "col": 8, "row": 0, "w": 4, "h": 2},
            {"id": "janelas", "widget": "windows", "col": 0, "row": 2, "w": 6, "h": 2},
            {"id": "luzes", "widget": "light_consoles", "col": 6, "row": 2, "w": 6, "h": 2},
        ]),
    ]
    hdmi = [
        _scene("hdmi_painel", "Painel", "painel", 10),
        _scene("hdmi_casa", "Casa", "casa", 10),
        _scene("hdmi_relogio", "Relógio", "relogio", 5, brightness=35),
    ]
    return {
        "schema_version": SCHEMA_VERSION,
        "revision": 1,
        "timezone": "America/Sao_Paulo",
        "targets": {
            "guition": {"default_scene": "spatial", "mode": "auto", "current": "spatial",
                        "last": "spatial", "manual_until": 0, "scenes": guition},
            "hdmi": {"default_scene": "hdmi_painel", "mode": "auto", "current": "hdmi_painel",
                     "last": "hdmi_painel", "manual_until": 0, "scenes": hdmi},
        },
    }


def load():
    doc = store.load_json(FILE, None)
    if not isinstance(doc, dict):
        return default_config()
    ok, _, normalized = validate(doc)
    return normalized if ok else default_config()


def save(doc):
    store.save_json(FILE, doc)


def _layouts_for(target):
    return LAYOUTS if target == "guition" else HDMI_LAYOUTS


def _clamp_int(value, lo, hi, default):
    try:
        return max(lo, min(hi, int(value)))
    except (TypeError, ValueError):
        return default


def _validate_widgets(widgets, errors, prefix):
    if not isinstance(widgets, list):
        errors.append(f"{prefix}: widgets precisa ser uma lista")
        return []
    out, ids, boxes = [], set(), []
    for index, raw in enumerate(widgets):
        where = f"{prefix}.widgets[{index}]"
        if not isinstance(raw, dict):
            errors.append(f"{where}: item inválido")
            continue
        wid = str(raw.get("id") or "").strip()
        kind = str(raw.get("widget") or "").strip()
        if not _ID.match(wid):
            errors.append(f"{where}: id inválido")
            continue
        if wid in ids:
            errors.append(f"{where}: id repetido ({wid})")
            continue
        if kind not in WIDGETS:
            errors.append(f"{where}: widget desconhecido ({kind})")
            continue
        col = _clamp_int(raw.get("col"), 0, GRID_COLS - 1, -1)
        row = _clamp_int(raw.get("row"), 0, GRID_ROWS - 1, -1)
        w = _clamp_int(raw.get("w"), MIN_W, GRID_COLS, -1)
        h = _clamp_int(raw.get("h"), MIN_H, GRID_ROWS, -1)
        if min(col, row, w, h) < 0:
            errors.append(f"{where}: posição ou tamanho inválido")
            continue
        if col + w > GRID_COLS or row + h > GRID_ROWS:
            errors.append(f"{where}: sai da grade {GRID_COLS}×{GRID_ROWS}")
            continue
        box = (col, row, col + w, row + h)
        if any(box[0] < b[2] and b[0] < box[2] and box[1] < b[3] and b[1] < box[3] for b in boxes):
            errors.append(f"{where}: sobrepõe outro widget")
            continue
        ids.add(wid)
        boxes.append(box)
        out.append({"id": wid, "widget": kind, "col": col, "row": row, "w": w, "h": h})
    return out


def validate(doc):
    """Valida o documento inteiro. Devolve (ok, erros, documento normalizado)."""
    errors = []
    if not isinstance(doc, dict):
        return False, ["configuração precisa ser um objeto"], default_config()
    if doc.get("schema_version") != SCHEMA_VERSION:
        errors.append(f"schema_version precisa ser {SCHEMA_VERSION}")
    revision = _clamp_int(doc.get("revision"), 1, 2 ** 31 - 1, 1)
    timezone = str(doc.get("timezone") or "America/Sao_Paulo")[:64]
    targets_in = doc.get("targets")
    if not isinstance(targets_in, dict):
        return False, errors + ["targets ausente"], default_config()

    targets = {}
    for target in TARGETS:
        raw = targets_in.get(target)
        if not isinstance(raw, dict):
            errors.append(f"alvo {target} ausente")
            continue
        allowed = _layouts_for(target)
        scenes_in = raw.get("scenes")
        if not isinstance(scenes_in, list) or not scenes_in:
            errors.append(f"{target}: lista de cenas vazia")
            continue
        scenes, ids = [], set()
        for index, item in enumerate(scenes_in):
            where = f"{target}.scenes[{index}]"
            if not isinstance(item, dict):
                errors.append(f"{where}: item inválido")
                continue
            sid = str(item.get("id") or "").strip()
            if not _ID.match(sid):
                errors.append(f"{where}: id inválido")
                continue
            if sid in ids:
                errors.append(f"{where}: id repetido ({sid})")
                continue
            layout = str(item.get("layout") or "").strip()
            if layout not in allowed:
                errors.append(f"{where}: layout {layout or '?'} não existe em {target}")
                continue
            name = str(item.get("name") or "").strip()[:40] or sid
            schedule = item.get("schedule") if isinstance(item.get("schedule"), dict) else {}
            trigger = item.get("trigger") if isinstance(item.get("trigger"), dict) else {}
            widgets = _validate_widgets(item.get("widgets") or [], errors, where) \
                if layout == "custom" else []
            if layout == "custom" and not widgets:
                errors.append(f"{where}: Personalizado precisa de ao menos um widget válido")
            scene = {
                "id": sid, "name": name, "layout": layout,
                "enabled": bool(item.get("enabled", True)),
                "brightness": _clamp_int(item.get("brightness"), 5, 100, 80),
                "idle_seconds": _clamp_int(item.get("idle_seconds"), 0, 86400, 0),
                "idle_scene": str(item.get("idle_scene") or "") or None,
                "wake_policy": "default" if item.get("wake_policy") == "default" else "previous",
                "priority": _clamp_int(item.get("priority"), 0, 100, 10),
                "schedule": {"enabled": bool(schedule.get("enabled")),
                             "from": _clamp_int(schedule.get("from"), 0, 23, 0),
                             "to": _clamp_int(schedule.get("to"), 0, 23, 0)},
                "trigger": {"enabled": bool(trigger.get("enabled")),
                            "event": str(trigger.get("event") or "").strip()[:32]},
                "widgets": widgets,
            }
            ids.add(sid)
            scenes.append(scene)
        if not scenes:
            errors.append(f"{target}: nenhuma cena válida")
            continue
        by_id = {s["id"]: s for s in scenes}
        default = str(raw.get("default_scene") or "")
        if default not in by_id:
            errors.append(f"{target}: cena padrão {default or '?'} não existe")
            default = scenes[0]["id"]
        current = str(raw.get("current") or "")
        if current not in by_id:
            current = default
        last = str(raw.get("last") or "")
        if last not in by_id:
            last = current
        for scene in scenes:
            if scene["idle_scene"] and scene["idle_scene"] not in by_id:
                errors.append(f"{target}.{scene['id']}: idle_scene não existe")
                scene["idle_scene"] = None
        mode = "manual" if raw.get("mode") == "manual" else "auto"
        targets[target] = {
            "default_scene": default, "mode": mode, "current": current, "last": last,
            "manual_until": _clamp_int(raw.get("manual_until"), 0, 2 ** 31 - 1, 0),
            "scenes": scenes,
        }

    if errors:
        return False, errors, default_config()
    return True, [], {"schema_version": SCHEMA_VERSION, "revision": revision,
                      "timezone": timezone, "targets": targets}


def _find(target_doc, scene_id):
    for scene in target_doc["scenes"]:
        if scene["id"] == scene_id:
            return scene
    return None


def _in_window(schedule, hour):
    start, end = schedule["from"], schedule["to"]
    if start == end:
        return True
    if start < end:
        return start <= hour < end
    return hour >= start or hour < end


def resolve(doc, target, now=None, idle_seconds=None, event=None):
    """Escolhe a cena efetiva do alvo. Determinístico: prioridade e depois id."""
    now = int(time.time() if now is None else now)
    t = doc["targets"][target]
    by_id = {s["id"]: s for s in t["scenes"]}
    if t["mode"] == "manual" and t["manual_until"] > now:
        scene = by_id.get(t["current"])
        if scene and scene["enabled"]:
            return scene["id"]
    candidates = []
    for scene in t["scenes"]:
        if not scene["enabled"]:
            continue
        if scene["trigger"]["enabled"] and event and scene["trigger"]["event"] == event:
            candidates.append(scene)
        elif scene["schedule"]["enabled"] and _in_window(scene["schedule"], time.localtime(now).tm_hour):
            candidates.append(scene)
    if idle_seconds is not None:
        current = by_id.get(t["current"])
        if current and current["idle_seconds"] and idle_seconds >= current["idle_seconds"]:
            idle = by_id.get(current["idle_scene"] or "")
            if idle and idle["enabled"]:
                return idle["id"]
    if candidates:
        return sorted(candidates, key=lambda s: (-s["priority"], s["id"]))[0]["id"]
    default = by_id.get(t["default_scene"])
    if default and default["enabled"]:
        return default["id"]
    for scene in t["scenes"]:
        if scene["enabled"]:
            return scene["id"]
    return t["default_scene"]


def select(doc, target, scene_id, source="manual", now=None, manual_minutes=0):
    """Aplica uma cena. Devolve (ok, erro, cena, documento)."""
    now = int(time.time() if now is None else now)
    if target not in doc["targets"]:
        return False, "alvo desconhecido", None, doc
    t = doc["targets"][target]
    scene = _find(t, scene_id)
    if not scene:
        return False, "cena não existe", None, doc
    if not scene["enabled"]:
        return False, "cena desabilitada", None, doc
    out = copy.deepcopy(doc)
    t = out["targets"][target]
    if t["current"] != scene_id:
        t["last"] = t["current"]
    t["current"] = scene_id
    if source == "manual":
        t["mode"] = "manual"
        t["manual_until"] = now + manual_minutes * 60 if manual_minutes > 0 else 2 ** 31 - 1
    out["revision"] = int(out.get("revision") or 0) + 1
    return True, "", _find(t, scene_id), out


def set_mode(doc, target, mode):
    if target not in doc["targets"] or mode not in ("auto", "manual"):
        return False, "alvo ou modo inválido", doc
    out = copy.deepcopy(doc)
    out["targets"][target]["mode"] = mode
    if mode == "auto":
        out["targets"][target]["manual_until"] = 0
    out["revision"] = int(out.get("revision") or 0) + 1
    return True, "", out


def panel_block(doc, target="guition", event=None, now=None):
    """Trecho compacto para /api/panel: a Guition reconcilia pela revisão.

    "current" é a cena efetiva resolvida agora (manual vigente vence, depois
    gatilho de evento/horário, depois a padrão), não só a última selecionada.
    "source" diz de onde ela veio ("manual", "evento" ou "auto") para a placa
    mostrar o selo do evento; "event" é o evento confirmado ou "".
    """
    t = doc["targets"].get(target) or {}
    if target not in doc.get("targets", {}):
        return {"ok": False, "revision": int(doc.get("revision") or 0),
                "target": target, "current": "", "default": "",
                "mode": "auto", "event": "", "source": "auto", "scenes": []}
    moment = int(time.time() if now is None else now)
    current = resolve(doc, target, now=moment, event=event)
    scene = _find(t, current) or {}
    if t.get("mode") == "manual" and int(t.get("manual_until") or 0) > moment:
        source = "manual"
    elif event and scene.get("trigger", {}).get("enabled") \
            and scene["trigger"].get("event") == event:
        source = "evento"
    else:
        source = "auto"
    return {
        "ok": True,
        "revision": int(doc.get("revision") or 0),
        "target": target,
        "current": current,
        "default": t.get("default_scene", ""),
        "mode": t.get("mode", "auto"),
        "event": event or "",
        "source": source,
        "scenes": [{"id": s["id"], "name": s["name"], "layout": s["layout"],
                    "enabled": s["enabled"], "brightness": s["brightness"],
                    # Só o Personalizado tem composição; a Guition desenha e
                    # edita esses widgets na própria tela.
                    "widgets": s.get("widgets", []) if s["layout"] == "custom" else []}
                   for s in t.get("scenes", [])],
    }


def update_widgets(doc, target, scene_id, widgets, base_revision):
    """Troca os widgets de uma cena Personalizado com trava de revisão.

    Devolve (status, erro, documento): status "ok", "conflict" (a revisão do
    Pi mudou desde a leitura de quem edita; nada é sobrescrito) ou "invalid".
    Editar widgets é só apresentação: não aciona nenhum dispositivo.
    """
    if target not in doc["targets"]:
        return "invalid", "alvo desconhecido", doc
    scene = _find(doc["targets"][target], scene_id)
    if not scene:
        return "invalid", "cena não existe", doc
    if scene["layout"] != "custom":
        return "invalid", "só a cena Personalizado tem widgets editáveis", doc
    try:
        base = int(base_revision)
    except (TypeError, ValueError):
        return "invalid", "revisão base inválida", doc
    if base != int(doc.get("revision") or 0):
        return "conflict", "a configuração mudou no Pi; recarregue antes de salvar", doc
    errors = []
    normalized = _validate_widgets(widgets, errors, "widgets")
    if errors:
        return "invalid", "; ".join(errors), doc
    if not normalized:
        return "invalid", "Personalizado precisa de ao menos um widget válido", doc
    out = copy.deepcopy(doc)
    _find(out["targets"][target], scene_id)["widgets"] = normalized
    out["revision"] = int(out.get("revision") or 0) + 1
    return "ok", "", out
