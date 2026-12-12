#pragma once
// GameHub Guition 2.6 — "Sala de jogos": menu lateral, sala ilustrada com as
// luzes e estados reais, iluminação, equipamentos, faixa de informações e
// cenas. Geometria de especificacao/layout-2.6.json (1280x800, inset 0).
// Reutiliza PanelData, comandos, confirmações e páginas da 2.5. Estado
// desconhecido nunca vira comando implícito; nada é inventado (sem zero falso).
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PanelGfx26.h"
#include "PanelAssets26.h"
#include "PanelSceneEvent.h"

// Paleta aprovada (layout-2.6.json), com tons auxiliares para superfícies.
static constexpr uint32_t G6_BG = 0x090B0Cu, G6_SURF = 0x242628u, G6_SURF2 = 0x17191Au;
static constexpr uint32_t G6_TEXT = 0xF5F5F5u, G6_LIME = 0xC6FF00u, G6_YEL = 0xFFCC00u;
static constexpr uint32_t G6_CYAN = 0x00CFEFu, G6_GRAY = 0x929292u, G6_SEP = 0xD7D7D7u;
static constexpr uint32_t G6_DIM = 0xB4B6B8u, G6_OFF = 0x4A4C4Eu, G6_RED = 0xFF6B6Bu;
// Fitas de cor única: Consoles em branco quente, teto em branco frio.
static constexpr uint32_t G6_CONSOLE_W = 0xFFC27Au, G6_CEILING_W = 0xDCEBFFu;
static constexpr uint32_t G6_WARM = 0xFFE2B8u, G6_TVLIGHT = 0x7FA8FFu, G6_MONLIGHT = 0x8FC8FFu;
static constexpr int G6_SIDEBAR = 74;
static constexpr int G6_PAGE_X = 74;          // páginas antigas são desenhadas a partir daqui
static constexpr int G6_ROOM_X = 96, G6_ROOM_Y = 124;

static uint32_t g6SceneFlashAt = 0;
static int g6SceneFlash = -1;

static void g6Sep(int x, int y, int w, int h) { g26Fill(x, y, w, h, G6_SEP, 70); }

// ---- Menu lateral e cabeçalho -------------------------------------------------

static int g6Group(Tab t) {
  if (t == T_PANEL) return 5;
  return g2Group(t);
}
static const char* g6Title(Tab t) {
  if (sceneTitleOverride.length()) return sceneTitleOverride.c_str();
  switch (t) {
    case T_HOME: case T_JOGOS: return "Sala de jogos";
    case T_CASA_MENU: return "Casa";
    case T_CASA: return "Casa · sensores";
    case T_LUZES: return "Iluminação";
    case T_EQUIP_MENU: return "Equipamentos";
    case T_PC: return pcScreensView ? "Telas do PC" : "PC";
    case T_TV: return "TV do quarto";
    case T_CONSOLES: return "PS5 e Xbox";
    case T_SHUTDOWN: return "Cenas de energia";
    case T_LEDS: return "Controle Universal";
    case T_CAMERAS: return "Câmeras";
    case T_HISTORY: return "Histórico";
    case T_PANEL: return "Configurações";
    default: return "GameHub";
  }
}
static Tab g6Parent(Tab t) {
  if (t == T_CASA || t == T_LUZES) return T_CASA_MENU;
  if (t == T_PC || t == T_TV || t == T_CONSOLES || t == T_SHUTDOWN || t == T_LEDS) return T_EQUIP_MENU;
  return T_COUNT;
}

static void drawSidebar26() {
  g26Fill(0, 0, G6_SIDEBAR, H, G6_BG);
  g26Fill(G6_SIDEBAR, 0, 1, H, G6_SEP, 60);
  g26Icon(gh26icon::logo_46, 37, 42, G6_LIME);
  g26Fill(16, 100, 42, 2, G6_SEP, 60);
  struct Item { int y, h; const gh26icon::Icon* icon; Tab dest; };
  const Item items[6] = {{132, 59, &gh26icon::home_34, T_HOME}, {206, 59, &gh26icon::layers_34, T_CASA_MENU},
                         {280, 59, &gh26icon::monitor_34, T_EQUIP_MENU}, {354, 59, &gh26icon::camera_34, T_CAMERAS},
                         {428, 59, &gh26icon::chart_34, T_HISTORY}, {688, 78, &gh26icon::gear_34, T_PANEL}};
  g26Fill(16, 664, 42, 2, G6_SEP, 60);
  int active = g6Group(tab);
  for (int i = 0; i < 6; i++) {
    const Item& it = items[i];
    bool on = i == active;
    if (on) {
      g26Round(6, it.y, 62, it.h, 10, G6_SURF);
      g26Round(0, it.y + 10, 5, it.h - 20, 2, G6_LIME);
    }
    g26Icon(*it.icon, 37, it.y + it.h / 2, on ? G6_LIME : G6_TEXT);
    Tab dest = it.dest;
    addButton(6, it.y, 62, it.h, [dest]() {
      // Com uma cena ativa, o ícone Home abre o seletor em vez de navegar:
      // a aba já é a Home, e um POST automático aqui desfazia a cena escolhida.
      if (dest == T_HOME && D.scenesOk && D.sceneCurrent != D.sceneDefault) {
        // Sem trocar a aba o render() zera scenePicker (só vale na Home) e o
        // toque não fazia nada fora da Home.
        tab = T_HOME;
        scenePicker = true;
        dirty = true;
        return;
      }
      g2Go(dest);
    });
  }
  // Seletor de cenas de exibição: fica no vão entre Histórico e Configurações.
  bool sceneOn = scenePicker || (D.scenesOk && D.sceneCurrent != D.sceneDefault);
  if (sceneOn) g26Round(6, 496, 62, 72, 10, G6_SURF);
  g26Icon(gh26icon::monitor_34, 37, 522, sceneOn ? G6_LIME : G6_TEXT);
  g26Text("Cenas", 37, 552, F26_R16, sceneOn ? G6_LIME : G6_DIM, 60, middle_center);
  addButton(6, 496, 62, 72, []() { scenePicker = !scenePicker; dirty = true; });
}

