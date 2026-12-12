#pragma once
// GameHub Guition — comando de luz rápido e honesto (lógica pura).
//
// Relato do dono após a OTA Persona: "o enviando ficou longo o retorno e
// deu sem leitura dessa luz". Causas no firmware antigo: um comando por vez
// (o segundo toque era recusado), selo único de 20 s sem mudar de fase e
// qualquer ok=false do Pi virando "sem leitura" na hora, mesmo com estado
// conhecido segundos antes.
//
// Este cabeçalho guarda, por luz, o estado pretendido (otimista) sem
// afirmar confirmação:
//   - toque mostra já o estado pretendido, com selo "enviando…";
//   - toques rápidos (+/−, liga/desliga, cor) coalescem: um comando final
//     sai após COALESCE_MS sem novo toque, substituindo o ainda não enviado;
//   - servidor novo pode responder "aceito" (accepted sem confirmed): o
//     selo vira "aguardando…" e só o estado seguinte que confere com o
//     pretendido confirma; servidor antigo responde o resultado final no
//     próprio POST (ok=true confirma, ok=false reverte);
//   - falha, timeout ou leitura fresca contradizendo após a janela de
//     graça revertem ao estado anterior (quem chama avisa com toast);
//   - leitura em cache recente (stale/cache do Pi, ou último estado
//     conhecido retido por RETAIN_MS quando o Pi antigo manda ok=false
//     passageiro) continua comandável e marcada "cache"; sem leitura de
//     verdade (nunca houve, ou cache velho) não comanda; Pi offline não
//     comanda (o portão de offline continua em sendCommand).
//
// Sem Arduino: testável no host em firmware/tests/test_panel_light_cmd.cpp.
// O registro por luz (ids, corpo do comando, fila) fica em
// PanelLightState.h; a rede, em PanelNet.h.
#include <cstdint>
#include <cstring>

