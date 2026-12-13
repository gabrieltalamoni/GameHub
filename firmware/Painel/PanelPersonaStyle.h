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

// Cor de identidade do Persona: vermelho (padrão de quem já usa) ou
// neutro grafite (aprovado pelo dono). Persistida na NVS; valor fora do
// intervalo volta ao vermelho, sem mudar a tela de ninguém sozinho.
enum class PersonaColor : int { Red = 0, Neutral = 1 };
inline PersonaColor normalizeColor(int saved) {
  return saved == 1 ? PersonaColor::Neutral : PersonaColor::Red;
}
inline const char* colorLabel(PersonaColor c) {
  return c == PersonaColor::Neutral ? "Neutro grafite" : "Vermelho";
}
// Paleta da identidade: accent preenche a lateral/cunha, accentOnWhite é
// o texto sobre o bloco ativo branco e accentText é a identidade legível
// sobre o fundo escuro (grafite puro sumiria como texto).
struct Palette { uint32_t accent, accentDark, accentOnWhite, accentText, accentBorder; };
inline Palette palette(PersonaColor c, bool night) {
  if (c == PersonaColor::Neutral)
    return {0x3A3D42u, 0x23262Bu, 0x23262Bu, 0x9AA3AFu, 0x565E68u};
  uint32_t red = night ? 0x8F031Bu : 0xD90429u;
  return {red, 0x8F031Bu, 0xD90429u, red, red};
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
  // Bloco compacto (grade de 7-8 luzes com a faixa Tuya embaixo):
  // power e −/+ encolhem um pouco para nunca se sobreporem.
  bool compact = h < 154;
  g.btnW = 118; g.btnH = compact ? 48 : 52;
  g.btnY = h - g.btnH - (compact ? 8 : 12);
  g.minusX = w - g.btnW * 2 - 28;
  g.plusX = w - g.btnW - 14;
  g.powerW = 96; g.powerH = compact ? 64 : 80;
  g.powerX = w - g.powerW - 8;
  g.powerY = 2;
  g.powerCx = g.powerX + g.powerW / 2;
  g.powerCy = g.powerY + g.powerH / 2;
  g.powerR = compact ? 20 : 24;
  g.bodyW = g.powerX - 8;                       // folga de 8 px do símbolo
  g.bodyH = h - g.btnH - 18;
  return g;
}

// Interruptores Tuya na página Luzes Persona (regressão corrigida: o
// rodapé "Casa (Tuya)" do visual atual não existia no Persona e os
// Botões 1-4 sumiram da tela). Só item publicado como luz comanda;
// portão/fechadura e demais itens sem luz são somente leitura.
inline bool tuyaCommandable(bool light) { return light; }
static constexpr uint32_t TUYA_PENDING_MS = 15000;
// Estado exibido: o pretendido enquanto o comando não confirma no
// /api/panel; confirmação (estado igual) ou prazo vencido volta ao real.
inline bool tuyaDisplayOn(bool publishedOn, bool pending, bool intendedOn,
                          uint32_t pendingAgeMs) {
  if (!pending || pendingAgeMs >= TUYA_PENDING_MS) return publishedOn;
  return intendedOn;
}
inline bool tuyaStillPending(bool publishedOn, bool pending, bool intendedOn,
                             uint32_t pendingAgeMs) {
  return pending && pendingAgeMs < TUYA_PENDING_MS && publishedOn != intendedOn;
}

// Layout da página Luzes Persona: grade de luzes + faixa Tuya, sem
// sobrepor a barra da base (botão em y=714). Alvos sempre grandes.
struct LightsLayout {
  int gridY, rowH, rowGap, rows;
  int tuyaLabelY, tuyaY, tuyaBlockH, tuyaCols, tuyaRows;
  bool showTuya;
};
inline LightsLayout lightsLayout(int lightCount, int tuyaCount) {
  LightsLayout l{};
  int lights = lightCount < 0 ? 0 : lightCount > 8 ? 8 : lightCount;
  int tuya = tuyaCount < 0 ? 0 : tuyaCount > 8 ? 8 : tuyaCount;
  l.gridY = 84;
  l.rows = lights == 0 ? 0 : (lights + 2) / 3;
  l.rowGap = 16;
  l.showTuya = tuya > 0;
  l.tuyaCols = tuya > 6 ? 4 : 3;
  l.tuyaRows = tuya == 0 ? 0 : (tuya + l.tuyaCols - 1) / l.tuyaCols;
  if (!l.showTuya) {
    l.rowH = 154;
    l.tuyaLabelY = l.tuyaY = l.tuyaBlockH = 0;
    return l;
  }
  // Com Tuya: 1-2 fileiras de luzes mantêm o bloco cheio; 3 fileiras
  // (7-8 luzes) usam o bloco compacto para a faixa caber inteira.
  l.rowH = l.rows >= 3 ? 132 : 154;
  int gridBottom = l.rows == 0 ? l.gridY
                               : l.gridY + l.rows * l.rowH + (l.rows - 1) * l.rowGap;
  l.tuyaLabelY = gridBottom + 26;
  l.tuyaY = l.tuyaLabelY + 24;
  l.tuyaBlockH = l.rows >= 3 ? 60 : 76;
  return l;
}
inline int tuyaBlockW(int cols) { return (936 - (cols - 1) * 16) / cols; }
inline bool rectsOverlap(int ax, int ay, int aw, int ah,
                         int bx, int by, int bw, int bh) {
  return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

}  // namespace panelpersona