static void drawHeader26() {
  bool fresh = g2Fresh();
  Tab parent = g6Parent(tab);
  int tx = 96;
  if (parent != T_COUNT) {
    g26Line(112, 28, 101, 40, 4, G6_TEXT);
    g26Line(101, 40, 112, 52, 4, G6_TEXT);
    addButton(88, 8, 46, 64, [parent]() { g2Go(parent); });
    tx = 134;
  }
  g26Text(g6Title(tab), tx, 40, F26_B46, G6_TEXT, 940 - tx, middle_left);
  // Indicador persistente de portão/janela aberta (somente leitura):
  // pílula âmbar; em cache, cinza com sufixo. Tocar abre Casa · sensores,
  // onde cada um aparece pelo nome. Sem nada aberto, não desenha nada.
  if (panelidlealert::indicatorVisible(panelidlealert::doorIndicator)) {
    char label[64];
    panelidlealert::indicatorLabel(panelidlealert::doorIndicator, label, sizeof(label));
    int pw = min(292, g26Width(F26_M18, label) + 48);
    int px = 742 - pw;
    uint32_t accent = panelidlealert::doorIndicator.stale ? G6_GRAY : G6_YEL;
    g26Round(px, 22, pw, 36, 18, G6_SURF);
    g26Stroke(px, 22, pw, 36, 18, 2, accent);
    g26Circle(px + 20, 40, 6, accent);
    g26Text(label, px + 34, 40, F26_M18, accent, pw - 42, middle_left);
    addButton(px, 22, pw, 36, []() { g2Go(T_CASA); });
  }
  // Selo discreto quando a cena veio de um evento do Pi (jogar/filme).
  // Só desenho: nenhuma área de toque nova nem mudança de layout.
  const char* badge = panelsceneevent::badgeLabel(D.sceneSource.c_str(), D.sceneEvent.c_str());
  if (badge[0]) {
    g26Round(752, 22, 180, 36, 18, G6_SURF);
    g26Stroke(752, 22, 180, 36, 18, 2, G6_LIME);
    g26Text(badge, 842, 40, F26_M18, G6_LIME, 164, middle_center);
  }
  g6Sep(946, 14, 2, 52);
  long now = nowPi();
  g26Text(now > 1700000000 ? hhmm(now) : String("--:--"), 1038, 40, F26_B46, G6_TEXT, 156, middle_center);
  g26Circle(1137, 41, 7, fresh ? G6_LIME : G6_RED);
  g26Text(fresh ? "Online" : "Offline", 1152, 40, F26_B28, fresh ? G6_LIME : G6_RED, 112, middle_left);
  g6Sep(96, 73, 1168, 1);
}

// ---- Sala --------------------------------------------------------------------

// Sala vetorial interna: usada sem cartão ou com recurso inválido.
static void g6RoomVector(int x, int y, const G26Light* light) {
  g26Fill(x, y, G26_ROOM_W, G26_ROOM_H, 0x1B1D1Fu);
  g26Fill(x + 14, y + 14, G26_ROOM_W - 28, G26_ROOM_H - 28, 0x34363Au);
  auto glow = [&](int gx, int gy, int gw, int gh, const G26Light& l) {
    if (!l.on || l.bri <= 0) return;
    uint8_t a = (uint8_t)constrain(40 + l.bri * 120 / 100, 0, 200);
    for (int i = 0; i < 3; i++) g26Stroke(gx - 6 - i * 4, gy - 6 - i * 4, gw + 12 + i * 8, gh + 12 + i * 8, 10 + i * 4, 4, l.color, a / (i + 1));
  };
  if (light[2].on && light[2].bri > 0) g26Stroke(x + 14, y + 14, G26_ROOM_W - 28, G26_ROOM_H - 28, 4, 10, light[2].color, (uint8_t)(30 + light[2].bri));
  g26Round(x + 258, y + 168, 360, 260, 2, 0x55575Au);                   // tapete
  g26Round(x + 290, y + 298, 296, 124, 8, 0x2A2C2Fu);                   // sofá
  g26Round(x + 322, y + 302, 115, 88, 6, 0x3A3C40u);
  g26Round(x + 439, y + 302, 115, 88, 6, 0x3A3C40u);
  g26Round(x + 84, y + 96, 96, 308, 4, 0x2A2B2Du);                      // mesa
  g26Round(x + 98, y + 102, 74, 50, 3, 0x121314u);                      // gabinete
  for (int i = 0; i < 3; i++) g26Round(x + 94, y + 162 + i * 74, 10, 60, 2, 0x0E0F10u);  // monitores
  g26Round(x + 268, y + 56, 252, 56, 3, 0x232426u);                     // rack
  g26Round(x + 528, y + 56, 76, 60, 3, 0x26272Au);
  g26Round(x + 320, y + 70, 186, 10, 2, 0x0C0D0Eu);                     // TV
  g26Round(x + 196, y + 226, 48, 60, 10, 0x2E2F32u);                    // cadeira
  for (int i = 0; i < 3; i++) g26Round(x + 660, y + 52 + i * 130, 66, i == 2 ? 112 : 110, 2, 0x1A1B1Cu);
  glow(x + 84, y + 96, 96, 308, light[0]);
  glow(x + 268, y + 56, 336, 60, light[1]);
  if (light[3].on) g26Round(x + 330, y + 84, 166, 60, 30, light[3].color, 40);
  g26Text("Sala interna · arte 2.6 ausente no cartão", x + G26_ROOM_W / 2, y + G26_ROOM_H - 30, F26_R16, G6_GRAY, 0, middle_center);
}

static void g6Lights(G26Light* l) {
  bool fresh = g2Fresh();
  uint32_t ws = (D.wsR || D.wsG || D.wsB) ? (((uint32_t)D.wsR << 16) | ((uint32_t)D.wsG << 8) | (uint32_t)D.wsB) : G6_CYAN;
  l[0] = {fresh && D.wsOk && D.wsOn, D.wsBri, ws};
  l[1] = {fresh && D.cobOk && D.cobOn, D.cobBri, G6_CONSOLE_W};
  l[2] = {fresh && D.ceilingConfigured && D.ceilingOk && D.ceilingOn, D.ceilingBri, G6_CEILING_W};
  l[3] = {fresh && D.tvConnected && D.tvPowerKnown && D.tvOn, 70, G6_TVLIGHT};
  l[4] = {fresh && D.pcOnline, 60, G6_MONLIGHT};
}

// Rótulo sobre a sala com linha até a âncora. Contorno lima = ativo.
static void g6Tag(int cx, int top, const String& label, const String& value, uint32_t valueColor,
                  uint32_t border, int ax, int ay, Tab dest) {
  int w = g26Width(F26_M18, label) + (value.length() ? g26Width(F26_M18, " · " + value) : 0) + 24;
  int x = constrain(cx - w / 2, G6_ROOM_X + 4, G6_ROOM_X + G26_ROOM_W - w - 4);
  int ly = ay > top ? top + 34 : top;
  g26Line(constrain(ax, x + 8, x + w - 8), ly, ax, ay, 2.4f, border);
  g26Circle(ax, ay, 4, border);
  g26Round(x, top, w, 34, 7, G6_BG, 225);
  g26Stroke(x, top, w, 34, 7, 2, border);
  int tw = g26Text(label, x + 12, top + 17, F26_M18, G6_TEXT, 0, middle_left);
  if (value.length()) g26Text(" · " + value, x + 12 + tw, top + 17, F26_M18, valueColor, 0, middle_left);
  if (dest != T_COUNT) addButton(x, top, w, 34, [dest]() { g2Go(dest); });
}