namespace panellightcmd {

// Janela de coalescência: toques seguidos viram um comando final.
static constexpr uint32_t COALESCE_MS = 400;
// Selo muda de "enviando…" para "aguardando…" depois disto (feedback de
// que está demorando, sem bloquear navegação nem outras luzes).
static constexpr uint32_t SEAL_WAIT_MS = 4000;
// Sem resposta do POST (servidor antigo lento no BLE): reverte. O timeout
// HTTP do comando de luz fica abaixo disto para a falha chegar antes.
static constexpr uint32_t REPLY_TIMEOUT_MS = 30000;
// Aceito pelo servidor novo, sem confirmação no estado seguinte: reverte.
static constexpr uint32_t CONFIRM_TIMEOUT_MS = 45000;
// Na fila atrás de outro comando, sem nem começar: reverte.
static constexpr uint32_t QUEUE_TIMEOUT_MS = 45000;
// Leitura fresca contradizendo só reverte depois desta graça do aceite
// (o BLE pode ainda estar aplicando) e em duas leituras seguidas.
static constexpr uint32_t CONTRADICT_GRACE_MS = 8000;
// Último estado conhecido retido quando o Pi manda ok=false sem stale:
// dentro disto é cache comandável; depois, sem leitura de verdade.
static constexpr uint32_t RETAIN_MS = 120000;
// Cache declarado pelo Pi com idade conhecida acima disto não comanda
// (mostra o estado marcado cache, mas não finge que é recente).
static constexpr int STALE_MAX_AGE_S = 300;

inline int32_t elapsed(uint32_t now, uint32_t since) { return (int32_t)(now - since); }
inline int clampBri(int v) { return v < 5 ? 5 : v > 100 ? 100 : v; }

// Estado de uma luz como publicado/conhecido. bri -1 = sem brilho.
struct State {
  bool on = false;
  int bri = -1;
  int r = 0, g = 0, b = 0;
};

// Como a leitura atual deve ser tratada.
enum class Reading { Unknown, Fresh, Stale };

// configured/ok/stale vêm do Pi; dataCurrent/serverAlive do canal com o Pi
// (PanelOffline.h). Pi offline (sem dado atual) nunca é comandável, nem
// com stale: é o offline gracioso de sempre.
inline Reading readingOf(bool configured, bool ok, bool stale, int staleAgeS,
                         bool dataCurrent, bool serverAlive) {
  if (!configured || !dataCurrent || !serverAlive) return Reading::Unknown;
  if (ok && !stale) return Reading::Fresh;
  if (stale && (staleAgeS < 0 || staleAgeS <= STALE_MAX_AGE_S)) return Reading::Stale;
  return Reading::Unknown;
}
inline bool canCommand(Reading r) { return r != Reading::Unknown; }

// ok=false passageiro do servidor antigo: reter o último conhecido como
// cache só dentro da janela; sem conhecido anterior, nada a reter.
inline bool retainCache(bool hadKnown, uint32_t knownAt, uint32_t now) {
  return hadKnown && knownAt != 0 && elapsed(now, knownAt) >= 0 &&
         (uint32_t)elapsed(now, knownAt) <= RETAIN_MS;
}

enum class Phase { Idle, Coalescing, Sending, Accepted };
enum class Event { None, Confirmed, Reverted };

// Selo discreto do bloco: 0 nenhum, 1 enviando, 2 aguardando.
inline int sealOf(Phase phase, uint32_t touchedAt, uint32_t now) {
  if (phase == Phase::Idle) return 0;
  if (phase == Phase::Accepted) return 2;
  return elapsed(now, touchedAt) >= (int32_t)SEAL_WAIT_MS ? 2 : 1;
}

struct Pending {
  bool active = false;
  uint32_t seq = 0;          // distingue este comando de retornos atrasados
  Phase phase = Phase::Idle;
  State base;                // estado anterior (para onde reverte)
  State intended;            // estado pretendido mostrado na hora
  bool cmdOn = false;        // campos que o comando final carrega
  bool cmdBri = false;
  bool cmdColor = false;
  char colorKey[24] = "";    // cor por chave do Pi ("" = sem cor no comando)
  uint32_t touchedAt = 0;    // primeiro toque desta sequência
  uint32_t lastTouchAt = 0;  // último toque (janela de coalescência/selo)
  uint32_t sentAt = 0;       // POST começou (0 = ainda na fila)
  uint32_t acceptedAt = 0;
  int contradict = 0;        // leituras frescas seguidas contradizendo
};

inline void clear(Pending& p) { p = Pending(); }

// Começa (ou continua) a sequência otimista desta luz. base só é gravado
// no primeiro toque: reverter volta ao estado de antes da sequência.
inline void beginTouch(Pending& p, const State& current, uint32_t now, uint32_t seq) {
  if (!p.active) {
    p.active = true;
    p.base = current;
    p.intended = current;
    p.touchedAt = now;
    p.cmdOn = p.cmdBri = p.cmdColor = false;
    p.colorKey[0] = '\0';
    p.sentAt = 0;
    p.acceptedAt = 0;
    p.contradict = 0;
  }
  p.seq = seq;
  p.lastTouchAt = now;
  // Toque novo com comando já enviado/aceito não volta a coalescer o que
  // já saiu: vira sequência nova sobre o pretendido atual (o registro
  // enfileira outro comando; o retorno do anterior é ignorado por seq).
  if (p.phase == Phase::Idle) p.phase = Phase::Coalescing;
}

// Liga/desliga pretendido. Desligar descarta brilho/cor pendentes ainda
// não enviados (comando final é só on=false); ligar mantém o brilho.
inline void touchOn(Pending& p, bool on, uint32_t now, uint32_t seq, const State& current) {
  bool wasSent = p.active && (p.phase == Phase::Sending || p.phase == Phase::Accepted);
  if (wasSent) { State keep = p.intended; clear(p); beginTouch(p, keep, now, seq); }
  else beginTouch(p, current, now, seq);
  p.intended.on = on;
  p.cmdOn = true;
  if (!on) { p.cmdBri = false; p.cmdColor = false; p.colorKey[0] = '\0'; }
  if (p.phase == Phase::Idle) p.phase = Phase::Coalescing;
  p.lastTouchAt = now;
}

// Brilho pretendido (liga junto, como os comandos de sempre).
inline void touchBri(Pending& p, int bri, uint32_t now, uint32_t seq, const State& current) {
  bool wasSent = p.active && (p.phase == Phase::Sending || p.phase == Phase::Accepted);
  if (wasSent) { State keep = p.intended; clear(p); beginTouch(p, keep, now, seq); }
  else beginTouch(p, current, now, seq);
  p.intended.on = true;
  p.intended.bri = clampBri(bri);
  p.cmdOn = true;
  p.cmdBri = true;
  if (p.phase == Phase::Idle) p.phase = Phase::Coalescing;
  p.lastTouchAt = now;
}

// Cor pretendida (liga junto); rgb é só para mostrar já, a chave comanda.
inline void touchColor(Pending& p, const char* key, int r, int g, int b,
                       uint32_t now, uint32_t seq, const State& current) {
  bool wasSent = p.active && (p.phase == Phase::Sending || p.phase == Phase::Accepted);
  if (wasSent) { State keep = p.intended; clear(p); beginTouch(p, keep, now, seq); }
  else beginTouch(p, current, now, seq);
  p.intended.on = true;
  p.intended.r = r; p.intended.g = g; p.intended.b = b;
  p.cmdOn = true;
  p.cmdColor = true;
  std::strncpy(p.colorKey, key ? key : "", sizeof(p.colorKey) - 1);
  p.colorKey[sizeof(p.colorKey) - 1] = '\0';
  if (p.phase == Phase::Idle) p.phase = Phase::Coalescing;
  p.lastTouchAt = now;
}

// Comando final pode sair: janela de coalescência fechou sem novo toque.
inline bool dueToSend(const Pending& p, uint32_t now) {
  return p.active && p.phase == Phase::Coalescing &&
         elapsed(now, p.lastTouchAt) >= (int32_t)COALESCE_MS;
}
inline void markQueued(Pending& p) {
  if (p.active && p.phase == Phase::Coalescing) p.phase = Phase::Sending;
}
inline void markStarted(Pending& p, uint32_t seq, uint32_t now) {
  if (p.active && p.seq == seq && !p.sentAt) p.sentAt = now;
}

// Resposta do POST. accepted sem confirmed = servidor novo aceitou e o
// BLE segue em andamento; confirmed (ou ok final do servidor antigo)
// encerra; falha reverte. seq diferente = retorno atrasado, ignorado.
inline Event onReply(Pending& p, uint32_t seq, bool ok, bool accepted, bool confirmed,
                     uint32_t now) {
  if (!p.active || p.seq != seq) return Event::None;
  if (confirmed || (ok && !accepted)) { clear(p); return Event::Confirmed; }
  if (accepted) {
    p.phase = Phase::Accepted;
    p.acceptedAt = now;
    p.contradict = 0;
    return Event::None;
  }
  clear(p);
  return Event::Reverted;
}

// O estado seguinte confere com o pretendido? Só os campos comandados;
// brilho com tolerância de arredondamento do aparelho.
inline bool matches(const Pending& p, const State& s) {
  if (p.cmdOn && s.on != p.intended.on) return false;
  if (p.cmdBri && p.intended.on) {
    if (s.bri < 0) return false;
    int d = s.bri - p.intended.bri;
    if (d < -2 || d > 2) return false;
  }
  if (p.cmdColor && p.intended.on) {
    auto near = [](int a, int b) { int d = a - b; return d >= -12 && d <= 12; };
    if (!near(s.r, p.intended.r) || !near(s.g, p.intended.g) || !near(s.b, p.intended.b))
      return false;
  }
  return true;
}

// Leitura nova do Pi para esta luz. Só confirma/contradiz depois do
// aceite: durante o envio o estado velho (ou stale) não é prova de nada,
// e leitura stale nunca confirma nem reverte.
inline Event observe(Pending& p, const State& s, Reading reading, uint32_t now) {
  if (!p.active || p.phase != Phase::Accepted || reading != Reading::Fresh)
    return Event::None;
  if (matches(p, s)) { clear(p); return Event::Confirmed; }
  if (elapsed(now, p.acceptedAt) < (int32_t)CONTRADICT_GRACE_MS) return Event::None;
  if (++p.contradict >= 2) { clear(p); return Event::Reverted; }
  return Event::None;
}

// Timeout final por fase. Reverte (quem chama avisa); nunca fica selo
// pendurado sem fim.
inline Event tick(Pending& p, uint32_t now) {
  if (!p.active) return Event::None;
  bool expired = false;
  if (p.phase == Phase::Accepted)
    expired = elapsed(now, p.acceptedAt) >= (int32_t)CONFIRM_TIMEOUT_MS;
  else if (p.phase == Phase::Sending && p.sentAt)
    expired = elapsed(now, p.sentAt) >= (int32_t)REPLY_TIMEOUT_MS;
  else
    expired = elapsed(now, p.touchedAt) >= (int32_t)QUEUE_TIMEOUT_MS;
  if (!expired) return Event::None;
  clear(p);
  return Event::Reverted;
}

}  // namespace panellightcmd
