#pragma once
// GameHub Guition — registro de comandos de luz pendentes (otimista).
//
// Liga a lógica pura de PanelLightCmd.h às telas e à rede:
//   - cada luz tem no máximo uma sequência pendente; o bloco mostra já o
//     estado pretendido (overlay) com selo enviando/aguardando, sem
//     afirmar confirmado antes da confirmação;
//   - toques rápidos coalescem na placa (400 ms) e um comando novo para a
//     mesma luz substitui o pendente ainda não enviado na fila da rede;
//   - outras luzes e a navegação não esperam uma luz lenta: a fila aceita
//     vários comandos de luz (PanelNet.h);
//   - falha/timeout/contradição revertem ao estado anterior com toast;
//   - leitura stale/cache recente comanda marcada "cache"; sem leitura de
//     verdade não comanda; Pi offline continua barrado em sendCommand e
//     aqui (dado não atual nunca é comandável).
//
// Quem inclui define antes: dataCurrentNow(), serverAliveNow(), jsonStr()
// e o tipo LightItem (Model.h). A rede entra pelos ganchos lightDispatch /
// lightNotify e pelos resultados que a tarefa de comandos entrega a
// lightTick(). O simulador de host liga os mesmos ganchos sem rede.
#include "PanelLightCmd.h"

static String jsonStr(const String& s);

// Resultado de um comando de luz vindo da tarefa de rede.
struct LightResult {
  uint32_t seq = 0;
  String id;
  int outcome = 0;   // 0 começou, 1 aceito, 2 confirmado, 3 falhou
  String message;
};
static std::vector<LightResult> lightResults;   // protegido pelo dataMutex

// Ganchos ligados pelo firmware (PanelNet.h/toast) e pelo simulador.
// lightDispatch devolve false se recusou (offline/fila cheia) já tendo
// avisado o dono; nesse caso a sequência reverte sem toast duplicado.
static std::function<bool(const String& body, const String& id, uint32_t seq)> lightDispatch;
static std::function<void(const String& message)> lightNotify;

struct LightPendingEntry {
  String id, kind, name;
  panellightcmd::Pending p;
  int lastSeal = 0;
};
static std::vector<LightPendingEntry> lightPendings;
static uint32_t lightSeqCounter = 0;

struct LightKnownEntry {
  String id;
  panellightcmd::State state;
  uint32_t at = 0;
};
static std::vector<LightKnownEntry> lightLastKnown;

static panellightcmd::Reading lightReading(const LightItem& it) {
  return panellightcmd::readingOf(it.configured, it.ok, it.stale, it.staleAgeS,
                                  dataCurrentNow(), serverAliveNow());
}
static bool lightKnown(const LightItem& it) {
  return lightReading(it) != panellightcmd::Reading::Unknown;
}
static bool lightCanCommand(const LightItem& it) {
  return panellightcmd::canCommand(lightReading(it));
}

static LightPendingEntry* lightEntry(const String& id, bool create = false) {
  for (auto& e : lightPendings) if (e.id == id) return &e;
  if (!create) return nullptr;
  lightPendings.push_back(LightPendingEntry());
  lightPendings.back().id = id;
  return &lightPendings.back();
}
static bool lightAnyPending() {
  for (auto& e : lightPendings) if (e.p.active) return true;
  return false;
}

// Cópia de exibição: estado pretendido enquanto pendente, com a fase do
// selo. Sem pendente, devolve o item como veio do Pi (inclusive stale).
static LightItem lightDisplay(const LightItem& it, uint32_t now) {
  LightItem out = it;
  out.pendingPhase = 0;
  LightPendingEntry* e = lightEntry(it.id);
  if (e && e->p.active) {
    out.on = e->p.intended.on;
    if (e->p.intended.bri >= 0) out.bri = e->p.intended.bri;
    out.r = e->p.intended.r; out.g = e->p.intended.g; out.b = e->p.intended.b;
    out.pendingPhase = panellightcmd::sealOf(e->p.phase, e->p.lastTouchAt, now);
    out.busy = true;
  }
  return out;
}

static panellightcmd::State lightStateOf(const LightItem& it) {
  return {it.on, it.bri, it.r, it.g, it.b};
}

// Corpo do comando existente em /api/lights para esta luz. Fita WS2811 vai
// com dev=ws + ws_id (o Pi já aceita); as demais usam o próprio id em dev.
static String lightCommandBody(const String& id, const String& kind, const String& fields) {
  if (kind == "ws")
    return "{\"dev\":\"ws\",\"ws_id\":" + jsonStr(id) + "," + fields + "}";
  return "{\"dev\":" + jsonStr(id) + "," + fields + "}";
}
static String lightPendingBody(const LightPendingEntry& e) {
  String fields = String("\"on\":") + (e.p.intended.on ? "true" : "false");
  if (e.p.cmdBri) fields += ",\"bri\":" + String(e.p.intended.bri);
  if (e.p.cmdColor) fields += ",\"color\":" + jsonStr(String(e.p.colorKey));
  return lightCommandBody(e.id, e.kind, fields);
}

static void lightRevertNotify(const LightPendingEntry& e, const String& detail) {
  if (!lightNotify) return;
  String msg = "Não confirmou: " + e.name + ". Voltou ao estado anterior.";
  if (detail.length() && detail.length() <= 60) msg = detail + " (" + e.name + ")";
  lightNotify(msg);
}