static void drawRoom26() {
  G26Light light[5];
  g6Lights(light);
  bool fresh = g2Fresh();
  if (g26Sd.ok) { g26ComposeRoom(light); g26BlitRoom(G6_ROOM_X, G6_ROOM_Y); }
  else g6RoomVector(G6_ROOM_X, G6_ROOM_Y, light);
  g26Stroke(G6_ROOM_X - 2, G6_ROOM_Y - 2, G26_ROOM_W + 4, G26_ROOM_H + 4, 3, 2, 0x5A5C5Eu);

  // PC
  String pc = !fresh ? "Sem leitura" : D.pcOnline ? "Ligado" : D.pcWaking ? "Ligando" : "Desligado";
  uint32_t pcCol = fresh && D.pcOnline ? G6_LIME : G6_GRAY;
  g6Tag(293, 184, "PC", pc, fresh && D.pcOnline ? G6_LIME : G6_DIM, pcCol, 247, 252, T_PC);
  // TV com entrada, se observada
  bool tvKnown = fresh && D.tvConnected && D.tvPowerKnown;
  String tv = !tvKnown ? "Sem leitura" : D.tvOn ? (D.tvActiveInput.length() ? D.tvActiveInput : String("Ligada")) : "Desligada";
  g6Tag(500, 146, "TV", tv, tvKnown && D.tvOn ? G6_LIME : G6_DIM, tvKnown && D.tvOn ? G6_LIME : G6_GRAY, 502, 196, T_TV);
  // Mesa (luz do PC)
  bool deskKnown = fresh && D.wsOk;
  String desk = !deskKnown ? "Sem leitura" : D.wsOn ? String(constrain(D.wsBri, 0, 100)) + "%" : "Apagada";
  g6Tag(295, 486, "Mesa", desk, deskKnown && D.wsOn ? G6_LIME : G6_DIM, deskKnown && D.wsOn ? G6_LIME : G6_GRAY, 247, 451, T_LUZES);

  // Janelas: estado individual sobre cada uma e resumo com chave.
  std::vector<const Door*> list;
  if (fresh && D.homeFresh) for (const auto& d : D.doors) if (!d.gate) list.push_back(&d);
  std::sort(list.begin(), list.end(), [](const Door* a, const Door* b) { return a->name < b->name; });
  int known = 0, open = 0;
  for (auto* d : list) if (d->online) { known++; if (d->open) open++; }
  String summary; uint32_t sumCol = G6_GRAY;
  if (list.empty()) summary = fresh && D.homeFresh ? "Sem janelas" : "Janelas sem leitura";
  else if (open) { summary = String(open) + (open == 1 ? " janela aberta" : " janelas abertas"); sumCol = G6_YEL; }
  else if (known == (int)list.size()) { summary = String(known) + (known == 1 ? " janela fechada" : " janelas fechadas"); sumCol = G6_LIME; }
  else summary = String((int)list.size() - known) + " sem leitura";
  const int wy[3] = {231, 362, 490};
  const int winTop[3] = {176, 306, 436};
  g26Line(838, 169, 838, wy[2], 2.4f, sumCol);
  for (int i = 0; i < 3; i++) {
    const Door* d = i < (int)list.size() ? list[i] : nullptr;
    bool ok = d && d->online;
    uint32_t c = !d ? G6_OFF : !ok ? G6_GRAY : d->open ? G6_YEL : G6_LIME;
    g26Line(822, wy[i], 838, wy[i], 2.4f, c);
    g26Circle(822, wy[i], 4, c);
    if (d && ok && d->open) g26Stroke(754, winTop[i], 70, 112, 3, 3, G6_YEL);
    String s = !d ? "--" : !ok ? "?" : d->open ? "Aberta" : "Fechada";
    int pw = g26Width(F26_R16, s) + 12;
    g26Round(789 - pw / 2, wy[i] - 12, pw, 24, 6, G6_BG, 215);
    g26Text(s, 789, wy[i], F26_R16, c == G6_OFF ? G6_GRAY : c, 0, middle_center);
  }
  int sw = max(150, g26Width(F26_M18, summary) + 24);
  int sx = 862 - sw;
  g26Round(sx, 135, sw, 34, 7, G6_BG, 225);
  g26Stroke(sx, 135, sw, 34, 7, 2, sumCol);
  g26Text(summary, sx + sw / 2, 152, F26_M18, sumCol == G6_GRAY ? G6_TEXT : sumCol, sw - 16, middle_center);
  addButton(sx, 135, sw, 34, []() { g2Go(T_CASA); });
  addButton(742, 172, 120, 400, []() { g2Go(T_CASA); });
}

// ---- Iluminação ------------------------------------------------------------------

static void g6LightRow(const int* row, const int* slider, const int* colorHit, const char* name, const char* dev,
                       const gh26icon::Icon& icon, bool configured, bool ok, bool on, int bri, uint32_t color) {
  bool known = g2Fresh() && configured && ok;
  bool lit = known && on;
  int v = lit ? constrain(bri, 0, 100) : 0;
  int y = row[1];
  g26Icon(icon, 940, y + 24, lit ? G6_TEXT : G6_DIM);
  const bool compact = row[3] < 50;   // LED teto: linha de 45 px
  const G26Font rowFont = compact ? F26_M18 : F26_M22;
  g26Text(name, 984, y + (compact ? 0 : 2), rowFont, G6_TEXT, 150);
  g26Text(!configured ? String("--") : !known ? String("--") : String(v) + "%", 1196, y + (compact ? 0 : 2), rowFont,
          lit ? G6_TEXT : G6_DIM, 80, top_right);
  int ty = row[1] + row[3] - (compact ? 8 : 12), tx0 = 990, tx1 = 1196;   // trilho abaixo do nome, sem encostar
  g26Round(tx0, ty - 4, tx1 - tx0, 8, 4, G6_OFF);
  int kx = tx0 + (tx1 - tx0) * v / 100;
  if (v > 0) g26Round(tx0, ty - 4, kx - tx0, 8, 4, G6_LIME);
  g26Circle(kx, ty, 9, known ? G6_TEXT : G6_GRAY);
  int ccx = colorHit[0] + colorHit[2] / 2, ccy = colorHit[1] + colorHit[3] / 2;
  g26Circle(ccx, ccy, 15, lit ? color : 0x6A6C6Eu);
  String d = dev;
  bool canToggle = known;
  auto toggle = [d, canToggle, on]() {
    if (!canToggle || !g2Ready()) { toast("Controle indisponível. Aguarde a atualização."); return; }
    sendCommand("/api/lights", "{\"dev\":" + jsonStr(d) + ",\"on\":" + String(on ? "false" : "true") + "}");
  };
  addButton(row[0], row[1], slider[0] - row[0], row[3], toggle);
  addButton(slider[0], row[1], slider[2], slider[1] - row[1], toggle);
  int sx = tx0, swd = tx1 - tx0;
  addButton(slider[0], slider[1], slider[2], slider[3], [d, sx, swd, configured]() {
    if (!configured || !g2Ready()) { toast("Controle indisponível. Aguarde a atualização."); return; }
    int val = constrain((tapX - sx) * 100 / max(1, swd), 5, 100);
    if (sendCommand("/api/lights", "{\"dev\":" + jsonStr(d) + ",\"bri\":" + String(val) + ",\"on\":true}"))
      toast("Brilho " + String(val) + "%");
  });
  addButton(colorHit[0], colorHit[1], colorHit[2], colorHit[3], []() { g2Go(T_LUZES); });
}

