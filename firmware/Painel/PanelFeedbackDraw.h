// GameHub Guition — desenho do destaque de toque e do selo de comando
// pendente (estado em PanelFeedback.h). Incluir depois de PanelGfx26.h.
//
// Tudo é desenhado sobre o quadro que já está na tela, sem redesenhar a
// página: borda grossa no botão tocado e, para comando pendente, borda ciano
// com selo "enviando…" no canto do botão. O próximo quadro completo apaga os
// dois naturalmente. Não muda layout, textos permanentes nem áreas de toque.
#pragma once
#include "PanelFeedback.h"

namespace panelfeedback {

static constexpr uint32_t PRESS_COLOR = 0xC6FF00u;    // verde-limão da interface 2.6
static constexpr uint32_t PENDING_COLOR = 0x00CFEFu;  // ciano da interface 2.6
static constexpr uint32_t PILL_BG = 0x17191Au;
static constexpr uint32_t PILL_TEXT = 0xF5F5F5u;
// Persona Neutro grafite: contorno/selo em cinza claro legível, sem o
// verde-limão/ciano da 2.6. Quem sincroniza o estilo ajusta; o padrão
// continua o da interface atual.
static uint32_t pressColor = PRESS_COLOR;
static uint32_t pendingColor = PENDING_COLOR;
inline void setNeutralFeedback(bool neutral) {
  pressColor = neutral ? 0xE8EBEEu : PRESS_COLOR;
  pendingColor = neutral ? 0x9AA3AFu : PENDING_COLOR;
}

// Paralelogramo do Persona: preenchimento linha a linha e contorno nas
// quatro arestas, mesma diagonal dos blocos (skew da base).
inline void paraFill(int x, int y, int w, int h, int skew, uint32_t color, uint8_t a = 255) {
  for (int row = 0; row < h; row++) {
    int off = h > 1 ? skew * row / (h - 1) : 0;
    g26Fill(x + off, y + row, w, 1, color, a);
  }
}
inline void paraStroke(const Rect& r, int pad, int t, uint32_t color) {
  Point c[4];
  outlineCorners(r, pad, c);
  for (int i = 0; i < 4; i++)
    g26Line(c[i].x, c[i].y, c[(i + 1) % 4].x, c[(i + 1) % 4].y, t, color);
}

inline void drawPressHighlight(const Rect& r) {
  if (r.w <= 0 || r.h <= 0) return;
  if (r.skew) paraStroke(r, 2, 4, pressColor);
  else g26Stroke(r.x - 2, r.y - 2, r.w + 4, r.h + 4, 12, 4, pressColor);
}

inline void drawPendingMark(const Rect& r, int dots) {
  if (r.w <= 0 || r.h <= 0) return;
  if (r.skew) paraStroke(r, 2, 3, pendingColor);
  else g26Stroke(r.x - 2, r.y - 2, r.w + 4, r.h + 4, 12, 3, pendingColor);
  // Selo no canto superior direito do botão, preso à tela.
  const char* labels[3] = {"enviando.", "enviando..", "enviando..."};
  const char* label = labels[dots < 0 ? 0 : dots > 2 ? 2 : dots];
  int pw = g26Width(F26_M18, "enviando...") + 28, ph = 34;   // largura fixa: redesenhar só o selo não deixa resto
  int px = r.x + r.w - pw + 6, py = r.y - ph / 2;
  if (px < 4) px = 4;
  if (g26M.lw > 0 && px + pw > g26M.lw - 4) px = g26M.lw - 4 - pw;
  if (py < 4) py = r.y + 4;
  if (g26M.lh > 0 && py + ph > g26M.lh - 4) py = g26M.lh - 4 - ph;
  if (r.skew) {
    // Selo também inclinado no Persona, sem pílula reta por cima.
    paraFill(px, py, pw, ph, 8, PILL_BG, 245);
    paraStroke({px, py, pw, ph, 8}, 0, 2, pendingColor);
  } else {
    g26Round(px, py, pw, ph, 17, PILL_BG, 245);
    g26Stroke(px, py, pw, ph, 17, 2, pendingColor);
  }
  g26Text(label, px + pw / 2, py + ph / 2, F26_M18, PILL_TEXT, pw - 12, middle_center);
}

}  // namespace panelfeedback