// Porta de entrada dos toques. Devolve false sem comandar nada quando a
// leitura não permite (toast explica); PartyLight mantém o caminho
// próprio de quem chama (guardas de versão/ocupado) e não entra aqui.
static bool lightGate(const LightItem& it) {
  if (it.kind == "partylight") return false;
  LightPendingEntry* e = lightEntry(it.id);
  if (e && e->p.active) return true;   // continua a sequência já aceita
  if (lightCanCommand(it)) return true;
  if (lightNotify) {
    if (it.stale && it.staleAgeS > panellightcmd::STALE_MAX_AGE_S)
      lightNotify("Leitura em cache antiga desta luz. Nada foi comandado.");
    else
      lightNotify("Sem leitura desta luz. Nada foi comandado.");
  }
  return false;
}
static LightPendingEntry* lightBegin(const LightItem& it) {
  LightPendingEntry* e = lightEntry(it.id, true);
  e->kind = it.kind;
  e->name = it.name;
  return e;
}
static bool lightToggle(const LightItem& it, uint32_t now) {
  if (!lightGate(it)) return false;
  LightItem shown = lightDisplay(it, now);
  LightPendingEntry* e = lightBegin(it);
  panellightcmd::touchOn(e->p, !shown.on, now, ++lightSeqCounter, lightStateOf(it));
  return true;
}
static bool lightSetOn(const LightItem& it, bool on, uint32_t now) {
  if (!lightGate(it)) return false;
  LightPendingEntry* e = lightBegin(it);
  panellightcmd::touchOn(e->p, on, now, ++lightSeqCounter, lightStateOf(it));
  return true;
}
static bool lightBri(const LightItem& it, int bri, uint32_t now) {
  if (!lightGate(it)) return false;
  LightPendingEntry* e = lightBegin(it);
  panellightcmd::touchBri(e->p, bri, now, ++lightSeqCounter, lightStateOf(it));
  return true;
}
static bool lightColor(const LightItem& it, const String& key, int r, int g, int b,
                       uint32_t now) {
  if (!lightGate(it)) return false;
  LightPendingEntry* e = lightBegin(it);
  panellightcmd::touchColor(e->p, key.c_str(), r, g, b, now, ++lightSeqCounter,
                            lightStateOf(it));
  return true;
}

// Volta periódica da tarefa da tela: consome resultados da rede, despacha
// o comando final quando a coalescência fecha, aplica timeouts e avisa
// mudança de selo. Devolve true se a tela precisa de um quadro novo.
static bool lightTick(uint32_t now, const std::vector<LightResult>& results) {
  bool changed = false;
  for (const auto& res : results) {
    LightPendingEntry* e = lightEntry(res.id);
    if (!e || !e->p.active || e->p.seq != res.seq) continue;   // retorno atrasado
    if (res.outcome == 0) {
      panellightcmd::markStarted(e->p, res.seq, now);
    } else {
      String name = e->name;
      panellightcmd::Event ev = panellightcmd::onReply(
          e->p, res.seq, res.outcome == 2, res.outcome == 1, res.outcome == 2, now);
      if (ev == panellightcmd::Event::Reverted) {
        LightPendingEntry copy = *e; copy.name = name;
        lightRevertNotify(copy, res.message);
      }
      if (ev != panellightcmd::Event::None) changed = true;
    }
  }
  for (auto& e : lightPendings) {
    if (!e.p.active) continue;
    if (panellightcmd::dueToSend(e.p, now)) {
      String body = lightPendingBody(e);
      panellightcmd::markQueued(e.p);
      if (!lightDispatch || !lightDispatch(body, e.id, e.p.seq)) {
        panellightcmd::clear(e.p);   // recusado já com aviso (offline/fila)
        changed = true;
        continue;
      }
      changed = true;
    }
    if (e.p.active && panellightcmd::tick(e.p, now) == panellightcmd::Event::Reverted) {
      lightRevertNotify(e, "");
      changed = true;
      continue;
    }
    int seal = e.p.active ? panellightcmd::sealOf(e.p.phase, e.p.lastTouchAt, now) : 0;
    if (seal != e.lastSeal) { e.lastSeal = seal; changed = true; }
  }
  return changed;
}

// Leitura nova do Pi: guarda o último estado fresco conhecido, retém
// cache quando o servidor antigo manda ok=false passageiro (sem declarar
// falhas) e confirma/reverte pendentes aceitos pelo estado seguinte.
// Devolve true se algum pendente encerrou (quadro novo).
static bool lightObserve(std::vector<LightItem>& items, uint32_t now) {
  bool changed = false;
  for (auto& it : items) {
    if (it.ok && !it.stale) {
      LightKnownEntry* known = nullptr;
      for (auto& k : lightLastKnown) if (k.id == it.id) known = &k;
      if (!known) { lightLastKnown.push_back(LightKnownEntry()); known = &lightLastKnown.back(); known->id = it.id; }
      known->state = lightStateOf(it);
      known->at = now;
    } else if (!it.ok && !it.stale && it.fails == 0) {
      for (const auto& k : lightLastKnown) {
        if (k.id != it.id) continue;
        if (panellightcmd::retainCache(true, k.at, now)) {
          it.ok = true;
          it.stale = true;
          it.staleAgeS = (int)((now - k.at) / 1000);
          it.on = k.state.on; it.bri = k.state.bri;
          it.r = k.state.r; it.g = k.state.g; it.b = k.state.b;
        }
        break;
      }
    }
    LightPendingEntry* e = lightEntry(it.id);
    if (e && e->p.active) {
      panellightcmd::Event ev = panellightcmd::observe(
          e->p, lightStateOf(it), lightReading(it), now);
      if (ev == panellightcmd::Event::Reverted) lightRevertNotify(*e, "");
      if (ev != panellightcmd::Event::None) changed = true;
    }
  }
  return changed;
}