// ---- Equipamentos ----------------------------------------------------------------

enum G6Switch { SW_ON, SW_OFF, SW_STANDBY, SW_UNKNOWN, SW_BUSY };
static void g6SwitchDraw(int cx, int cy, G6Switch s, bool confirming) {
  int x = cx - 28, y = cy - 15;
  if (s == SW_UNKNOWN) {
    g26Round(x, y, 56, 30, 15, 0x6A6C6Eu);
    g26Text("?", cx, cy, F26_B22, G6_TEXT, 0, middle_center);
    return;
  }
  uint32_t fill = s == SW_ON ? G6_LIME : s == SW_BUSY ? 0x5A5C30u : G6_OFF;
  g26Round(x, y, 56, 30, 15, fill);
  bool right = s == SW_ON;
  g26Circle(right ? x + 41 : x + 15, cy, 11, s == SW_STANDBY ? G6_YEL : G6_TEXT);
  if (confirming) g26Stroke(x - 3, y - 3, 62, 36, 18, 2, G6_YEL);
}

static void g6EquipRow(const int* row, const int* act, int iconKind, const String& name, const String& status,
                       uint32_t statusColor, uint32_t dot, const String& detail, G6Switch sw, bool confirming,
                       std::function<void()> action, Tab dest, bool lastRow) {
  int y = row[1], h = row[3];
  int cy = detail.length() ? y + 17 : y + h / 2;
  if (iconKind == 0) g26Icon(gh26icon::monitor_32, 940, y + h / 2, G6_TEXT);
  else if (iconKind == 1) g26Icon(gh26icon::tv_30, 940, y + h / 2, G6_TEXT);
  else if (iconKind == 2) g26Alpha(gh25::playstation, 940, y + h / 2, G6_TEXT);
  else g26Alpha(gh25::xbox, 940, y + h / 2, G6_TEXT);
  g26Circle(994, cy, 6, dot);
  // Nome e estado inteiros: se não couber em 22 px, usa 18 px (sem cortar a palavra).
  G26Font font = g26Width(F26_M22, name + " · " + status) <= 176 ? F26_M22 : F26_M18;
  int nw = g26Text(name, 1010, cy, font, G6_TEXT, 0, middle_left);
  g26Text(" · " + status, 1010 + nw, cy, font, statusColor, 1186 - 1010 - nw, middle_left);
  if (detail.length()) g26Text(detail, 1012, y + 40, F26_R16, confirming ? G6_YEL : G6_DIM, 176, middle_left);
  g6SwitchDraw(act[0] + act[2] / 2, act[1] + act[3] / 2, sw, confirming);
  if (!lastRow) g6Sep(914, y + h, 338, 1);
  addButton(row[0], row[1], act[0] - row[0], row[3], [dest]() { g2Go(dest); });
  addButton(act[0], act[1], act[2], act[3], action);
}

