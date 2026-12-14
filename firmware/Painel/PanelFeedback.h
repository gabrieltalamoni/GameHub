// GameHub Guition — confirmação visual de toque e de comando pendente.
//
// O toque só era percebido no quadro seguinte (render de ~180-390 ms) e um
// comando BLE leva 5-10 s sem retorno na tela, o que gerava toque repetido.
// Este cabeçalho guarda só o estado transitório:
//   - destaque do botão tocado, desenhado já no "down" sobre o quadro atual
//     (sem redesenhar a tela) e apagado pelo próximo quadro completo ou por
//     timeout curto após soltar o dedo;
//   - comando pendente: botão do comando com borda e selo "enviando…" até o
//     estado seguinte do Pi confirmar, até chegar o retorno do comando ou
//     até o timeout. A navegação continua livre; repetir o comando já era
//     barrado por commandBusy em sendCommand().
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_feedback.cpp. O desenho fica em
// PanelFeedbackDraw.h (depende das primitivas 2.6).
#pragma once
#include <cstdint>

namespace panelfeedback {

struct Rect { int x = 0, y = 0, w = 0, h = 0; int skew = 0; };  // skew: diagonal Persona (0 = retângulo)

struct Point { int x = 0, y = 0; };
// Cantos do contorno expandido: com skew, a base desloca o mesmo tanto
// que o bloco Persona, então o destaque acompanha o paralelogramo.
inline void outlineCorners(const Rect& r, int pad, Point out[4]) {
  out[0] = {r.x - pad, r.y - pad};
  out[1] = {r.x + r.w + pad, r.y - pad};
  out[2] = {r.x + r.skew + r.w + pad, r.y + r.h + pad};
  out[3] = {r.x + r.skew - pad, r.y + r.h + pad};
}

// Tempo que o destaque fica após soltar, se nenhum quadro completo vier antes.
static constexpr uint32_t PRESS_MS = 600;
// Comandos comuns (luzes BLE levam 5-10 s). Jobs de console/desligamento têm
// timeout próprio, maior, passado por quem inicia o pendente.
static constexpr uint32_t PENDING_MS = 20000;

// Diferença com sinal: funciona na virada do millis() (49 dias).
inline int32_t elapsed(uint32_t now, uint32_t since) { return (int32_t)(now - since); }

struct Press {
  bool active = false;
  Rect rect;
  uint32_t startedAt = 0;
};

inline void startPress(Press& p, Rect rect, uint32_t now) {
  p.active = rect.w > 0 && rect.h > 0;
  p.rect = rect;
  p.startedAt = now;
}

// Visível enquanto o dedo está na tela; depois, só até PRESS_MS do início.
// Um quadro completo apaga o destaque chamando clearPress().
inline bool pressVisible(const Press& p, uint32_t now, bool touching) {
  return p.active && (touching || elapsed(now, p.startedAt) < (int32_t)PRESS_MS);
}
inline bool pressExpired(const Press& p, uint32_t now, bool touching) {
  return p.active && !pressVisible(p, now, touching);
}
inline void clearPress(Press& p) { p.active = false; }

struct Pending {
  bool active = false;
  Rect rect;
  uint32_t startedAt = 0;
  uint32_t timeoutMs = PENDING_MS;
  uint32_t seq = 0;   // distingue um comando do seguinte
};

inline void startPending(Pending& p, Rect rect, uint32_t now, uint32_t timeoutMs = PENDING_MS) {
  p.active = true;
  p.rect = rect;
  p.startedAt = now;
  p.timeoutMs = timeoutMs ? timeoutMs : PENDING_MS;
  p.seq++;
}

inline bool pendingExpired(const Pending& p, uint32_t now) {
  return p.active && elapsed(now, p.startedAt) >= (int32_t)p.timeoutMs;
}
inline bool pendingVisible(const Pending& p, uint32_t now) {
  return p.active && !pendingExpired(p, now);
}
// Encerra só se for o mesmo comando (um retorno atrasado não apaga o selo do
// comando seguinte). seq 0 = encerra qualquer um.
inline bool finishPending(Pending& p, uint32_t seq = 0) {
  if (!p.active || (seq && seq != p.seq)) return false;
  p.active = false;
  return true;
}

// Pontinhos do "enviando…": 0, 1 ou 2, trocando a cada 500 ms.
inline int pendingDots(const Pending& p, uint32_t now) {
  int32_t e = elapsed(now, p.startedAt);
  if (e < 0) e = 0;
  return (int)((e / 500) % 3);
}

}  // namespace panelfeedback
