#pragma once
// GameHub Guition — lógica pura do estilo Persona (sem Arduino/desenho).
// Seleção persistida, navegação lateral completa e intensidade que
// preenche na proporção da porcentagem e volta ao vazado.
#include <cstdint>

namespace panelpersona {

enum class UiStyle : int { Current = 0, Persona = 1 };
inline UiStyle normalizeUi(int saved) {
  return saved == 1 ? UiStyle::Persona : UiStyle::Current;
}
inline const char* uiLabel(UiStyle s) {
  return s == UiStyle::Persona ? "Persona" : "Atual";
}

// Ordem aprovada da lateral de nomes enxuta. Os códigos são os valores do
// enum Tab do Model.h, repetidos aqui para a lógica pura não depender dele:
// HOME=11 CASA=0 LUZES=1 LEDS=2 PC=3 TV=4 JOGOS=5 CONSOLES=6 CAMERAS=10
// HISTORY=8 SHUTDOWN=7 PANEL=9.
inline constexpr int NAV_COUNT = 12;
inline constexpr int NAV_TABS[NAV_COUNT] = {11, 0, 1, 2, 3, 4, 5, 6, 10, 8, 7, 9};
inline constexpr const char* NAV_LABELS[NAV_COUNT] = {
    "Início", "Casa", "Luzes", "LEDs", "PC", "TV",
    "Jogos", "Consoles", "Câmeras", "Histórico", "Desligar", "Configurações"};
// Rótulos como aparecem na lateral Persona (condensada itálica, caixa alta
// com tracking; "LEDs" mantém a grafia). Literais porque o toUpperCase do
// Arduino só cobre ASCII e quebraria os acentos (CONFIGURAÇõES).
inline constexpr const char* NAV_LABELS_DISPLAY[NAV_COUNT] = {
    "INÍCIO", "CASA", "LUZES", "LEDs", "PC", "TV",
    "JOGOS", "CONSOLES", "CÂMERAS", "HISTÓRICO", "DESLIGAR", "CONFIGURAÇÕES"};
inline int navIndexForTab(int tab) {
  for (int i = 0; i < NAV_COUNT; i++) if (NAV_TABS[i] == tab) return i;
  if (tab == 12) return 1;   // menu Casa acende Casa
  if (tab == 13) return 4;   // menu Equipamentos acende PC
  return 0;
}

// Intensidade: preenche junto com o toque, segura ~4 s depois do último
// toque (pedido do dono: 3 a 5 s) e some em 0,8 s voltando ao vazado.
// Toque novo durante a permanência ou o sumiço reabre na hora e reinicia
// a contagem. Nada se arrasta. Se o comando ainda estiver pendente quando
// o preenchimento acabar, só o selo discreto de enviando/aguardando fica.
struct Intensity {
  int key = -1;              // luz ajustada (índice/hash estável de quem chama)
  int percent = 0;
  uint32_t lastTouchAt = 0;
  bool active = false;
};
inline int clampPercent(int v) { return v < 0 ? 0 : v > 100 ? 100 : v; }
inline void intensityTouch(Intensity& s, int key, int percent, uint32_t now) {
  s.key = key;
  s.percent = clampPercent(percent);
  s.lastTouchAt = now;
  s.active = true;
}
static constexpr uint32_t INTENSITY_HOLD_MS = 4000;  // permanência (dono: 3-5 s)
static constexpr uint32_t INTENSITY_FADE_MS = 800;   // sumiço suave ao vazado
// Alfa do preenchimento 0..255 no instante now.
inline int intensityAlpha(const Intensity& s, uint32_t now) {
  if (!s.active) return 0;
  uint32_t age = now - s.lastTouchAt;
  if (age <= INTENSITY_HOLD_MS) return 255;
  if (age >= INTENSITY_HOLD_MS + INTENSITY_FADE_MS) return 0;
  // 4-5 passos de transparência em 800 ms.
  uint32_t step = (age - INTENSITY_HOLD_MS) / 200;          // 0..3, some aos 800 ms
  int alpha = 255 - (int)(step + 1) * 51;
  return alpha < 0 ? 0 : alpha;
}
inline bool intensityVisible(const Intensity& s, int key, uint32_t now) {
  return s.active && s.key == key && intensityAlpha(s, now) > 0;
}
inline bool intensityAnimating(const Intensity& s, uint32_t now) {
  return s.active && (now - s.lastTouchAt) < INTENSITY_HOLD_MS + INTENSITY_FADE_MS;
}
// Largura preenchida dentro de um bloco de largura w.
inline int fillWidth(int w, int percent) {
  if (w <= 0) return 0;
  return w * clampPercent(percent) / 100;
}

// Símbolo de power minimalista do bloco de luz (pedido do dono): só o
// símbolo on/off, grande para toque impreciso, no canto superior direito,
// com folga dos botões −/+ (rodapé direito) e do corpo do bloco (que
// mantém o comportamento atual à esquerda). Coordenadas relativas ao bloco.
struct LightGeom {
  int powerCx, powerCy, powerR;                 // centro/raio do símbolo
  int powerX, powerY, powerW, powerH;           // alvo de toque do símbolo
  int minusX, plusX, btnY, btnW, btnH;         // − e +
  int bodyW, bodyH;                             // corpo (detalhe/comando)
};
inline LightGeom lightGeom(int w, int h) {
  LightGeom g;
  g.btnW = 118; g.btnH = 52; g.btnY = h - g.btnH - 12;
  g.minusX = w - g.btnW * 2 - 28;
  g.plusX = w - g.btnW - 14;
  g.powerW = 96; g.powerH = 80;
  g.powerX = w - g.powerW - 8;
  g.powerY = 2;
  g.powerCx = g.powerX + g.powerW / 2;
  g.powerCy = g.powerY + g.powerH / 2;
  g.powerR = 24;
  g.bodyW = g.powerX - 8;                       // folga de 8 px do símbolo
  g.bodyH = h - g.btnH - 18;
  return g;
}
inline bool rectsOverlap(int ax, int ay, int aw, int ah,
                         int bx, int by, int bw, int bh) {
  return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

}  // namespace panelpersona