static void drawEquipment26() {
  bool fresh = g2Fresh();
  const int rows[4][4] = {{914, 329, 282, 57}, {914, 387, 282, 51}, {914, 439, 282, 50}, {914, 490, 282, 50}};
  const int acts[4][4] = {{1196, 337, 56, 42}, {1196, 391, 56, 42}, {1196, 443, 56, 42}, {1196, 494, 56, 42}};
  // PC: desligar exige dois toques (confirmação da 2.5).
  {
    bool asking = confirmKey == "pc-off" && millis() - confirmAt < 5000;
    bool metrics = fresh && D.pcOnline && D.pcMetricsFresh && D.pcMetricsAt > 0 && nowPi() - D.pcMetricsAt <= 30 && nowPi() >= D.pcMetricsAt;
    String status = !fresh ? "Sem leitura" : D.pcOnline ? "Ligado" : D.pcWaking ? "Ligando..." : "Desligado";
    String detail = asking ? String("Toque de novo para desligar") : metrics ?
      "CPU " + metric(D.cpuTemp, "°", true) + " · GPU " + metric(D.gpuTemp, "°", true) : String("CPU/GPU sem leitura");
    G6Switch sw = !fresh ? SW_UNKNOWN : D.pcOnline ? SW_ON : D.pcWaking ? SW_BUSY : SW_OFF;
    g6EquipRow(rows[0], acts[0], 0, "PC", status, fresh && D.pcOnline ? G6_LIME : G6_DIM,
               fresh && D.pcOnline ? G6_LIME : G6_GRAY, detail, sw, asking, [sw]() {
      if (sw == SW_UNKNOWN) { g2Go(T_PC); return; }
      if (!g2Ready() || sw == SW_BUSY) { toast("Aguarde a atualização do PC."); return; }
      if (sw == SW_ON) {
        if (!confirmed("pc-off")) { toast("Toque de novo para desligar o PC"); return; }
        if (sendCommand("/api/pc", "{\"action\":\"off\"}")) toast("Desligando o PC...");
      } else if (sendCommand("/api/pc", "{\"action\":\"on\"}")) toast("Acordando o PC...");
    }, T_PC, false);
  }
  // TV: ligar/desligar só com estado conhecido.
  {
    bool known = fresh && D.tvConnected && D.tvPowerKnown;
    String status = !known ? "Sem leitura" : D.tvOn ? "Ligada" : "Desligada";
    String detail = known && D.tvOn ? g2TvSource() : String("");
    G6Switch sw = !known ? SW_UNKNOWN : D.tvOn ? SW_ON : SW_OFF;
    g6EquipRow(rows[1], acts[1], 1, "TV", status, known && D.tvOn ? G6_LIME : G6_DIM,
               known && D.tvOn ? G6_LIME : G6_GRAY, detail, sw, false, [sw]() {
      if (sw == SW_UNKNOWN) { g2Go(T_TV); return; }
      if (!g2Ready()) { toast("Controle indisponível. Aguarde a atualização."); return; }
      if (sw == SW_ON) { if (sendCommand("/api/tv", "{\"action\":\"off\"}")) toast("Desligando a TV..."); }
      else if (sendCommand("/api/tv", "{\"action\":\"on\"}")) toast("Ligando a TV...");
    }, T_TV, false);
  }
  // Consoles: repouso é distinto de ligado; desconhecido abre a página.
  const char* ids[2] = {"ps5", "xbox"};
  for (int i = 0; i < 2; i++) {
    String id = ids[i];
    const Console* con = nullptr;
    for (const auto& c : D.consoles) if (c.id == id) { con = &c; break; }
    bool available = fresh && con && D.consoleApi && consoleFresh(*con);
    String power = available ? con->power : String("");
    String status = !available ? "Sem leitura" : power == "on" ? "Ligado" : power == "standby" ? "Em repouso" :
                    power == "off" ? "Desligado" : "Desconhecido";
    uint32_t col = !available ? G6_DIM : power == "on" ? G6_LIME : power == "standby" ? G6_YEL : G6_DIM;
    uint32_t dot = !available ? G6_GRAY : power == "on" ? G6_LIME : power == "standby" ? G6_YEL : G6_GRAY;
    G6Switch sw = !available || (power != "on" && power != "standby" && power != "off") ? SW_UNKNOWN :
                  con->busy ? SW_BUSY : power == "on" ? SW_ON : power == "standby" ? SW_STANDBY : SW_OFF;
    bool canWake = available && con->canWake && !con->busy && power != "on";
    bool canSleep = available && con->canSleep && !con->busy && power == "on";
    bool isPs5 = i == 0;
    bool asking = confirmKey == String("console-sleep-") + id && millis() - confirmAt < 5000;
    g6EquipRow(rows[2 + i], acts[2 + i], isPs5 ? 2 : 3, isPs5 ? "PS5" : "Xbox", asking ? String("confirmar?") : status,
               asking ? G6_YEL : col, dot, "", sw, asking, [id, sw, canWake, canSleep, isPs5]() {
      if (sw == SW_UNKNOWN) { g2Go(T_CONSOLES); return; }
      if (!g2Ready() || sw == SW_BUSY) { toast("Aguarde a operação atual."); return; }
      if (sw == SW_ON) {
        if (!canSleep) { g2Go(T_CONSOLES); return; }
        if (!confirmed(String("console-sleep-") + id)) { toast(isPs5 ? "Toque de novo para pôr em repouso" : "Toque de novo para desligar"); return; }
        if (sendCommand("/api/consoles/jobs", "{\"console\":" + jsonStr(id) + ",\"action\":\"sleep\"}"))
          toast(isPs5 ? "Colocando em repouso..." : "Desligando...");
      } else {
        if (!canWake) { g2Go(T_CONSOLES); return; }
        if (sendCommand("/api/consoles/jobs", "{\"console\":" + jsonStr(id) + ",\"action\":\"wake\"}")) toast("Acordando...");
      }
    }, T_CONSOLES, i == 1);
  }
}

// ---- Faixa inferior --------------------------------------------------------------

static const gh26icon::Icon& g6WeatherIcon(const String& text) {
  String t = text; t.toLowerCase();
  if (t.indexOf("trovo") >= 0 || t.indexOf("tempest") >= 0) return gh26icon::storm_40;
  if (t.indexOf("chuv") >= 0 || t.indexOf("garoa") >= 0 || t.indexOf("pancad") >= 0) return gh26icon::rain_40;
  if (t.indexOf("neblin") >= 0 || t.indexOf("névoa") >= 0 || t.indexOf("nevoeiro") >= 0) return gh26icon::fog_40;
  if (t.indexOf("nublado") >= 0 && t.indexOf("parcial") < 0) return gh26icon::cloud_40;
  if (t.indexOf("parcial") >= 0 || t.indexOf("nuvens") >= 0 || t.indexOf("quase") >= 0) return gh26icon::suncloud_40;
  return gh26icon::sun_40;
}

static void g6Info(int x, int w, const gh26icon::Icon& icon, uint32_t iconColor, const String& label,
                   const String& value, uint32_t valueColor, bool valueBold, std::function<void()> tap) {
  g26Icon(icon, x + 32, 621, iconColor);
  g26Text(label, x + 62, 589, F26_M18, G6_TEXT, w - 70);
  g26Text(value, x + 62, 611, valueBold ? F26_B30 : F26_M22, valueColor, w - 70);
  if (tap) addButton(x, 583, w, 76, tap);
}

