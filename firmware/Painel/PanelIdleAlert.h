// GameHub Guition — atalhos do descanso e indicador de portão/janela.
//
// Descanso (relógio com clima após 15 min): o toque simples continua só
// acordando para o painel e é consumido, como antes. O atalho exige toque
// LONGO (LONG_PRESS_MS) sobre um dos dois cartões discretos desenhados no
// descanso — Iluminação à esquerda, Câmeras à direita — e só navega: o
// gesto em si não comanda dispositivo nenhum. Soltar antes do limiar, ou
// arrastar o dedo para longe do ponto inicial, volta a ser toque simples.
//
// Indicador do cabeçalho: portões e fechaduras são SOMENTE LEITURA; aqui
// só se resume o que o Pi já publica (home: window/gate, com o debounce de
// 30 s do sensor do portão do lado do Pi). Para não piscar com oscilação
// de sensor, abrir aparece na hora (é o aviso que importa), mas fechar ou
// trocar a contagem só vale depois de CLOSE_STABLE_MS estável. Sem dado
// fresco (offline/home velho), o indicador congela no último estado
// conhecido marcado como cache — nunca afirma estado atual.
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_idle_alert.cpp. O desenho fica em
// PanelIdleAlertDraw.h e nas telas de descanso.
#pragma once
#include <cstdint>
#include <cstdio>

