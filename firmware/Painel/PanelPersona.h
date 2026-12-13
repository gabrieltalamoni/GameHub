#pragma once
// GameHub Guition — estilo Persona selecionável (aprovado pelo dono).
// Coluna diagonal de navegação completa com nomes enxuta, blocos em
// paralelogramo, preto dominante, branco para ativo e vermelho profundo.
// Tipografia (tratamento 3 aprovado): Noto Sans Display Condensed
// ExtraBold Italic onde é identidade — lateral, cenas, títulos, relógio/
// números protagonistas e porcentagem de intensidade (F26_P25/P34/P52);
// corpo e status continuam na Roboto. Rótulos em caixa alta com tracking.
// Fundo liso sem nada atrás; cores pelo mesmo caminho g26 dos módulos.
// Sem arte/logotipo/personagem protegido: só linguagem gráfica.
#include "PanelPersonaStyle.h"

namespace persona {

static constexpr uint32_t BG = 0x05070Du, RED = 0xD90429u, RED_DARK = 0x8F031Bu;
static constexpr uint32_t TEXT = 0xF5F7FAu, DIM = 0xA8B0BEu, FAINT = 0x667085u;
static constexpr uint32_t SURF = 0x141922u, BORDER = 0x2B3444u;
static constexpr uint32_t AMBER = 0xF59E0Bu, CYAN = 0x22D3EEu;
static_assert(g26C(BG) == 0x0021, "fundo Persona fora do RGB565 esperado");
static_assert(g26C(RED) == 0xD825, "vermelho Persona fora do RGB565 esperado");
static_assert(g26C(RED_DARK) == 0x8803, "vermelho noite Persona fora do RGB565 esperado");
static_assert(g26C(TEXT) == 0xF7BF, "texto Persona fora do RGB565 esperado");
static_assert(g26C(SURF) == 0x10C4, "superficie Persona fora do RGB565 esperado");
static_assert(g26C(AMBER) == 0xF4E1, "ambar Persona fora do RGB565 esperado");

static int uiStyle = 0;          // 0 atual, 1 Persona (sincronizado com a NVS)
static bool night = false;       // vermelho contido
static int idleStyle = 0;
static panelpersona::Intensity intensity;
// Retorno otimista dos interruptores Tuya: estado pretendido por
// id+code até o /api/panel confirmar (ou o prazo vencer e voltar ao real).
struct TuyaPending { String key; bool intendedOn; uint32_t at; };
static std::vector<TuyaPending> tuyaPendings;
static int sceneFlash = -1;
static uint32_t sceneFlashAt = 0;
static std::function<void()> persist;
static std::function<void()> previewIdle;
static std::function<void()> backTo25;
static std::function<void()> drawLegacyScaled;  // páginas internas atuais na moldura

inline bool active() { return panelpersona::normalizeUi(uiStyle) == panelpersona::UiStyle::Persona; }
inline uint32_t red() { return night ? RED_DARK : RED; }

// Paralelogramo inclinado: cada linha desloca proporcionalmente.
inline void para(int x, int y, int w, int h, int skew, uint32_t color, uint8_t a = 255) {
  for (int row = 0; row < h; row++) {
    int off = h > 1 ? skew * row / (h - 1) : 0;
    g26Fill(x + off, y + row, w, 1, color, a);
  }
}
inline void paraStroke(int x, int y, int w, int h, int skew, uint32_t color, int t = 2) {
  g26Line(x, y, x + w, y, t, color);
  g26Line(x + skew, y + h, x + skew + w, y + h, t, color);
  g26Line(x, y, x + skew, y + h, t, color);
  g26Line(x + w, y, x + skew + w, y + h, t, color);
}
static constexpr int BLOCK_SKEW = 14;   // diagonal de todos os blocos Persona
inline void block(int x, int y, int w, int h, uint32_t fill, uint32_t border) {
  para(x, y, w, h, BLOCK_SKEW, fill);
  paraStroke(x, y, w, h, BLOCK_SKEW, border, 2);
}
// Título de tela: condensada itálica em caixa alta com tracking.
// Quem chama passa o literal já em caixa alta (acentos corretos).
inline void label(const String& s, int x, int y, uint32_t color = DIM) {
  g26Text(s, x, y, F26_P34, color, 460, middle_left, 2);
}

inline void sidebar() {
  // Coluna diagonal: 260 px no topo, 214 px na base.
  for (int y = 0; y < H; y++) {
    int w = 260 - 46 * y / H;
    g26Fill(0, y, w, 1, red());
  }
  g26Text("GAMEHUB", 22, 26, F26_P25, TEXT, 200, middle_left, 2);
  bool alive = serverAliveNow();
  g26Circle(214, 26, 6, alive ? CYAN : AMBER);
  int activeIdx = panelpersona::navIndexForTab((int)tab);
  for (int i = 0; i < panelpersona::NAV_COUNT; i++) {
    int y = 56 + i * 59;
    int x = 14 - i;  // acompanha a diagonal sem apertar
    bool on = i == activeIdx;
    if (on) para(x, y, 206, 54, 10, TEXT);
    g26Text(panelpersona::NAV_LABELS_DISPLAY[i], x + 18, y + 27, F26_P25,
            on ? RED : TEXT, 184, middle_left, 1);
    Tab dest = (Tab)panelpersona::NAV_TABS[i];
    addButton(x, y, 216, 54, [dest]() {
      if (dest == T_HOME) scenePicker = false;
      g2Go(dest);
    }, 10);
  }
}

inline String clockText() {
  long now = nowPi();
  return now > 1700000000 ? hhmm(now) : String("--:--");
}
inline float wattsNow(int& valid) {
  float watts = 0; valid = 0;
  if (g2Fresh() && D.homeFresh)
    for (const auto& p : D.plugs) if (p.online && isfinite(p.w) && p.w >= 0) { watts += p.w; valid++; }
  return watts;
}
inline int openCount() {
  int n = 0;
  for (const auto& d : D.doors) if (d.online && d.open) n++;
  return n;
}

inline void reading() {
  const Temp *outside, *room;
  g2Sensors(outside, room);
  bool fresh = g2Fresh();
  g26Text(clockText(), 300, 42, F26_P52, TEXT, 180, middle_left);
  String roomText = fresh && D.homeFresh && room && room->online && isfinite(room->temp)
      ? num(room->temp) + "° · " + String(room->hum) + "%" : String("Sala sem leitura");
  g26Text(roomText, 486, 34, F26_P34, TEXT, 300, middle_left);
  String weather = g2WeatherFresh() ? D.city + " " + num(D.wTemp, 0) + "° " + D.wText
                                     : String("Clima indisponível");
  g26Text(weather, 486, 68, F26_R18, DIM, 430, middle_left);
  int valid = 0; float watts = wattsNow(valid);
  g26Text(valid ? num(watts, 0) + " W" : String("-- W"), 1236, 34, F26_P34, TEXT, 220, middle_right);
  String day = fresh && D.energyTodayHasData ? num(D.energyToday, 2) + " kWh hoje" : String("energia sem leitura");
  g26Text(day, 1236, 68, F26_R18, DIM, 260, middle_right);
  bool alive = serverAliveNow();
  g26Circle(930, 34, 6, alive ? CYAN : AMBER);
  g26Text(!alive ? "Offline · cache" : dataCacheNow() ? "Online · cache" : "Online",
          946, 34, F26_M18, alive ? DIM : AMBER, 180, middle_left);
}

inline void scenes() {
  const char* ids[4] = {"jogar", "filme", "noite", "apagar"};
  const char* names[5] = {"SETUP", "FILME", "NOITE", "APAGAR", "TELAS DO PC"};
  for (int i = 0; i < 5; i++) {
    int x = 300 + i * 189, y = 104, w = 175, h = 62;
    bool flash = sceneFlash == i && millis() - sceneFlashAt < 1500;
    block(x, y, w, h, flash ? TEXT : SURF, flash ? TEXT : BORDER);
    g26Text(names[i], x + w / 2 + 7, y + h / 2, F26_P25, flash ? RED : TEXT, w - 24, middle_center, 1);
    String id = i < 4 ? ids[i] : "";
    addButton(x, y, w, h, [i, id]() {
      sceneFlash = i; sceneFlashAt = millis();
      if (i == 4) { g2Go(T_PC, true); return; }
      if (!dataCurrentNow()) { toast("Controle indisponível. Aguarde a atualização."); return; }
      if (sendCommand("/api/lights", String("{\"scene\":\"") + id + "\"}"))
        toast("Cena " + String(id) + "...");
    }, BLOCK_SKEW);
  }
}

inline uint32_t lightColor(const LightItem& it) {
  uint32_t c = ((uint32_t)it.r << 16) | ((uint32_t)it.g << 8) | (uint32_t)it.b;
  return c ? c : CYAN;
}
inline void adjustLight(const LightItem& raw, int delta, int key) {
  LightItem it = lightDisplay(raw, millis());
  if (!lightCanCommand(raw) && !it.pendingPhase) {
    toast("Sem leitura desta luz. Nada foi comandado.");
    return;
  }
  int base = it.bri < 0 ? 50 : it.bri;
  int v = constrain(base + delta, 5, 100);
  // Preenchimento imediato (~4 s + sumiço de 0,8 s); o comando coalesce
  // na placa e o selo discreto fica no status até confirmar.
  panelpersona::intensityTouch(intensity, key, v, millis());
  auto cb = lightCallbacks();
  if (cb.onBri) cb.onBri(raw, v);
  dirty = true;
}
// Símbolo de power minimalista: arco aberto no topo + haste vertical.
// Desenhado por cima do preenchimento de intensidade para não sumir nele.
inline void powerSymbol(int cx, int cy, int r, uint32_t color) {
  const float kPi = 3.14159265f;
  float prevX = 0, prevY = 0;
  bool first = true;
  for (int deg = -50; deg <= 230; deg += 10) {   // abertura no topo
    float a = deg * kPi / 180.0f;
    float px = cx + r * cosf(a), py = cy + r * sinf(a);
    if (!first) g26Line(prevX, prevY, px, py, 5, color);
    prevX = px; prevY = py; first = false;
  }
  g26Line(cx, cy - r - 6, cx, cy - 2, 5, color);
}
inline void lightBlock(int x, int y, int w, int h, const LightItem& raw, int key,
                       bool detail = false) {
  LightItem it = lightDisplay(raw, millis());
  bool known = panellights::knownOf(it) || it.pendingPhase > 0;
  bool canCmd = lightCanCommand(raw) || it.pendingPhase > 0;
  uint32_t col = lightColor(it);
  panelpersona::LightGeom g = panelpersona::lightGeom(w, h);
  para(x, y, w, h, BLOCK_SKEW, SURF);
  int alpha = panelpersona::intensityVisible(intensity, key, millis())
                  ? panelpersona::intensityAlpha(intensity, millis()) : 0;
  if (alpha > 0) {
    int fw = panelpersona::fillWidth(w, intensity.percent);
    // Preenche proporcional dentro do paralelogramo, linha a linha.
    for (int row = 0; row < h; row++) {
      int off = BLOCK_SKEW * row / max(1, h - 1);
      g26Fill(x + off, y + row, fw, 1, col, (uint8_t)alpha);
    }
    // -10: a caixa do p52 é mais alta que a do B46; sem subir, a base dos
    // dígitos encostaria nos botões −/+ da grade estreita.
    g26Text(String(intensity.percent) + "%", x + g.bodyW / 2, y + h / 2 - 10,
            F26_P52, TEXT, 220, middle_center);
  }
  paraStroke(x, y, w, h, BLOCK_SKEW, known && it.on ? col : BORDER, known && it.on ? 3 : 2);
  // Nome menor na grade estreita para não truncar atrás do power.
  g26Text(it.name, x + 24, y + 26, w < 400 ? F26_P25 : F26_P34, TEXT,
          g.powerX - 32, middle_left);
  // Durante o preenchimento a porcentagem grande substitui o status
  // (sem sobreposição); o selo volta após o sumiço se ainda pendente.
  if (alpha == 0) {
    String status = panellights::statusText(it);
    g26Text(status, x + 24, y + (h < 154 ? 58 : 64), F26_R18,
            known ? (it.stale && !it.pendingPhase ? AMBER : DIM) : AMBER,
            w - 118, middle_left);
  }
  // Power: ligado na cor da luz, desligado esmaecido, sem leitura bem
  // esmaecido e sem ação de comando (só o aviso).
  uint32_t powerColor = !known ? FAINT : it.on ? col : DIM;
  powerSymbol(x + g.powerCx, y + g.powerCy, g.powerR, powerColor);
  int bw = g.btnW, bh = g.btnH, by = y + g.btnY;
  int minusX = x + g.minusX, plusX = x + g.plusX;
  bool canAdjust = canCmd && it.canBri;
  block(minusX, by, bw, bh, canAdjust ? BG : SURF, canAdjust ? col : BORDER);
  g26Text("−", minusX + bw / 2 + 7, by + bh / 2, F26_P34, canAdjust ? TEXT : FAINT, 60, middle_center);
  block(plusX, by, bw, bh, canAdjust ? BG : SURF, canAdjust ? col : BORDER);
  g26Text("+", plusX + bw / 2 + 7, by + bh / 2, F26_P34, canAdjust ? TEXT : FAINT, 60, middle_center);
  addButton(minusX, by, bw, bh, [raw, key]() { adjustLight(raw, -10, key); }, BLOCK_SKEW);
  addButton(plusX, by, bw, bh, [raw, key]() { adjustLight(raw, 10, key); }, BLOCK_SKEW);
  addButton(x + g.powerX, y + g.powerY, g.powerW, g.powerH, [raw, key]() {
    LightItem shown = lightDisplay(raw, millis());
    if (!lightCanCommand(raw) && !shown.pendingPhase) {
      toast("Sem leitura desta luz. Nada foi comandado.");
      return;
    }
    if (!shown.on && shown.bri > 0)
      panelpersona::intensityTouch(intensity, key, shown.bri, millis());
    auto cb = lightCallbacks();
    if (cb.onToggle) cb.onToggle(raw);
    dirty = true;
  }, BLOCK_SKEW * g.powerH / h);
  // Corpo à esquerda do power: liga/desliga na Home; abre detalhe na grade.
  addButton(x, y, g.bodyW, g.bodyH, [raw, detail]() {
    auto cb = lightCallbacks();
    if (detail) { if (cb.onOpen) cb.onOpen(raw); }
    else if (cb.onToggle) cb.onToggle(raw);
  }, BLOCK_SKEW * g.bodyH / h);
}

inline void equipment() {
  struct Eq { const char* name; String status; uint32_t color; Tab dest; std::function<void()> action; };
  bool fresh = g2Fresh();
  std::vector<Eq> eq;
  eq.push_back({"PC", !fresh ? "Sem leitura" : D.pcOnline ? "Ligado" : D.pcWaking ? "Ligando" : "Desligado",
                fresh && D.pcOnline ? CYAN : DIM, T_PC, []() { g2Go(T_PC); }});
  bool tvKnown = fresh && D.tvConnected && D.tvPowerKnown;
  eq.push_back({"TV", !tvKnown ? "Sem leitura" : D.tvOn ? "Ligada" : "Desligada",
                tvKnown && D.tvOn ? CYAN : DIM, T_TV, []() { g2Go(T_TV); }});
  for (int i = 0; i < 2; i++) {
    String id = i == 0 ? "ps5" : "xbox";
    const Console* con = nullptr;
    for (const auto& c : D.consoles) if (c.id == id) con = &c;
    bool avail = fresh && con && D.consoleApi && consoleFresh(*con);
    String status = !avail ? "Sem leitura" : con->power == "on" ? "Ligado" :
                    con->power == "standby" ? "Em repouso" : con->power == "off" ? "Desligado" : "Desconhecido";
    eq.push_back({i == 0 ? "PS5" : "Xbox", status,
                  avail && con->power == "on" ? CYAN : avail && con->power == "standby" ? AMBER : DIM,
                  T_CONSOLES, []() { g2Go(T_CONSOLES); }});
  }
  for (int i = 0; i < 4; i++) {
    int x = 300 + i * 236, y = 530, w = 222, h = 92;
    block(x, y, w, h, SURF, BORDER);
    g26Circle(x + 28, y + 34, 7, eq[i].color);
    g26Text(eq[i].name, x + 48, y + 34, F26_P25, TEXT, w - 64, middle_left);
    g26Text(eq[i].status, x + 24, y + 68, F26_R18, eq[i].color, w - 48, middle_left);
    auto action = eq[i].action;
    addButton(x, y, w, h, [action]() { action(); }, BLOCK_SKEW);
  }
}

inline void baseBar() {
  int open = openCount();
  bool fresh = g2Fresh();
  String alert = !fresh ? "Casa em cache" : open == 1 ? "1 janela/portão aberto" :
                 open > 1 ? String(open) + " janelas/portões abertos" : "Janelas e portão fechados";
  g26Text(alert, 300, 742, F26_M18, fresh && open ? AMBER : DIM, 520, middle_left);
  bool ready = g2Ready() && D.shutdownApi && D.shutdownCanStart;
  bool asking = confirmKey == "shutdown-all" && millis() - confirmAt < 5000;
  int x = 856, y = 714, w = 380, h = 56;
  block(x, y, w, h, asking ? RED : BG, RED);
  g26Text(asking ? "Toque de novo para desligar tudo" : "DESLIGAR TUDO · 2 TOQUES",
          x + w / 2 + 7, y + h / 2, F26_P25, TEXT, w - 32, middle_center, asking ? 0 : 1);
  addButton(x, y, w, h, [ready]() {
    if (!ready) { toast("Desligar tudo indisponível agora."); return; }
    if (!confirmed("shutdown-all")) return;
    if (sendCommand("/api/shutdown/jobs", "{\"confirmed\":true}")) {
      g2Go(T_SHUTDOWN); shutdownResult = true; toast("Desligamento em andamento...");
    }
  }, BLOCK_SKEW);
}

inline void home() {
  reading();
  scenes();
  if (D.lights.empty()) {
    block(300, 182, 936, 330, SURF, BORDER);
    g26Text("Luzes sem leitura do Pi", 768, 347, F26_P34, DIM, 700, middle_center);
  } else {
    for (int i = 0; i < 4 && i < (int)D.lights.size(); i++) {
      int x = 300 + (i % 2) * 477, y = 182 + (i / 2) * 174;
      lightBlock(x, y, 459, 158, D.lights[i], i);
    }
  }
  equipment();
  baseBar();
}

// Interruptores Tuya ("Casa (Tuya)" do visual atual): blocos grandes,
// ligado em branco com texto vermelho, desligado vazado, power minimalista.
// Item que o Pi não publica como luz (portão/fechadura etc.) é somente
// leitura: aparece com o estado, sem botão de comando.
inline void tuyaSection(const panelpersona::LightsLayout& lay) {
  if (!lay.showTuya) return;
  label("CASA (TUYA)", 300, lay.tuyaLabelY);
  bool current = dataCurrentNow();
  int bw = panelpersona::tuyaBlockW(lay.tuyaCols);
  int shown = min((int)D.tuya.size(), 8);
  for (int i = 0; i < shown; i++) {
    const Tuya& t = D.tuya[i];
    int x = 300 + (i % lay.tuyaCols) * (bw + 16);
    int y = lay.tuyaY + (i / lay.tuyaCols) * (lay.tuyaBlockH + 12);
    int h = lay.tuyaBlockH;
    String key = t.id + "|" + t.code;
    bool pending = false, intended = t.on;
    uint32_t age = 0;
    for (const auto& p : tuyaPendings)
      if (p.key == key) { pending = true; intended = p.intendedOn; age = millis() - p.at; }
    bool on = panelpersona::tuyaDisplayOn(t.on, pending, intended, age);
    bool sending = panelpersona::tuyaStillPending(t.on, pending, intended, age);
    bool canCmd = panelpersona::tuyaCommandable(t.light);
    block(x, y, bw, h, on ? TEXT : SURF, on ? TEXT : BORDER);
    uint32_t nameColor = on ? RED : canCmd && current ? TEXT : DIM;
    uint32_t subColor = on ? RED : DIM;
    g26Text(t.name, x + 22, y + h / 2 - 14, F26_P25, nameColor, bw - 92, middle_left);
    String status = !canCmd ? String(on ? "Ligado · somente leitura" : "Desligado · somente leitura")
                    : sending ? String("enviando…")
                    : !current ? String(on ? "Ligado · cache" : "Desligado · cache")
                               : String(on ? "Ligado" : "Desligado");
    g26Text(status, x + 22, y + h / 2 + 16, F26_R18, subColor, bw - 92, middle_left);
    powerSymbol(x + bw - 38, y + h / 2, 16, on ? RED : canCmd ? DIM : FAINT);
    if (!canCmd) continue;   // somente leitura: nenhum comando sai daqui
    String id = t.id, code = t.code;
    bool target = !on;
    addButton(x, y, bw, h, [id, code, key, target]() {
      if (!dataCurrentNow()) {
        toast("Sem conexão atual com o Pi. O comando não foi guardado.");
        return;
      }
      // Otimista honesto: mostra o pretendido já; se o envio for
      // recusado, desfaz; se o Pi não confirmar, o prazo volta ao real.
      bool replaced = false;
      for (auto& p : tuyaPendings)
        if (p.key == key) { p.intendedOn = target; p.at = millis(); replaced = true; }
      if (!replaced) tuyaPendings.push_back({key, target, millis()});
      bool sent = sendCommand("/api/lights",
          "{\"tuya\":" + jsonStr(id) +
          (code.length() ? ",\"code\":\"" + code + "\"" : String("")) +
          ",\"on\":" + String(target ? "true" : "false") + "}");
      if (!sent) {
        tuyaPendings.erase(std::remove_if(tuyaPendings.begin(), tuyaPendings.end(),
            [&](const TuyaPending& p) { return p.key == key; }), tuyaPendings.end());
      }
      dirty = true;
    }, BLOCK_SKEW);
  }
}

inline void lightsPage() {
  label("LUZES", 300, 42);
  String count = D.lights.size() > 8
      ? "8 de " + String((int)D.lights.size()) + " luzes"
      : String((int)D.lights.size()) + " luzes";
  g26Text(count, 1236, 42, F26_R18, DIM, 260, middle_right);
  if (lightDetailId.length()) {
    if (const LightItem* it = findLight(lightDetailId)) {
      int key = 100;
      for (int i = 0; i < (int)D.lights.size(); i++) if (D.lights[i].id == it->id) key = i;
      lightBlock(300, 84, 936, 250, *it, key);
      // Cores em blocos grandes, só quando a luz aceita cor.
      if (it->canColor) {
        label("CORES", 300, 372);
        int n = min((int)D.colors.size(), 6);
        for (int i = 0; i < n; i++) {
          auto& c = D.colors[i];
          int x = 300 + i * 158, y = 404, w = 144, h = 104;
          uint32_t col = ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | (uint32_t)c.b;
          block(x, y, w, h, col, TEXT);
          String ckey = c.key; LightItem item = *it;
          int cr = c.r, cg = c.g, cbl = c.b;
          addButton(x, y, w, h, [item, ckey, cr, cg, cbl, key]() {
            LightItem shown = lightDisplay(item, millis());
            if (shown.bri > 0)
              panelpersona::intensityTouch(intensity, key, shown.bri, millis());
            auto cb = lightCallbacks();
            if (cb.onColor) cb.onColor(item, ckey, cr, cg, cbl);
            dirty = true;
          }, BLOCK_SKEW);
        }
      }
      block(300, 548, 300, 72, SURF, BORDER);
      g26Text("Voltar às luzes", 457, 584, F26_P25, TEXT, 280, middle_center);
      addButton(300, 548, 300, 72, []() { lightDetailId = ""; dirty = true; }, BLOCK_SKEW);
      if (it->canEffects) {
        block(632, 548, 360, 72, SURF, BORDER);
        g26Text("Efeitos e mais controles", 819, 584, F26_P25, TEXT, 340, middle_center);
        addButton(632, 548, 360, 72, []() {
          auto cb = lightCallbacks();
          if (cb.onEffects) cb.onEffects();
        }, BLOCK_SKEW);
      }
      baseBar();
      return;
    }
    lightDetailId = "";
  }
  panelpersona::LightsLayout lay =
      panelpersona::lightsLayout((int)D.lights.size(), (int)D.tuya.size());
  for (int i = 0; i < (int)D.lights.size() && i < 8; i++) {
    int x = 300 + (i % 3) * 316;
    int y = lay.gridY + (i / 3) * (lay.rowH + lay.rowGap);
    lightBlock(x, y, 300, lay.rowH, D.lights[i], i, true);
  }
  tuyaSection(lay);
  baseBar();
}

inline void casaPage() {
  label("CASA", 300, 42);
  int y = 84;
  for (int i = 0; i < (int)D.temps.size() && i < 4; i++) {
    auto& t = D.temps[i];
    int x = 300 + (i % 2) * 477, yy = y + (i / 2) * 150;
    block(x, yy, 459, 134, SURF, BORDER);
    g26Text(t.name, x + 24, yy + 34, F26_P25, TEXT, 410, middle_left);
    String v = g2Fresh() && t.online && isfinite(t.temp)
        ? num(t.temp) + "° · " + String(t.hum) + "%" : String("Sem leitura");
    g26Text(v, x + 24, yy + 84, F26_P34, TEXT, 410, middle_left);
  }
  y = 400;
  for (int i = 0; i < (int)D.doors.size() && i < 4; i++) {
    auto& d = D.doors[i];
    int x = 300 + i * 236;
    bool alert = d.online && d.open;
    block(x, y, 222, 120, SURF, alert ? AMBER : BORDER);
    g26Text(d.name, x + 20, y + 34, F26_P25, TEXT, 190, middle_left);
    g26Text(!d.online ? "Sem leitura" : d.open ? "Aberto" : "Fechado",
            x + 20, y + 78, F26_R18, alert ? AMBER : DIM, 190, middle_left);
  }
  g26Text("Portões e fechaduras: somente leitura", 300, 566, F26_R18, DIM, 700, middle_left);
  baseBar();
}

inline void jogosPage() {
  label("JOGOS", 300, 42);
  Game g; bool live = !D.playing.empty();
  if (live) g = D.playing[0];
  else if (!D.recent.empty()) g = D.recent[0];
  block(300, 84, 936, 240, SURF, BORDER);
  g26Text(live ? "JOGANDO AGORA" : "ÚLTIMO JOGO", 332, 124, F26_P25, RED, 500, middle_left, 2);
  g26Text(g.title.length() ? g.title : String("Nenhum jogo ainda"), 332, 190, F26_P52, TEXT, 860, middle_left);
  g26Text(g.title.length() ? pfName(g.pf) + (g.sub.length() ? " · " + g.sub : String("")) : String(""),
          332, 252, F26_R20, DIM, 860, middle_left);
  int n = min((int)D.recent.size(), 4);
  for (int i = 0; i < n; i++) {
    auto& r = D.recent[i];
    int x = 300 + i * 236, y = 356;
    block(x, y, 222, 170, SURF, BORDER);
    g26Text(r.title, x + 20, y + 52, F26_P25, TEXT, 190, middle_left);
    g26Text(pfName(r.pf), x + 20, y + 104, F26_R18, pfColor(r.pf), 190, middle_left);
    g26Text(ago(r.last), x + 20, y + 136, F26_R18, DIM, 190, middle_left);
  }
  baseBar();
}

inline void optionBlock(int x, int y, int w, const String& text, bool on,
                        std::function<void()> fn) {
  block(x, y, w, 72, on ? TEXT : SURF, on ? TEXT : BORDER);
  g26Text(text, x + w / 2 + 7, y + 36, F26_P25, on ? RED : TEXT, w - 28, middle_center);
  addButton(x, y, w, 72, fn, BLOCK_SKEW);
}
inline void configPage() {
  label("CONFIGURAÇÕES", 300, 42);
  g26Text("Estilo da tela", 300, 96, F26_P34, TEXT, 500, middle_left);
  optionBlock(300, 124, 300, "Atual", !active(), []() {
    uiStyle = 0; if (persist) persist(); dirty = true; toast("Estilo atual");
  });
  optionBlock(632, 124, 300, "Persona", active(), []() {
    uiStyle = 1; if (persist) persist(); dirty = true; toast("Estilo Persona");
  });
  g26Text("Vermelho", 300, 244, F26_P34, TEXT, 500, middle_left);
  optionBlock(300, 272, 300, "Dia", !night, []() {
    night = false; if (persist) persist(); dirty = true;
  });
  optionBlock(632, 272, 300, "Noite contida", night, []() {
    night = true; if (persist) persist(); dirty = true;
  });
  g26Text("Descanso", 300, 392, F26_P34, TEXT, 500, middle_left);
  const char* names[4] = {"Grade", "Noite", "Fusão", "Persona"};
  for (int i = 0; i < 4; i++) {
    int x = 300 + i * 236;
    String nm = names[i];
    optionBlock(x, 420, 222, nm, idleStyle == i, [i, nm]() {
      idleStyle = i; if (persist) persist(); dirty = true;
      toast(String("Descanso: ") + nm);
    });
  }
  optionBlock(300, 532, 300, "Ver descanso", false, []() {
    if (previewIdle) previewIdle();
  });
  optionBlock(632, 532, 300, panelOta.active() ? "OTA ativa" : "Ativar OTA", panelOta.active(), []() {
    if (commandBusy) toast("Aguarde a operação atual terminar.");
    else { panelOta.enable(); dirty = true; }
  });
  if (panelOta.active()) {
    g26Text("Código " + panelOta.code(), 964, 568, F26_P34, TEXT, 270, middle_left);
  }
  optionBlock(300, 632, 380, "Voltar à interface 2.5", false, []() {
    if (backTo25) backTo25();
  });
  g26Text("Brilho, arte e diagnóstico continuam no visual atual.",
          712, 668, F26_R18, DIM, 520, middle_left);
}

inline void idle() {
  g26Round(0, 0, W, H, 0, BG);
  // Cunha vermelha contida na base, sem nada atrás do conteúdo.
  for (int y = 700; y < H; y++) g26Fill(0, y, 420 - (y - 700) * 2, 1, red());
  idle26::Data d = idle26::gather();
  g26Text(d.date, 72, 82, F26_P25, DIM, 700, middle_left, 2);
  g26Text(d.clock, 64, 250, F26_CLOCK, TEXT, 760, middle_left);
  g26Text(d.roomName + " " + d.roomTemp + " · " + d.roomDetail, 72, 386, F26_P34, TEXT, 900, middle_left);
  int y = 470;
  auto line = [&](const String& a, const String& b, bool alert = false) {
    g26Text(a, 72, y, F26_R20, alert ? AMBER : DIM, 360, middle_left);
    g26Text(b, 460, y, F26_P34, alert ? AMBER : TEXT, 700, middle_left);
    y += 54;
  };
  line(d.city, d.weatherMain + " · " + d.weatherDetail);
  line("Luzes", d.lightsTitle + " · " + d.lightsDetail);
  line("Consumo", d.powerMain + " · " + d.powerDetail);
  line("Casa", d.houseTitle, d.house == panelidle::House::Open);
  line("Equipamentos", d.equipTitle);
  g26Text(d.alive ? (d.fresh ? "online" : "online · dados em cache") : "offline · dados em cache",
          1208, 82, F26_R18, d.alive ? DIM : AMBER, 300, middle_right);
  g26Text("toque em qualquer lugar para acordar", 1208, 764, F26_R18, FAINT, 520, middle_right);
}

inline void render() {
  g26Round(0, 0, W, H, 0, BG);
  if (!D.ok && tab != T_PANEL) {
    sidebar();
    g26Text("Sem conexão com o Pi", 768, 330, F26_P52, TEXT, 800, middle_center);
    g26Text("Dados em cache indisponíveis. Configurações continua acessível.",
            768, 400, F26_R20, DIM, 800, middle_center);
    if (panelOta.active())
      g26Text("Código OTA " + panelOta.code(), 768, 470, F26_P34, TEXT, 600, middle_center);
    return;
  }
  if (tab == T_HOME) home();
  else if (tab == T_LUZES) lightsPage();
  else if (tab == T_CASA || tab == T_CASA_MENU) casaPage();
  else if (tab == T_JOGOS) jogosPage();
  else if (tab == T_PANEL) configPage();
  else if (drawLegacyScaled) drawLegacyScaled();
  else home();
  sidebar();
}

}  // namespace persona