static void drawInfoStrip26() {
  bool fresh = g2Fresh();
  g6Sep(88, 579, 1176, 1);
  g6Sep(88, 663, 1176, 1);
  const int seps[4] = {334, 530, 739, 1043};
  for (int s : seps) g6Sep(s, 595, 1, 52);
  const Temp *outside, *room;
  g2Sensors(outside, room);
  bool outOk = fresh && D.homeFresh && outside && outside->online && isfinite(outside->temp);
  String outVal = outOk ? num(outside->temp) + "°" + (outside->hum >= 0 && outside->hum <= 100 ? " · " + String(outside->hum) + "%" : String(""))
                        : String("Sem leitura");
  String outId = outside ? outside->id : String("");
  g6Info(96, 238, gh26icon::thermo_40, outOk ? G6_YEL : G6_GRAY, "Exterior", outVal, outOk ? G6_YEL : G6_GRAY, outOk,
         [outId]() { g2OpenSensorHistory(outId); });

  bool weather = g2WeatherFresh();
  String mm;
  if (weather && !D.days.empty() && isfinite(D.days[0].min) && isfinite(D.days[0].max)) {
    time_t now = nowPi(); struct tm lt = {}; localtime_r(&now, &lt); char today[16] = {};
    strftime(today, sizeof(today), "%Y-%m-%d", &lt);
    if (D.days[0].date == today) mm = num(D.days[0].min, 0) + "° / " + num(D.days[0].max, 0) + "°";
  }
  int wx = 335;
  g26Icon(weather ? g6WeatherIcon(D.wText) : gh26icon::cloud_40, wx + 32, 621, weather ? G6_TEXT : G6_GRAY);
  g26Text(weather ? (fresh ? D.wText : D.wText + " · cache") : String("Clima internet"), wx + 62, 589, F26_M18, G6_TEXT, 128);
  if (weather) {
    int tw = g26Text(num(D.wTemp, 0) + "°", wx + 62, 611, F26_B30, G6_TEXT, 70);
    g26Text(mm.length() ? mm : String("mín/máx --"), wx + 68 + tw, 628, F26_R16, G6_DIM, 190 - 74 - tw, middle_left);
  } else g26Text("Indisponível", wx + 62, 611, F26_M22, G6_GRAY, 128);
  addButton(wx, 583, 195, 76, []() { g2Go(T_CASA); });

  float watts = 0; int valid = 0;
  if (fresh && D.homeFresh) for (const auto& p : D.plugs) if (p.online && isfinite(p.w) && p.w >= 0) { watts += p.w; valid++; }
  bool partial = valid > 0 && (size_t)valid < D.plugs.size();
  g6Info(531, 208, gh26icon::bolt_40, valid ? G6_YEL : G6_GRAY, partial ? "Consumo · parcial" : "Consumo",
         valid ? num(watts, 0) + " W" : String("Sem leitura"), valid ? G6_YEL : G6_GRAY, valid > 0,
         []() { historyEnergy = true; g2Go(T_HISTORY); });

  bool hasToday = fresh && D.energyTodayHasData && isfinite(D.energyToday);
  bool dayPartial = !D.homeFresh;
  for (const auto& item : D.energyDevices) if (item.present && !item.todayHasData) dayPartial = true;
  String day = hasToday ? num(D.energyToday, 2) + " kWh" + (D.tarifa > 0 ? " · R$ " + num(D.energyToday * D.tarifa, 2) : String(" · R$ --"))
                        : String("Sem leitura");
  g6Info(740, 303, gh26icon::calendar_40, hasToday ? G6_TEXT : G6_GRAY, hasToday && dayPartial ? "Hoje · parcial" : "Hoje",
         day, hasToday ? G6_TEXT : G6_GRAY, false, []() { historyEnergy = true; g2Go(T_HISTORY); });

  bool motion = fresh && D.homeFresh && D.hasMotion && D.motionOnline && D.lastSeen > 0;
  g6Info(1044, 220, gh26icon::run_40, motion ? G6_LIME : G6_GRAY,
         D.motionName.length() ? D.motionName : String("Movimento"), motion ? ago(D.lastSeen) : String("Sem leitura"),
         motion ? G6_LIME : G6_GRAY, motion, []() { g2Go(T_CASA); });
}

// ---- Cenas -----------------------------------------------------------------------

static void g6Scene(int i, const int* r, const gh26icon::Icon& icon, const char* label, std::function<void()> fn) {
  bool flash = g6SceneFlash == i && millis() - g6SceneFlashAt < 1500;
  g26Round(r[0], r[1], r[2], r[3], 5, flash ? G6_LIME : G6_SURF);
  uint32_t fg = flash ? G6_BG : G6_TEXT;
  int tw = g26Width(F26_B22, label);
  int total = 34 + 12 + tw;
  int x0 = r[0] + (r[2] - total) / 2;
  g26Icon(icon, x0 + 17, r[1] + r[3] / 2, fg);
  g26Text(label, x0 + 46, r[1] + r[3] / 2, F26_B22, fg, r[2] - 56, middle_left);
  addButton(r[0], r[1], r[2], r[3], [i, fn]() { fn(); g6SceneFlash = i; g6SceneFlashAt = millis(); });
}

static void drawScenes26() {
  const int rects[6][4] = {{89, 674, 185, 109}, {278, 674, 181, 109}, {463, 674, 181, 109},
                           {648, 674, 180, 109}, {832, 674, 204, 109}, {1040, 674, 224, 109}};
  auto scene = [](const char* id, const char* msg) {
    if (!g2Ready()) { toast("Controle indisponível. Aguarde a atualização."); return; }
    if (sendCommand("/api/lights", String("{\"scene\":\"") + id + "\"}")) toast(msg);
  };
  g6Scene(0, rects[0], gh26icon::wrench_34, "Setup", [scene]() { scene("jogar", "Cena Setup..."); });
  g6Scene(1, rects[1], gh26icon::clapper_34, "Filme", [scene]() { scene("filme", "Cena Filme..."); });
  g6Scene(2, rects[2], gh26icon::moon_34, "Noite", [scene]() { scene("noite", "Cena Noite..."); });
  g6Scene(3, rects[3], gh26icon::power_34, "Apagar", [scene]() { scene("apagar", "Apagando..."); });
  g6Scene(4, rects[4], gh26icon::monitor_32, "Telas do PC", []() { g2Go(T_PC, true); });
  // Desligar tudo: dois toques, como na 2.5.
  const int* r = rects[5];
  bool ready = g2Ready() && D.shutdownApi && D.shutdownCanStart;
  bool asking = confirmKey == "shutdown-all" && millis() - confirmAt < 5000;
  uint32_t edge = ready ? G6_YEL : G6_GRAY;
  g26Round(r[0], r[1], r[2], r[3], 5, asking ? G6_YEL : G6_BG);
  g26Stroke(r[0], r[1], r[2], r[3], 5, 2, edge);
  uint32_t fg = asking ? G6_BG : edge;
  g26Icon(gh26icon::power_40, r[0] + 40, r[1] + r[3] / 2, fg);
  g26Text(asking ? "Confirmar?" : "Desligar tudo", r[0] + 70, r[1] + 40, F26_B22, fg, r[2] - 78, middle_left);
  g26Text(!ready ? "Indisponível" : asking ? "Toque novamente" : "(2 toques)", r[0] + 70, r[1] + 68, F26_R16,
          asking ? G6_BG : G6_TEXT, r[2] - 78, middle_left);
  addButton(r[0], r[1], r[2], r[3], []() {
    if (!g2Ready() || !D.shutdownApi || !D.shutdownCanStart) { toast("Desligar tudo indisponível agora."); return; }
    if (!confirmed("shutdown-all")) return;
    if (sendCommand("/api/shutdown/jobs", "{\"confirmed\":true}")) {
      g2Go(T_SHUTDOWN); shutdownResult = true; toast("Desligamento em andamento...");
    }
  });
}

// ---- Home ------------------------------------------------------------------------

