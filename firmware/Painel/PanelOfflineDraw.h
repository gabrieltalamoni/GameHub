// GameHub Guition — selo do modo offline gracioso (estado em PanelOffline.h).
// Incluir depois de PanelGfx26.h.
//
// Pílula discreta no rodapé, sobre a última tela válida em cache: não muda
// layout nem áreas de toque, não registra botão. O texto só muda de minuto
// em minuto, então o quadro que o atualiza é o mesmo do relógio (item 1),
// nunca um redesenho por segundo. Some no primeiro quadro após a reconexão.
#pragma once
#include "PanelOffline.h"

namespace paneloffline {

// Interface 2.6 (primitivas g26).
inline void drawBadge26(const Tracker& t, uint32_t now) {
  if (!t.offline) return;
  char buf[96];
  label(t, now, buf, sizeof(buf));
  if (!buf[0]) return;
  int pw = g26Width(F26_M18, buf) + 64, ph = 38;
  int px = (SCREEN_W - pw) / 2, py = H - ph - 8;
  g26Round(px, py, pw, ph, 19, 0x17191Au, 238);
  g26Stroke(px, py, pw, ph, 19, 2, 0xFFBC73u);
  g26Circle(px + 24, py + ph / 2, 6, 0xFF929Fu);
  g26Text(buf, px + 42, py + ph / 2, F26_M18, 0xF5F5F5u, pw - 54, middle_left);
}

// Interface 2.5 de retorno (mesmo atlas g26, já carregado nas duas).
inline void drawBadge25(const Tracker& t, uint32_t now) {
  if (!t.offline) return;
  char buf[96];
  label(t, now, buf, sizeof(buf));
  if (!buf[0]) return;
  int pw = g26Width(F26_M18, buf) + 64, ph = 38;
  int px = (SCREEN_W - pw) / 2, py = H - ph - 8;
  g26Round(px, py, pw, ph, 19, 0x17191Au, 238);
  g26Stroke(px, py, pw, ph, 19, 2, 0xFFBC73u);
  g26Circle(px + 24, py + ph / 2, 6, 0xFF929Fu);
  g26Text(buf, px + 42, py + ph / 2, F26_M18, 0xF5F5F5u, pw - 54, middle_left);
}

}  // namespace paneloffline