namespace panelidlealert {

// ---- Atalhos do descanso ---------------------------------------------------

static constexpr uint32_t LONG_PRESS_MS = 900;
// Arrastar mais que isto cancela o atalho (volta a ser toque simples).
static constexpr int MOVE_CANCEL_PX = 60;

struct Rect { int x = 0, y = 0, w = 0, h = 0; };
// Cartões de atalho do descanso (1280x800, iguais nas interfaces 2.6 e 2.5,
// abaixo do relógio e acima da faixa de sensores).
static constexpr Rect LIGHTS_CHIP{140, 536, 260, 46};
static constexpr Rect CAMERAS_CHIP{440, 536, 260, 46};

enum class Shortcut { None, Lights, Cameras };

inline bool inside(const Rect& r, int x, int y) {
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}
inline Shortcut zoneAt(int x, int y) {
  if (inside(LIGHTS_CHIP, x, y)) return Shortcut::Lights;
  if (inside(CAMERAS_CHIP, x, y)) return Shortcut::Cameras;
  return Shortcut::None;
}

struct Gesture {
  bool active = false;      // dedo encostado no descanso
  bool fired = false;       // atalho já disparou neste toque
  bool cancelled = false;   // arrastou para longe: vira toque simples
  Shortcut zone = Shortcut::None;
  int startX = 0, startY = 0;
  uint32_t downAt = 0;
};

inline void gestureDown(Gesture& g, int x, int y, uint32_t now) {
  g.active = true;
  g.fired = false;
  g.cancelled = false;
  g.zone = zoneAt(x, y);
  g.startX = x;
  g.startY = y;
  g.downAt = now;
}

// Observação enquanto o dedo está na tela. Devolve o atalho no instante em
// que o toque longo completa sobre o cartão; None nos demais casos.
inline Shortcut gesturePoll(Gesture& g, int x, int y, uint32_t now) {
  if (!g.active || g.fired || g.cancelled || g.zone == Shortcut::None)
    return Shortcut::None;
  int dx = x - g.startX, dy = y - g.startY;
  if (dx * dx + dy * dy > MOVE_CANCEL_PX * MOVE_CANCEL_PX) {
    g.cancelled = true;
    return Shortcut::None;
  }
  if ((int32_t)(now - g.downAt) >= (int32_t)LONG_PRESS_MS) {
    g.fired = true;
    return g.zone;
  }
  return Shortcut::None;
}

// Soltou o dedo: true = toque simples, acordar para o painel (consumido).
// false = o atalho já navegou; a soltura também é consumida, sem acordar
// de novo nem tocar na tela de destino.
inline bool gestureUp(Gesture& g) {
  bool wake = g.active && !g.fired;
  g.active = false;
  return wake;
}

// ---- Indicador de portão/janela aberta -------------------------------------

struct Sample {
  bool online = false;
  bool open = false;
  bool gate = false;   // true = portão; false = janela
};

struct Counts {
  int gatesOpen = 0;
  int windowsOpen = 0;
  int unknown = 0;     // sensores sem leitura (offline)
  int total = 0;
  int openTotal() const { return gatesOpen + windowsOpen; }
  bool sameAs(const Counts& o) const {
    return gatesOpen == o.gatesOpen && windowsOpen == o.windowsOpen &&
           unknown == o.unknown && total == o.total;
  }
};

inline Counts countSamples(const Sample* samples, int n) {
  Counts c;
  if (!samples || n <= 0) return c;
  c.total = n;
  for (int i = 0; i < n; i++) {
    if (!samples[i].online) { c.unknown++; continue; }
    if (!samples[i].open) continue;
    if (samples[i].gate) c.gatesOpen++; else c.windowsOpen++;
  }
  return c;
}

// Fechar/trocar contagem precisa ficar estável esse tempo para valer;
// abrir vale na hora. Somado ao debounce de 30 s do Pi, o indicador não
// pisca com oscilação de sensor.
static constexpr uint32_t CLOSE_STABLE_MS = 15000;

struct Indicator {
  bool known = false;        // já houve leitura fresca alguma vez
  bool stale = false;        // mostrando cache (offline ou home velho)
  Counts shown;              // contagem exibida (última aplicada)
  Counts pending;            // contagem candidata aguardando estabilidade
  bool hasPending = false;
  uint32_t pendingSince = 0;
};

// Estado exibido no cabeçalho (só a tarefa da tela escreve).
inline Indicator doorIndicator;

// Alimenta com a leitura atual. fresh=false congela o exibido como cache.
// Devolve true se o que deve ser desenhado mudou (pedir quadro novo).
inline bool indicatorUpdate(Indicator& ind, const Counts& nowCounts,
                            bool fresh, uint32_t now) {
  bool wasStale = ind.stale;
  if (!fresh) {
    ind.stale = ind.known;   // sem leitura prévia não há cache para mostrar
    ind.hasPending = false;
    return ind.stale != wasStale;
  }
  ind.stale = false;
  if (!ind.known) {
    ind.known = true;
    ind.shown = nowCounts;
    ind.hasPending = false;
    return true;
  }
  if (nowCounts.sameAs(ind.shown)) {
    ind.hasPending = false;
    return wasStale;
  }
  // Abrir (mais abertos que o exibido) vale na hora.
  if (nowCounts.openTotal() > ind.shown.openTotal()) {
    ind.shown = nowCounts;
    ind.hasPending = false;
    return true;
  }
  // Fechar ou só mudar desconhecidos: espera estabilidade.
  if (!ind.hasPending || !nowCounts.sameAs(ind.pending)) {
    ind.pending = nowCounts;
    ind.hasPending = true;
    ind.pendingSince = now;
    return wasStale;
  }
  if ((int32_t)(now - ind.pendingSince) >= (int32_t)CLOSE_STABLE_MS) {
    ind.shown = nowCounts;
    ind.hasPending = false;
    return true;
  }
  return wasStale;
}

// Visível só quando há algo aberto no estado exibido (fresco ou cache).
inline bool indicatorVisible(const Indicator& ind) {
  return ind.known && ind.shown.openTotal() > 0;
}

// Rótulo curto do cabeçalho. Vazio quando não há o que mostrar. Em cache,
// sufixo "· cache" para não afirmar estado atual.
inline void indicatorLabel(const Indicator& ind, char* out, size_t outSize) {
  if (!out || !outSize) return;
  out[0] = '\0';
  if (!indicatorVisible(ind)) return;
  const Counts& c = ind.shown;
  const char* cache = ind.stale ? " · cache" : "";
  if (c.gatesOpen > 0 && c.windowsOpen > 0)
    std::snprintf(out, outSize, "Portão + %d %s abertos%s", c.windowsOpen,
                  c.windowsOpen == 1 ? "janela" : "janelas", cache);
  else if (c.gatesOpen > 0)
    std::snprintf(out, outSize, "%s%s", c.gatesOpen == 1 ? "Portão aberto" : "Portões abertos", cache);
  else
    std::snprintf(out, outSize, "%d %s%s", c.windowsOpen,
                  c.windowsOpen == 1 ? "janela aberta" : "janelas abertas", cache);
}

}  // namespace panelidlealert