static void drawHome26() {
  // Ambiente ao vivo: sensor SALA DE JOGOS.
  const Temp *outside, *room;
  g2Sensors(outside, room);
  g26Text("AMBIENTE AO VIVO", 100, 99, F26_M18, G6_TEXT, 250, middle_left, 3);
  g6Sep(366, 86, 2, 26);
  bool ok = g2Fresh() && D.homeFresh && room && room->online && isfinite(room->temp);
  String v = ok ? num(room->temp) + " °C" + (room->hum >= 0 && room->hum <= 100 ? "  •  " + String(room->hum) + "% umid." : String(""))
                : String("Sala de jogos sem leitura");
  g26Text(v, 392, 99, F26_B28, ok ? G6_YEL : G6_GRAY, 470, middle_left);
  String roomId = room ? room->id : String("");
  addButton(96, 79, 778, 40, [roomId]() { g2OpenSensorHistory(roomId); });

  drawRoom26();
  g6Sep(884, 82, 1, 491);

  g26Text("Iluminação", 912, 100, F26_B28, G6_TEXT, 330, middle_left);
  const int r1[4] = {914, 124, 338, 42}, s1[4] = {972, 142, 231, 22}, c1[4] = {1204, 128, 46, 36};
  const int r2[4] = {914, 166, 338, 42}, s2[4] = {972, 184, 231, 22}, c2[4] = {1204, 170, 46, 36};
  const int r3[4] = {914, 208, 338, 42}, s3[4] = {972, 226, 231, 22}, c3[4] = {1204, 212, 46, 36};
  const int r4[4] = {914, 250, 338, 42}, s4[4] = {972, 268, 231, 22}, c4[4] = {1204, 254, 46, 36};
  uint32_t ws = (D.wsR || D.wsG || D.wsB) ? (((uint32_t)D.wsR << 16) | ((uint32_t)D.wsG << 8) | (uint32_t)D.wsB) : G6_CYAN;
  uint32_t party = (D.partyR || D.partyG || D.partyB) ? (((uint32_t)D.partyR << 16) | ((uint32_t)D.partyG << 8) | (uint32_t)D.partyB) : G6_YEL;
  g6LightRow(r1, s1, c1, "Consoles", "cob", gh26icon::gamepad_34, true, D.cobOk, D.cobOn, D.cobBri, G6_CONSOLE_W);
  g6LightRow(r2, s2, c2, "Mesa PC", "ws", gh26icon::monitor_34, true, D.wsOk, D.wsOn, D.wsBri, ws);
  g6LightRow(r3, s3, c3, "LED teto", "ceiling", gh26icon::ceiling_34, D.ceilingConfigured, D.ceilingOk, D.ceilingOn,
             D.ceilingBri, G6_CEILING_W);
  g6LightRow(r4, s4, c4, "PartyLight", "partylight", gh26icon::sun_40, D.partyConfigured, D.partyOk, D.partyOn,
             D.partyBri, party);
  g6Sep(912, 296, 340, 1);
  g26Text("Equipamentos", 912, 312, F26_B28, G6_TEXT, 330, middle_left);
  drawEquipment26();
  drawInfoStrip26();
  drawScenes26();
}

// ---- Menus das áreas -----------------------------------------------------------

static void g6MenuTile(int i, const String& title, const String& sub, const gh26icon::Icon& icon, uint32_t color,
                       std::function<void()> fn) {
  int x = 96 + (i % 2) * 592, y = 96 + (i / 2) * 166, w = 576, h = 150;
  g26Round(x, y, w, h, 10, G6_SURF);
  g26Round(x + 24, y + 38, 74, 74, 14, G6_BG);
  g26Icon(icon, x + 61, y + 75, color);
  g26Text(title, x + 122, y + 50, F26_B28, G6_TEXT, w - 170);
  g26Text(sub, x + 122, y + 90, F26_R18, G6_DIM, w - 170);
  g26Line(x + w - 38, y + 63, x + w - 26, y + 75, 3, G6_GRAY);
  g26Line(x + w - 26, y + 75, x + w - 38, y + 87, 3, G6_GRAY);
  addButton(x, y, w, h, fn);
}
static void drawCasaMenu26() {
  g6MenuTile(0, "Sensores e segurança", "Sensores, janelas, portões e movimento", gh26icon::thermo_40, G6_YEL, []() { g2Go(T_CASA); });
  g6MenuTile(1, "Iluminação", "Fitas, teto, cores e Tuya", gh26icon::ceiling_34, G6_LIME, []() { g2Go(T_LUZES); });
  g6MenuTile(2, "Consumo de energia", "Leituras e histórico", gh26icon::bolt_40, G6_YEL, []() { historyEnergy = true; g2Go(T_HISTORY); });
  g6MenuTile(3, "Temperaturas", "Histórico dos sensores físicos", gh26icon::chart_34, G6_CYAN, []() { historyEnergy = false; g2Go(T_HISTORY); });
  g6MenuTile(4, "Câmeras", "Quadro 2 × 2 do DVR", gh26icon::camera_34, G6_CYAN, []() { g2Go(T_CAMERAS); });
}
static void drawEquipMenu26() {
  g6MenuTile(0, "PC e telemetria", "Temperaturas, uso e energia", gh26icon::monitor_34, G6_LIME, []() { g2Go(T_PC); });
  g6MenuTile(1, "Telas do PC", "Presets dos três monitores físicos", gh26icon::monitor_34, G6_CYAN, []() { g2Go(T_PC, true); });
  g6MenuTile(2, "TV do quarto", "Entrada, volume, aplicativos e controle", gh26icon::tv_34, G6_LIME, []() { g2Go(T_TV); });
  g6MenuTile(3, "PS5 e Xbox", "Ligar, repousar e desligar", gh26icon::gamepad_34, G6_LIME, []() { g2Go(T_CONSOLES); });
  g6MenuTile(4, "Cenas de energia", "Operações com confirmação", gh26icon::power_40, G6_YEL, []() { g2Go(T_SHUTDOWN); });
  g6MenuTile(5, "Controle Universal", "LEDs e comandos IR/RF permitidos", gh26icon::ceiling_34, G6_CYAN, []() { g2Go(T_LEDS); });
}

// ---- Tela de descanso 2.6 ------------------------------------------------------

static void drawIdleClock26() {
  cv->fillScreen(G6_BG);
  g26ResetClip();
  const long now = nowPi();
  const bool hasTime = now > 1700000000;
  time_t value = now; struct tm local = {}; localtime_r(&value, &local);
  const char* weekdays[] = {"domingo", "segunda-feira", "terça-feira", "quarta-feira", "quinta-feira", "sexta-feira", "sábado"};
  const char* months[] = {"janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro", "outubro", "novembro", "dezembro"};
  bool fresh = g2Fresh();

  g26Icon(gh26icon::logo_46, 60, 48, G6_LIME);
  g26Text("GameHub", 96, 48, F26_B28, G6_TEXT, 200, middle_left);
  g26Circle(1136, 48, 7, fresh ? G6_LIME : G6_RED);
  g26Text(fresh ? "Online" : "Offline", 1152, 48, F26_B28, fresh ? G6_LIME : G6_RED, 120, middle_left);
  g6Sep(40, 92, 1200, 1);

  const int cx = 420;
  g26Text(hasTime ? hhmm(now) : String("--:--"), cx, 300, F26_CLOCK, G6_TEXT, 760, middle_center);
  String date = hasTime ? String(weekdays[local.tm_wday]) + ", " + String(local.tm_mday) + " de " + months[local.tm_mon]
                        : String("Sincronizando o horário...");
  g26Text(date, cx, 432, F26_R28, G6_DIM, 760, middle_center);
  g26Round(cx - 50, 470, 100, 4, 2, G6_LIME);
  g26Text("Toque para voltar ao painel", cx, 508, F26_R18, G6_GRAY, 700, middle_center);
  // Atalhos do descanso: segurar (toque longo) abre direto, só navegando.
  // Toque simples continua só acordando para o painel.
  auto idleChip = [&](const panelidlealert::Rect& r, const gh26icon::Icon& icon, const char* name) {
    g26Round(r.x, r.y, r.w, r.h, 10, G6_SURF2);
    g26Stroke(r.x, r.y, r.w, r.h, 10, 1, G6_OFF);
    g26Icon(icon, r.x + 30, r.y + r.h / 2, G6_DIM);
    g26Text(String("Segure: ") + name, r.x + 56, r.y + r.h / 2, F26_M18, G6_DIM, r.w - 66, middle_left);
  };
  idleChip(panelidlealert::LIGHTS_CHIP, gh26icon::ceiling_34, "Iluminação");
  idleChip(panelidlealert::CAMERAS_CHIP, gh26icon::camera_34, "Câmeras");

  // Clima da internet
  const int wx = 846, wy = 140, ww = 394, wh = 400, wcx = wx + ww / 2;
  g26Round(wx, wy, ww, wh, 12, G6_SURF2);
  g26Text(D.city.length() ? D.city : String("Clima da sua cidade"), wcx, wy + 40, F26_M22, G6_DIM, ww - 40, middle_center);
  bool weather = g2WeatherFresh();
  if (weather) {
    g26Icon(g6WeatherIcon(D.wText), wcx, wy + 112, G6_TEXT);
    g26Text(num(D.wTemp, 0) + "°", wcx, wy + 196, F26_B46, G6_TEXT, ww - 40, middle_center);
    g26Text(D.wText, wcx, wy + 250, F26_R28, G6_TEXT, ww - 40, middle_center);
    g6Sep(wx + 40, wy + 290, ww - 80, 1);
    if (!D.days.empty() && isfinite(D.days[0].min) && isfinite(D.days[0].max)) {
      g26Text("Mín. " + num(D.days[0].min, 0) + "°", wcx - 16, wy + 326, F26_M22, G6_CYAN, 160, middle_right);
      g26Text("Máx. " + num(D.days[0].max, 0) + "°", wcx + 16, wy + 326, F26_M22, G6_YEL, 160, middle_left);
    }
    g26Text("Atualizado " + ago(D.wAt), wcx, wy + 364, F26_R16, G6_GRAY, ww - 40, middle_center);
  } else {
    g26Text("Clima indisponível", wcx, wy + 190, F26_M22, G6_DIM, ww - 40, middle_center);
    g26Text("Aguardando atualização do Pi", wcx, wy + 226, F26_R18, G6_GRAY, ww - 40, middle_center);
  }

  // Faixa: sensores identificados por id, luzes e consumo.
  const Temp *outside, *room;
  g2Sensors(outside, room);
  const int cy = 596, ch = 150, cw = 284;
  const int cx0[4] = {40, 344, 648, 952};
  auto chip = [&](int i, const gh26icon::Icon& icon, const String& name, const String& val, uint32_t accent) {
    int x = cx0[i];
    g26Round(x, cy, cw, ch, 12, G6_SURF2);
    g26Icon(icon, x + 36, cy + 40, accent);
    g26Text(name, x + 68, cy + 40, F26_M18, G6_DIM, cw - 84, middle_left);
    g26Text(val, x + 24, cy + 102, F26_B46, accent, cw - 40, middle_left);
  };
  auto temp = [&](const Temp* t) {
    return fresh && D.homeFresh && t && t->online && isfinite(t->temp) ? num(t->temp, 1) + "°" : String("--");
  };
  chip(0, gh26icon::thermo_40, outside && outside->name.length() ? outside->name : String("Cima fora"), temp(outside), G6_YEL);
  chip(1, gh26icon::thermo_40, room && room->name.length() ? room->name : String("Sala de jogos"), temp(room), G6_CYAN);
  int lit = 0;
  if (fresh && D.cobOk && D.cobOn) lit++;
  if (fresh && D.wsOk && D.wsOn) lit++;
  if (fresh && D.ceilingConfigured && D.ceilingOk && D.ceilingOn) lit++;
  chip(2, gh26icon::ceiling_34, "Luzes", !fresh ? String("--") : lit == 0 ? String("Apagadas") : lit == 1 ? String("1 acesa") : String(lit) + " acesas",
       lit ? G6_LIME : G6_DIM);
  float watts = 0; int valid = 0;
  if (fresh && D.homeFresh) for (const auto& p : D.plugs) if (p.online && isfinite(p.w) && p.w >= 0) { watts += p.w; valid++; }
  chip(3, gh26icon::bolt_40, "Consumo", valid ? num(watts, 0) + " W" : String("-- W"), G6_YEL);
}

// ---- Configurações: estado dos recursos ----------------------------------------

static void drawAssetStatus26(int x, int y, int w) {
  // O cartão só é lido no início, antes do Wi-Fi (o rádio usa o mesmo
  // controlador SDMMC). Recarregar = reiniciar o painel, com dois toques.
  bool asking = confirmKey == "sd-reload" && millis() - confirmAt < 5000;
  g26Round(x, y, w, 64, 10, G6_SURF);
  g26Circle(x + 26, y + 32, 7, g26Sd.ok ? G6_LIME : G6_YEL);
  g26Text(g26Sd.status.startsWith("Arte 2.6") ? g26Sd.status : "Arte 2.6: " + g26Sd.status, x + 44, y + 32, F26_R18, G6_TEXT, w - 290, middle_left);
  g26Round(x + w - 236, y + 10, 222, 44, 8, asking ? G6_YEL : G6_BG);
  g26Text(asking ? "Toque de novo" : "Reler cartão (reinicia)", x + w - 125, y + 32, F26_M18, asking ? G6_BG : G6_LIME, 210, middle_center);
  addButton(x + w - 236, y + 10, 222, 44, []() {
    if (commandBusy) { toast("Aguarde a operação atual terminar."); return; }
    if (!confirmed("sd-reload")) return;
    g26RestartRequested = true;
  });
}
