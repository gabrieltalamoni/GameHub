#pragma once
#include "PanelCustomEdit.h"
#include "PanelSceneEvent.h"
// GameHub Guition 2.6 — cenas de exibição no visual aprovado.
// Spatial e Ambient usam a Home 2.6 (sala ilustrada). As demais telas seguem
// os modelos aprovados: Command Deck, Gaming, Cinema, Security, Energy e
// Personalizado, além do gerenciador de cenas.
// Escolher cena só troca a apresentação: não aciona luz, TV, PC nem console.
// SPDX-License-Identifier: GPL-3.0-or-later

// ---- Peças comuns ---------------------------------------------------------

static void s26Panel(int x, int y, int w, int h) {
  g26Round(x, y, w, h, 10, G6_SURF2);
  g26Stroke(x, y, w, h, 10, 1, G6_SURF);
}

static void s26Card(int x, int y, int w, int h) {
  g26Round(x, y, w, h, 8, 0x1E2022u);
  g26Stroke(x, y, w, h, 8, 1, G6_SURF);
}

// Trilho com botão. Só desenha o valor; quem chama decide o comando.
static void s26Slider(int x, int y, int w, int v, uint32_t col, bool enabled, std::function<void(int)> fn) {
  int ty = y + 17;
  g26Round(x, ty - 4, w, 8, 4, G6_OFF);
  int kx = x + w * constrain(v, 0, 100) / 100;
  if (v > 0) g26Round(x, ty - 4, kx - x, 8, 4, col);
  g26Circle(kx, ty, 9, enabled ? G6_TEXT : G6_GRAY);
  if (enabled) addButton(x - 12, y, w + 24, 34, [x, w, fn]() {
    int val = constrain((tapX - x) * 100 / max(1, w), 5, 100);
    fn(val);
  });
}

static void s26Pill(int x, int y, int w, int h, const String& text, uint32_t edge, uint32_t fg) {
  g26Round(x, y, w, h, h / 2, G6_BG);
  g26Stroke(x, y, w, h, h / 2, 2, edge);
  g26Text(text, x + w / 2, y + h / 2, F26_M18, fg, w - 16, middle_center);
}

static void s26Button(int x, int y, int w, int h, const String& label, uint32_t fill, uint32_t fg,
                      bool enabled, std::function<void()> fn) {
  g26Round(x, y, w, h, 8, enabled ? fill : G6_SURF2);
  if (!enabled) g26Stroke(x, y, w, h, 8, 1, G6_SURF);
  g26Text(label, x + w / 2, y + h / 2, F26_B22, enabled ? fg : G6_GRAY, w - 20, middle_center);
  if (enabled) addButton(x, y, w, h, fn);
}

static String s26Watts() {
  if (!g2Fresh() || !D.homeFresh) return "--";
  float watts = 0; int valid = 0;
  for (const auto& p : D.plugs) if (p.online && isfinite(p.w) && p.w >= 0) { watts += p.w; valid++; }
  return valid ? num(watts, 0) : String("--");
}

static String s26TvState() {
  if (!g2Fresh() || !D.tvConnected) return "Sem leitura";
  if (!D.tvPowerKnown) return "Estado desconhecido";
  return D.tvOn ? "Ligada" : "Desligada";
}

// ---- Command Deck ---------------------------------------------------------

static void drawCommandDeck() {
  const int cw = 278, gap = 16, x0 = 96, y0 = 89;
  auto card = [&](int i, int row, const String& title, const String& value, const String& sub,
                  uint32_t accent, const gh26icon::Icon& icon) {
    int x = x0 + (i % 4) * (cw + gap), y = y0 + row * 192;
    s26Panel(x, y, cw, 176);
    g26Circle(x + 40, y + 40, 22, accent, 40);
    g26Icon(icon, x + 40, y + 40, accent);
    g26Text(title, x + 74, y + 26, F26_M18, G6_DIM, cw - 94);
    g26Text(value, x + 20, y + 78, F26_B30, G6_TEXT, cw - 40);
    g26Text(sub, x + 20, y + 122, F26_R18, G6_DIM, cw - 40);
  };
  bool fresh = g2Fresh();
  String pc = fresh ? (D.pcOnline ? String("Ligado") : D.pcWaking ? String("Ligando...") : String("Sem conexão")) : String("Sem leitura");
  card(0, 0, "PC", pc, fresh && D.pcMetricsFresh ? "CPU " + metric(D.cpuTemp, "°", true) : String("Sem telemetria"), G6_CYAN, gh26icon::monitor_34);
  card(1, 0, "TV", s26TvState(), g2TvSource(), G6_CYAN, gh26icon::tv_34);
  for (int i = 0; i < 2; i++) {
    String id = i == 0 ? "ps5" : "xbox";
    const Console* con = nullptr;
    for (const auto& c : D.consoles) if (c.id == id) { con = &c; break; }
    bool ok = con && D.consoleApi && consoleFresh(*con);
    String st = ok ? consolePower(*con) : String("Sem leitura");
    if (st == "Estado desconhecido") st = "Desconhecido";
    card(2 + i, 0, i == 0 ? "PS5" : "Xbox", st, ok ? String("Pronto") : String("Sem leitura"),
         ok && con->power == "on" ? G6_LIME : G6_GRAY, i == 0 ? gh26icon::gamepad_34 : gh26icon::gamepad_34);
  }
  struct Row { const char* name; const char* dev; bool configured, ok, on; int bri; uint32_t accent; };
  const Row rows[3] = {
    {"Consoles", "cob", true, D.cobOk, D.cobOn, D.cobBri, G6_YEL},
    {"Mesa PC", "ws", true, D.wsOk, D.wsOn, D.wsBri, G6_CYAN},
    {"LED teto", "ceiling", D.ceilingConfigured, D.ceilingOk, D.ceilingOn, D.ceilingBri, G6_YEL},
  };
  for (int i = 0; i < 3; i++) {
    const Row& r = rows[i];
    int x = x0 + i * (cw + gap), y = y0 + 192;
    s26Panel(x, y, cw, 176);
    bool known = g2Fresh() && r.configured && r.ok;
    bool lit = known && r.on;
    g26Text(r.name, x + 20, y + 20, F26_M22, G6_TEXT, cw - 40);
    g26Text(!r.configured ? String("Indisponível") : !known ? String("Sem leitura") : lit ? String(constrain(r.bri, 0, 100)) + "% · Acesa" : String("0% · Apagada"),
            x + 20, y + 52, F26_R18, lit ? G6_LIME : G6_DIM, cw - 40);
    String dev = r.dev;
    s26Slider(x + 20, y + 92, cw - 40, lit ? constrain(r.bri, 0, 100) : 0, r.accent, known, [dev](int v) {
      if (!g2Ready()) { toast("Controle indisponível."); return; }
      if (sendCommand("/api/lights", "{\"dev\":" + jsonStr(dev) + ",\"bri\":" + String(v) + ",\"on\":true}"))
        toast("Brilho " + String(v) + "%");
    });
    bool on = r.on;
    s26Button(x + 20, y + 128, cw - 40, 34, lit ? "Apagar" : "Acender", G6_SURF, G6_TEXT, known, [dev, on]() {
      if (!g2Ready()) { toast("Controle indisponível."); return; }
      sendCommand("/api/lights", "{\"dev\":" + jsonStr(dev) + ",\"on\":" + String(on ? "false" : "true") + "}");
    });
  }
  s26Panel(x0 + 3 * (cw + gap), y0 + 192, cw, 176);
  g26Text("Cenas de luz", x0 + 3 * (cw + gap) + 20, y0 + 212, F26_M22, G6_TEXT, cw - 40);
  g26Text("Setup, Filme, Noite e Apagar", x0 + 3 * (cw + gap) + 20, y0 + 250, F26_R18, G6_DIM, cw - 40);
  g26Text("ficam no rodapé.", x0 + 3 * (cw + gap) + 20, y0 + 276, F26_R18, G6_DIM, cw - 40);
  g26Text("Cena de tela não muda a luz.", x0 + 3 * (cw + gap) + 20, y0 + 320, F26_R18, G6_GRAY, cw - 40);

  // Faixa de resumo: fecha o espaço livre abaixo dos cartões.
  s26Panel(96, 470, 1160, 140);
  const Temp *outside, *room;
  g2Sensors(outside, room);
  g26Text("Consumo", 120, 486, F26_M18, G6_DIM, 300);
  g26Text(s26Watts() + " W", 120, 514, F26_B28, G6_YEL, 320);
  g6Sep(470, 490, 2, 100);
  g26Text("Ambiente", 510, 486, F26_M18, G6_DIM, 300);
  g26Text(room ? num(room->temp, 1) + "°C · " + num(room->hum, 0) + "%" : String("Sem leitura"),
          510, 514, F26_B28, room ? G6_TEXT : G6_GRAY, 340);
  g6Sep(880, 490, 2, 100);
  int open = 0, known = 0;
  if (g2Fresh() && D.homeFresh) for (const auto& d : D.doors) if (!d.gate) { if (d.online) { known++; if (d.open) open++; } }
  g26Text("Janelas", 920, 486, F26_M18, G6_DIM, 300);
  g26Text(!known ? String("Sem leitura") : open ? String(open) + (open == 1 ? " aberta" : " abertas") : String(known) + " fechadas",
          920, 514, F26_B28, open ? G6_YEL : known ? G6_LIME : G6_GRAY, 320);
}

// ---- Gaming ---------------------------------------------------------------

static void drawGaming() {
  bool fresh = g2Fresh();
  bool metrics = fresh && D.pcOnline && D.pcMetricsFresh && D.pcMetricsAt > 0 &&
                 nowPi() - D.pcMetricsAt <= 30 && nowPi() >= D.pcMetricsAt;
  s26Panel(96, 89, 740, 420);
  g26Text("Desempenho em tempo real", 120, 105, F26_B28, G6_TEXT, 600);
  g26Text(metrics ? "Amostra " + ago(D.pcMetricsAt) : String("Sem telemetria do PC"), 120, 141, F26_R18, G6_DIM, 600);
  struct Gauge { const char* label; float value; const char* unit; uint32_t col; };
  const Gauge g[3] = {{"CPU", D.cpuTemp, "°C", G6_YEL}, {"GPU", D.gpuTemp, "°C", G6_CYAN}, {"RAM", D.ramLoad, "%", G6_LIME}};
  for (int i = 0; i < 3; i++) {
    int cx = 96 + 140 + i * 230, cy = 268;
    bool ok = metrics && isfinite(g[i].value);
    g26Ring(cx, cy, 62, 9, G6_OFF);
    if (ok) {
      float pct = constrain(g[i].value, 0.0f, 100.0f) / 100.0f;
      int steps = (int)(pct * 44);
      for (int s = 0; s < steps; s++) {
        float a = -1.5708f + 6.2832f * (float)s / 44.0f;
        g26Circle(cx + (int)(cosf(a) * 62), cy + (int)(sinf(a) * 62), 5, g[i].col);
      }
    }
    g26Text(g[i].label, cx, cy - 26, F26_M18, G6_DIM, 120, middle_center);
    g26Text(ok ? num(g[i].value, 0) : String("--"), cx, cy + 2, F26_B46, ok ? G6_TEXT : G6_GRAY, 120, middle_center);
    g26Text(ok ? g[i].unit : "", cx, cy + 40, F26_M18, ok ? g[i].col : G6_GRAY, 120, middle_center);
  }
  s26Card(120, 372, 330, 110);
  g26Text("Processador", 140, 388, F26_M18, G6_DIM, 290);
  g26Text(D.cpuName.length() ? D.cpuName : String("Não informado"), 140, 416, F26_M22, G6_TEXT, 290);
  g26Text(metrics ? "Uso " + num(D.cpuLoad, 0) + "%" : String("Sem leitura"), 140, 450, F26_R18, G6_DIM, 290);
  s26Card(482, 372, 330, 110);
  g26Text("Placa de vídeo", 502, 388, F26_M18, G6_DIM, 290);
  g26Text(D.gpuName.length() ? D.gpuName : String("Não informada"), 502, 416, F26_M22, G6_TEXT, 290);
  g26Text(metrics ? "Uso " + num(D.gpuLoad, 0) + "%" : String("Sem leitura"), 502, 450, F26_R18, G6_DIM, 290);

  s26Panel(852, 89, 404, 420);
  g26Text("Sessão atual", 876, 105, F26_B28, G6_TEXT, 360);
  for (int i = 0; i < 2; i++) {
    String id = i == 0 ? "ps5" : "xbox";
    const Console* con = nullptr;
    for (const auto& c : D.consoles) if (c.id == id) { con = &c; break; }
    bool ok = con && D.consoleApi && consoleFresh(*con);
    int y = 148 + i * 62;
    g26Circle(890, y + 16, 6, ok && con->power == "on" ? G6_LIME : G6_GRAY);
    g26Text(i == 0 ? "PS5" : "Xbox", 910, y, F26_M22, G6_TEXT, 200);
    g26Text(ok ? consolePower(*con) : String("Sem leitura"), 910, y + 28, F26_R18, G6_DIM, 300);
  }
  g26Text("Iluminação da cena", 876, 288, F26_M22, G6_TEXT, 360);
  struct Row { const char* name; const char* dev; bool configured, ok, on; int bri; uint32_t col; };
  const Row rows[3] = {
    {"Mesa PC", "ws", true, D.wsOk, D.wsOn, D.wsBri, G6_CYAN},
    {"Consoles", "cob", true, D.cobOk, D.cobOn, D.cobBri, G6_YEL},
    {"Teto", "ceiling", D.ceilingConfigured, D.ceilingOk, D.ceilingOn, D.ceilingBri, G6_YEL},
  };
  for (int i = 0; i < 3; i++) {
    const Row& r = rows[i];
    int y = 324 + i * 60;
    bool known = g2Fresh() && r.configured && r.ok;
    bool lit = known && r.on;
    g26Text(r.name, 876, y, F26_R18, G6_TEXT, 120);
    g26Text(!r.configured ? String("--") : !known ? String("--") : String(constrain(r.bri, 0, 100)) + "%",
            1232, y, F26_R18, lit ? G6_TEXT : G6_DIM, 60, top_right);
    String dev = r.dev;
    s26Slider(876, y + 24, 356, lit ? constrain(r.bri, 0, 100) : 0, r.col, known, [dev](int v) {
      if (!g2Ready()) { toast("Controle indisponível."); return; }
      if (sendCommand("/api/lights", "{\"dev\":" + jsonStr(dev) + ",\"bri\":" + String(v) + ",\"on\":true}"))
        toast("Brilho " + String(v) + "%");
    });
  }

  s26Panel(96, 525, 1160, 131);
  g26Text("Temperatura", 120, 541, F26_M18, G6_DIM, 300);
  g26Text(metrics ? num(D.cpuTemp, 0) + "°C CPU · " + num(D.gpuTemp, 0) + "°C GPU" : String("Sem leitura"),
          120, 569, F26_B28, metrics ? G6_TEXT : G6_GRAY, 520);
  g6Sep(660, 545, 2, 92);
  g26Text("Consumo", 700, 541, F26_M18, G6_DIM, 300);
  g26Text(s26Watts() + " W", 700, 569, F26_B28, G6_YEL, 400);
  g26Text("Temperaturas são somente leitura.", 96, 664, F26_R16, G6_GRAY, 700);
}

// ---- Cinema ---------------------------------------------------------------

static void drawCinema() {
  bool fresh = g2Fresh();
  bool known = fresh && D.tvConnected && D.tvPowerKnown;
  bool on = known && D.tvOn;
  s26Panel(96, 89, 740, 420);
  g26Text("TV do quarto", 120, 105, F26_B28, G6_TEXT, 400);
  g26Icon(gh26icon::tv_34, 140, 176, on ? G6_TEXT : G6_DIM);
  g26Text(s26TvState(), 176, 158, F26_B28, on ? G6_LIME : G6_DIM, 400);
  g26Text(D.tvApp.length() ? D.tvApp : g2TvSource(), 176, 196, F26_R18, G6_DIM, 500);
  g26Text(D.tvModel.length() ? D.tvModel : String("Modelo não informado"), 120, 236, F26_R18, G6_GRAY, 600);
  s26Button(120, 288, 276, 74, "Assistir agora", G6_CYAN, G6_BG, g2Ready() && known, []() {
    if (sendCommand("/api/tv", "{\"action\":\"casa\"}")) toast("Abrindo a casa na TV...");
  });
  s26Button(408, 288, 404, 74, "Abrir GameHub na TCL", G6_SURF, G6_TEXT, g2Ready() && on, []() {
    if (sendCommand("/api/tv", "{\"action\":\"gamehub\"}")) toast("Abrindo GameHub na TCL...");
  });
  g26Text("Volume", 120, 388, F26_M18, G6_DIM, 120);
  g26Text(known && D.tvVolMax > 0 ? String(D.tvVol) + " / " + String(D.tvVolMax) : String("--"),
          120, 414, F26_B28, known ? G6_TEXT : G6_GRAY, 160);
  s26Button(300, 396, 88, 52, "−", G6_SURF, G6_TEXT, g2Ready() && known, []() {
    if (sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"vol_down\"}")) toast("Volume −");
  });
  s26Button(400, 396, 88, 52, "+", G6_SURF, G6_TEXT, g2Ready() && known, []() {
    if (sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"vol_up\"}")) toast("Volume +");
  });
  s26Button(500, 396, 150, 52, D.tvMuted ? "Com som" : "Mudo", G6_SURF, G6_TEXT, g2Ready() && known, []() {
    if (sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"mute\"}")) toast("Mudo");
  });
  s26Button(662, 396, 150, 52, "Home", G6_SURF, G6_TEXT, g2Ready() && known, []() {
    if (sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"home\"}")) toast("Home");
  });

  s26Panel(852, 89, 404, 420);
  g26Text("Sessão", 876, 105, F26_B28, G6_TEXT, 360);
  g26Text(D.tvApp.length() ? D.tvApp : String("Sem aplicativo"), 876, 148, F26_M22, G6_TEXT, 356);
  g26Text(on ? "Reproduzindo na TV" : "TV desligada", 876, 180, F26_R18, on ? G6_LIME : G6_DIM, 356);
  g26Round(876, 214, 356, 8, 4, G6_OFF);
  g26Text("O Pi não informa o progresso da reprodução.", 876, 232, F26_R16, G6_GRAY, 356);
  g26Text("Iluminação da cena", 876, 288, F26_M22, G6_TEXT, 360);
  struct Row { const char* name; const char* dev; bool configured, ok, on; int bri; uint32_t col; };
  const Row rows[3] = {
    {"Mesa PC", "ws", true, D.wsOk, D.wsOn, D.wsBri, G6_CYAN},
    {"Consoles", "cob", true, D.cobOk, D.cobOn, D.cobBri, G6_YEL},
    {"Teto", "ceiling", D.ceilingConfigured, D.ceilingOk, D.ceilingOn, D.ceilingBri, G6_YEL},
  };
  for (int i = 0; i < 3; i++) {
    const Row& r = rows[i];
    int y = 324 + i * 60;
    bool knownL = g2Fresh() && r.configured && r.ok;
    bool lit = knownL && r.on;
    g26Text(r.name, 876, y, F26_R18, G6_TEXT, 120);
    g26Text(!r.configured ? String("--") : !knownL ? String("--") : String(constrain(r.bri, 0, 100)) + "%",
            1232, y, F26_R18, lit ? G6_TEXT : G6_DIM, 60, top_right);
    String dev = r.dev;
    s26Slider(876, y + 24, 356, lit ? constrain(r.bri, 0, 100) : 0, r.col, knownL, [dev](int v) {
      if (!g2Ready()) { toast("Controle indisponível."); return; }
      if (sendCommand("/api/lights", "{\"dev\":" + jsonStr(dev) + ",\"bri\":" + String(v) + ",\"on\":true}"))
        toast("Brilho " + String(v) + "%");
    });
  }

  s26Panel(96, 525, 1160, 131);
  const Temp *outside, *room;
  g2Sensors(outside, room);
  g26Text("Ambiente", 120, 541, F26_M18, G6_DIM, 300);
  g26Text(room ? num(room->temp, 1) + "°C · " + num(room->hum, 0) + "%" : String("Sem leitura"),
          120, 569, F26_B28, room ? G6_TEXT : G6_GRAY, 460);
  g6Sep(660, 545, 2, 92);
  g26Text("Consumo", 700, 541, F26_M18, G6_DIM, 300);
  g26Text(s26Watts() + " W", 700, 569, F26_B28, G6_YEL, 400);
  g26Text("A cena física só muda pelo atalho Filme, não por abrir esta tela.", 96, 664, F26_R16, G6_GRAY, 900);
}

// ---- Security -------------------------------------------------------------

static void drawSecurity() {
  bool fresh = g2Fresh() && D.homeFresh;
  std::vector<const Door*> list;
  for (const auto& d : D.doors) if (!d.gate) list.push_back(&d);
  std::sort(list.begin(), list.end(), [](const Door* a, const Door* b) { return a->name < b->name; });
  int open = 0;
  for (const Door* d : list) if (fresh && d->online && d->open) open++;

  s26Panel(96, 89, 740, 200);
  g26Text("Janelas", 120, 105, F26_B28, G6_TEXT, 300);
  s26Pill(560, 100, 252, 40, open == 0 ? String("Tudo fechado") : open == 1 ? String("1 janela aberta") : String(open) + " janelas abertas",
          open ? G6_YEL : G6_LIME, open ? G6_YEL : G6_LIME);
  if (list.empty()) g26Text("Nenhuma janela cadastrada", 120, 176, F26_R18, G6_GRAY, 600);
  for (size_t i = 0; i < list.size() && i < 3; i++) {
    const Door* d = list[i];
    int x = 120 + (int)i * 232;
    bool ok = fresh && d->online;
    bool isOpen = ok && d->open;
    s26Card(x, 152, 216, 118);
    if (isOpen) g26Stroke(x, 152, 216, 118, 8, 2, G6_YEL);
    g26Icon(gh26icon::window_22, x + 108, 186, isOpen ? G6_YEL : G6_TEXT);
    g26Text(d->name, x + 108, 212, F26_M18, G6_TEXT, 200, middle_center);
    s26Pill(x + 48, 232, 120, 28, !ok ? String("Sem leitura") : isOpen ? String("Aberta") : String("Fechada"),
            !ok ? G6_GRAY : isOpen ? G6_YEL : G6_LIME, !ok ? G6_GRAY : isOpen ? G6_YEL : G6_LIME);
  }

  s26Panel(96, 305, 740, 195);
  g26Text("Câmeras", 120, 321, F26_B28, G6_TEXT, 300);
  if (!D.cameraConfigured || D.cameraChannels.empty()) {
    g26Text("Sem acesso ao DVR configurado.", 120, 380, F26_R18, G6_GRAY, 600);
    g26Text("Cadastre na aba Câmeras do site GameHub.", 120, 412, F26_R16, G6_GRAY, 600);
  } else {
    for (int i = 0; i < 2; i++) {
      int x = 120 + i * 350;
      s26Card(x, 356, 330, 136);
      g26Icon(gh26icon::camera_34, x + 165, 384, G6_TEXT);
      g26Text("Câmera " + String(i + 1), x + 165, 408, F26_M18, G6_TEXT, 300, middle_center);
      g26Text("Sem transmissão", x + 165, 432, F26_R16, G6_GRAY, 300, middle_center);
      s26Button(x + 40, 456, 250, 30, "Abrir", G6_BG, G6_LIME, true, []() { g2Go(T_CAMERAS); });
      g26Stroke(x + 40, 456, 250, 30, 15, 2, G6_LIME);
    }
  }

  s26Panel(852, 89, 404, 110);
  g26Text("Movimento", 876, 105, F26_B28, G6_TEXT, 360);
  bool motion = fresh && D.hasMotion && D.motionOnline && D.lastSeen > 0;
  g26Icon(gh26icon::run_40, 906, 158, motion ? G6_LIME : G6_GRAY);
  g26Text(D.motionName.length() ? D.motionName : String("Sem sensor"), 946, 138, F26_M22, G6_TEXT, 290);
  g26Text(motion ? ago(D.lastSeen) : String("Sem leitura"), 946, 168, F26_R18, motion ? G6_LIME : G6_GRAY, 290);

  s26Panel(852, 215, 404, 285);
  g26Text("Eventos", 876, 231, F26_B28, G6_TEXT, 360);
  int row = 0;
  for (const Door* d : list) {
    if (row >= 2) break;
    if (!(fresh && d->online && d->open)) continue;
    int y = 280 + row * 62;
    g26Icon(gh26icon::window_22, 900, y + 14, G6_YEL);
    g26Text(d->name + " · Aberta", 930, y, F26_M18, G6_YEL, 300);
    row++;
  }
  if (motion && row < 2) {
    int y = 280 + row * 62;
    g26Icon(gh26icon::run_40, 900, y + 14, G6_LIME);
    g26Text(D.motionName + " · " + ago(D.lastSeen), 930, y, F26_M18, G6_LIME, 300);
    row++;
  }
  if (row == 0) g26Text("Nenhum evento recente", 876, 288, F26_R18, G6_GRAY, 356);
  g26Text("Sensor não abre nem fecha janela.", 876, 452, F26_R16, G6_GRAY, 356);

  s26Panel(96, 516, 1160, 140);
  const Temp *outside, *room;
  g2Sensors(outside, room);
  g26Text("Exterior", 120, 532, F26_M18, G6_DIM, 300);
  g26Text(outside ? num(outside->temp, 1) + "° · " + num(outside->hum, 0) + "%" : String("--"),
          120, 560, F26_B28, outside ? G6_YEL : G6_GRAY, 320);
  g6Sep(470, 536, 2, 100);
  g26Text("Interno", 510, 532, F26_M18, G6_DIM, 300);
  g26Text(room ? num(room->temp, 1) + "° · " + num(room->hum, 0) + "%" : String("--"),
          510, 560, F26_B28, room ? G6_YEL : G6_GRAY, 320);
  g6Sep(860, 536, 2, 100);
  g26Text("Consumo", 900, 532, F26_M18, G6_DIM, 300);
  g26Text(s26Watts() + " W", 900, 560, F26_B28, G6_YEL, 320);
}

// ---- Energy ---------------------------------------------------------------

static void s26Spark(int x, int y, int w, int h, const ChartSeries* series, uint32_t color) {
  if (!series || series->points.size() < 2 || series->to <= series->from) {
    g26Text("Sem série", x + w / 2, y + h / 2, F26_R18, G6_GRAY, w, middle_center);
    return;
  }
  float lo = INFINITY, hi = -INFINITY; int valid = 0;
  for (const auto& p : series->points) if (p.has && isfinite(p.v)) { lo = min(lo, p.v); hi = max(hi, p.v); valid++; }
  if (valid < 2) {
    g26Text("Sem série", x + w / 2, y + h / 2, F26_R18, G6_GRAY, w, middle_center);
    return;
  }
  if (hi - lo < 0.05f) { float mid = (hi + lo) / 2; lo = mid - 0.5f; hi = mid + 0.5f; }
  for (int i = 0; i <= 4; i++) {
    int gy = y + h * i / 4;
    g26Line(x, gy, x + w, gy, 1, G6_SURF, 120);
  }
  bool prev = false; int lx = 0, ly = 0;
  for (const auto& p : series->points) {
    if (!p.has || !isfinite(p.v)) { prev = false; continue; }
    int cx = x + (int)((double)(p.t - series->from) / (series->to - series->from) * w);
    int cy = y + h - 1 - (int)((p.v - lo) / (hi - lo) * (h - 2));
    if (prev) g26Line(lx, ly, cx, cy, 3, color);
    prev = true; lx = cx; ly = cy;
  }
  g26Circle(lx, ly, 5, color);
}

static void drawEnergy() {
  bool fresh = g2Fresh() && D.homeFresh;
  s26Panel(96, 89, 740, 150);
  g26Icon(gh26icon::bolt_40, 148, 164, G6_YEL);
  g26Text("Consumo agora", 200, 106, F26_M22, G6_TEXT, 400);
  String w = s26Watts();
  int ww = g26Text(w, 200, 148, F26_B46, G6_YEL, 320);
  g26Text("W", 200 + ww + 12, 176, F26_B28, G6_YEL, 80);

  s26Panel(852, 89, 404, 150);
  g26Text("Hoje · parcial", 876, 105, F26_M22, G6_TEXT, 360);
  bool hasToday = g2Fresh() && D.energyTodayHasData && isfinite(D.energyToday);
  g26Text(hasToday ? num(D.energyToday, 2) + " kWh" : String("-- kWh"), 876, 145, F26_B30,
          hasToday ? G6_TEXT : G6_GRAY, 360);
  g26Text(hasToday && D.tarifa > 0 ? "R$ " + num(D.energyToday * D.tarifa, 2) : String("Tarifa não configurada"),
          876, 190, F26_R18, G6_DIM, 360);

  s26Panel(96, 255, 740, 401);
  g26Text("Histórico de consumo", 120, 271, F26_B28, G6_TEXT, 400);
  s26Pill(600, 266, 212, 36, "Dados reais do Pi", G6_SURF, G6_DIM);
  s26Spark(120, 330, 692, 250, &D.charts.energy, G6_LIME);
  g26Text(D.charts.energyComplete ? "Série completa" : "Série com lacunas", 120, 596, F26_R18, G6_DIM, 400);
  g26Text("Sem registro não vira zero na curva.", 120, 624, F26_R16, G6_GRAY, 600);

  s26Panel(852, 255, 404, 401);
  g26Text("Por equipamento", 876, 271, F26_B28, G6_TEXT, 360);
  s26Pill(876, 306, 356, 36, "Sem medição individual", G6_SURF, G6_DIM);
  g26Text("Tarifa", 876, 360, F26_M22, G6_TEXT, 360);
  s26Pill(876, 392, 356, 36, D.tarifa > 0 ? "R$ " + num(D.tarifa, 2) + " / kWh" : String("A configurar"), G6_SURF, G6_DIM);
  struct Dev { const char* name; String state; uint32_t dot; };
  Dev devs[4];
  devs[0] = {"PC", fresh ? (D.pcOnline ? String("Ligado") : D.pcWaking ? String("Ligando") : String("Desligado")) : String("Sem leitura"),
             fresh && D.pcOnline ? G6_LIME : G6_GRAY};
  devs[1] = {"TV", s26TvState(), fresh && D.tvConnected && D.tvPowerKnown && D.tvOn ? G6_LIME : G6_GRAY};
  for (int i = 0; i < 2; i++) {
    String id = i == 0 ? "ps5" : "xbox";
    const Console* con = nullptr;
    for (const auto& c : D.consoles) if (c.id == id) { con = &c; break; }
    bool ok = con && D.consoleApi && consoleFresh(*con);
    String st = ok ? consolePower(*con) : String("Desconhecido");
    uint32_t dot = ok && con->power == "on" ? G6_LIME : ok && con->power == "standby" ? G6_YEL : G6_GRAY;
    devs[2 + i] = {i == 0 ? "PS5" : "Xbox", st, dot};
  }
  for (int i = 0; i < 4; i++) {
    int y = 452 + i * 48;
    g26Circle(890, y + 12, 7, devs[i].dot);
    g26Text(devs[i].name, 916, y, F26_M18, G6_TEXT, 120);
    g26Text(devs[i].state, 1010, y, F26_M18, devs[i].dot == G6_GRAY ? G6_DIM : devs[i].dot, 200);
  }
}

// ---- Personalizado --------------------------------------------------------

static void drawCustomFallback() {
  bool fresh = g2Fresh();
  long now = nowPi();
  bool hasTime = now > 1700000000;
  time_t value = now; struct tm local = {}; localtime_r(&value, &local);
  const char* weekdays[] = {"domingo", "segunda-feira", "terça-feira", "quarta-feira", "quinta-feira", "sexta-feira", "sábado"};
  const char* months[] = {"janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro", "outubro", "novembro", "dezembro"};

  s26Panel(96, 89, 740, 250);
  g26Text(hasTime ? hhmm(now) : String("--:--"), 120, 104, F26_B46, G6_TEXT, 500);
  g26Text(hasTime ? String(weekdays[local.tm_wday]) + ", " + String(local.tm_mday) + " de " + months[local.tm_mon]
                  : String("Sincronizando o horário..."), 120, 186, F26_R28, G6_DIM, 660);
  for (int i = 0; i < 3; i++) {
    int y = 246 + i * 10;
    g26Line(120, y, 812, y + 4, 3, G6_CYAN, 60 - i * 15);
  }

  s26Panel(852, 89, 404, 118);
  g26Text("Clima da sala", 876, 103, F26_M18, G6_DIM, 360);
  bool weather = g2WeatherFresh();
  g26Text(weather ? num(D.wTemp, 1) + "°C" : String("--"), 876, 132, F26_B30, weather ? G6_YEL : G6_GRAY, 200);
  g26Text(weather ? D.wText : String("Clima indisponível"), 876, 174, F26_R16, G6_DIM, 360);

  s26Panel(852, 219, 404, 120);
  g26Text("Consumo agora", 876, 233, F26_M18, G6_DIM, 360);
  g26Text(s26Watts() + " W", 876, 262, F26_B30, G6_YEL, 300);

  s26Panel(96, 355, 360, 180);
  g26Icon(gh26icon::tv_34, 124, 386, G6_TEXT);
  g26Text("TV", 156, 368, F26_M22, G6_TEXT, 200);
  g26Text(s26TvState() + (D.tvApp.length() ? " · " + D.tvApp : ""), 124, 414, F26_R18,
          D.tvOn ? G6_LIME : G6_DIM, 310);
  s26Button(120, 456, 312, 60, "Assistir agora", G6_CYAN, G6_BG, g2Ready() && D.tvConnected, []() {
    if (sendCommand("/api/tv", "{\"action\":\"casa\"}")) toast("Abrindo a casa na TV...");
  });

  s26Panel(468, 355, 360, 180);
  g26Icon(gh26icon::monitor_34, 496, 386, G6_TEXT);
  g26Text("Mesa PC", 528, 368, F26_M22, G6_TEXT, 200);
  bool wsKnown = g2Fresh() && D.wsOk;
  g26Text(wsKnown ? String(constrain(D.wsBri, 0, 100)) + "%" : String("--"), 800, 368, F26_M22,
          wsKnown && D.wsOn ? G6_TEXT : G6_DIM, 60, top_right);
  s26Slider(496, 414, 300, wsKnown && D.wsOn ? constrain(D.wsBri, 0, 100) : 0, G6_CYAN, wsKnown, [](int v) {
    if (!g2Ready()) { toast("Controle indisponível."); return; }
    if (sendCommand("/api/lights", "{\"dev\":\"ws\",\"bri\":" + String(v) + ",\"on\":true}"))
      toast("Brilho " + String(v) + "%");
  });
  g26Text(wsKnown ? (D.wsOn ? "Acesa" : "Apagada") : "Sem leitura", 496, 470, F26_R18, G6_DIM, 300);

  s26Panel(840, 355, 416, 180);
  g26Text("Janelas", 864, 371, F26_M22, G6_TEXT, 300);
  int total = 0, known = 0, open = 0;
  if (fresh && D.homeFresh) for (const auto& d : D.doors) if (!d.gate) { total++; if (d.online) { known++; if (d.open) open++; } }
  g26Text(!total ? String("Sem janelas") : !known ? String("Sem leitura")
          : open ? String(open) + (open == 1 ? " aberta" : " abertas") : String(known) + " fechadas",
          864, 404, F26_B28, open ? G6_YEL : known ? G6_LIME : G6_GRAY, 368);
  for (int i = 0; i < 3; i++) {
    int x = 880 + i * 120;
    g26Icon(gh26icon::window_22, x + 40, 480, i < open ? G6_YEL : G6_DIM);
    g26Text(String(i + 1), x + 40, 508, F26_R16, G6_GRAY, 40, middle_center);
  }

  s26Panel(96, 551, 1160, 105);
  g26Text("Hoje", 120, 567, F26_M18, G6_DIM, 200);
  bool hasToday = g2Fresh() && D.energyTodayHasData && isfinite(D.energyToday);
  g26Text(hasToday ? num(D.energyToday, 2) + " kWh" + (D.tarifa > 0 ? " · R$ " + num(D.energyToday * D.tarifa, 2) : String(""))
                   : String("Sem registro"), 120, 596, F26_B28, hasToday ? G6_TEXT : G6_GRAY, 460);
  g6Sep(640, 566, 2, 76);
  g26Text("Escada", 680, 567, F26_M18, G6_DIM, 200);
  bool motion = g2Fresh() && D.homeFresh && D.hasMotion && D.motionOnline && D.lastSeen > 0;
  g26Text(motion ? ago(D.lastSeen) : String("Sem leitura"), 680, 596, F26_B28, motion ? G6_LIME : G6_GRAY, 460);
}


// ---- Personalizado: widgets do documento, editáveis na placa --------------
//
// A composição vem do Pi (display_scenes, grade 12×4). Sem widgets
// publicados (Pi antigo) vale a tela fixa anterior. Editar abre uma cópia
// local (PanelCustomEdit.h): nada é enviado sem Salvar, Cancelar descarta e
// conflito de revisão fecha a edição para recarregar. Só apresentação:
// nenhum widget comanda aparelho; portões nem são widget.

static panelcustom::State customEdit;

static const SceneItem* customSceneItem() {
  for (const auto& s : D.scenes) if (s.layout == "custom") return &s;
  return nullptr;
}

static String customWidgetValue(const String& kind) {
  const Temp *outside, *room;
  g2Sensors(outside, room);
  bool fresh = g2Fresh();
  if (kind == "clock") {
    long now = nowPi();
    return now > 1700000000 ? hhmm(now) : String("--:--");
  }
  if (kind == "weather")
    return g2WeatherFresh() ? num(D.wTemp, 1) + "°C · " + D.wText : String("Sem leitura");
  if (kind == "climate_indoor")
    return room ? num(room->temp, 1) + "°C · " + num(room->hum, 0) + "%" : String("Sem leitura");
  if (kind == "climate_outdoor")
    return outside ? num(outside->temp, 1) + "°C · " + num(outside->hum, 0) + "%" : String("Sem leitura");
  if (kind == "power_now") return s26Watts() + " W";
  if (kind == "energy_today")
    return fresh && D.energyTodayHasData && isfinite(D.energyToday)
               ? num(D.energyToday, 2) + " kWh" : String("Sem registro");
  if (kind == "windows") {
    int known = 0, open = 0;
    if (fresh && D.homeFresh)
      for (const auto& d : D.doors) if (!d.gate && d.online) { known++; if (d.open) open++; }
    return !known ? String("Sem leitura")
           : open ? String(open) + (open == 1 ? " aberta" : " abertas")
                  : String(known) + " fechadas";
  }
  if (kind == "motion")
    return fresh && D.homeFresh && D.hasMotion && D.motionOnline && D.lastSeen > 0
               ? ago(D.lastSeen) : String("Sem leitura");
  if (kind == "device_pc")
    return fresh ? (D.pcOnline ? String("Ligado") : D.pcWaking ? String("Ligando...") : String("Sem conexão"))
                 : String("Sem leitura");
  if (kind == "device_tv") return s26TvState();
  if (kind == "device_ps5" || kind == "device_xbox") {
    String id = kind == "device_ps5" ? "ps5" : "xbox";
    for (const auto& c : D.consoles)
      if (c.id == id) return D.consoleApi && consoleFresh(c) ? consolePower(c) : String("Sem leitura");
    return "Sem leitura";
  }
  if (kind == "light_desk" || kind == "light_consoles" || kind == "light_ceiling") {
    bool configured = kind == "light_ceiling" ? D.ceilingConfigured : true;
    bool ok = kind == "light_desk" ? D.wsOk : kind == "light_consoles" ? D.cobOk : D.ceilingOk;
    bool on = kind == "light_desk" ? D.wsOn : kind == "light_consoles" ? D.cobOn : D.ceilingOn;
    int bri = kind == "light_desk" ? D.wsBri : kind == "light_consoles" ? D.cobBri : D.ceilingBri;
    if (!configured) return "Indisponível";
    return fresh && ok ? (on ? String(constrain(bri, 0, 100)) + "% · Acesa" : String("Apagada"))
                       : String("Sem leitura");
  }
  if (kind == "room_spatial") return "Sala de jogos";
  if (kind == "camera_preview")
    return D.cameraConfigured && !D.cameraChannels.empty() ? String("Toque em Câmeras no menu")
                                                           : String("Sem DVR configurado");
  return "--";
}

// Grade 12×4 na área de conteúdo (96,89)–(1256,656).
static void customCellRect(int col, int row, int w, int h, int& x, int& y, int& cw, int& ch) {
  x = 96 + col * 1160 / panelcustom::COLS;
  y = 89 + row * 567 / panelcustom::ROWS;
  cw = (col + w) * 1160 / panelcustom::COLS - col * 1160 / panelcustom::COLS;
  ch = (row + h) * 567 / panelcustom::ROWS - row * 567 / panelcustom::ROWS;
}

static void drawCustomWidgets(const SceneItem& scene) {
  for (const auto& w : scene.widgets) {
    int x, y, cw, ch;
    customCellRect(w.col, w.row, w.w, w.h, x, y, cw, ch);
    s26Panel(x + 6, y + 6, cw - 12, ch - 12);
    g26Text(panelcustom::kindLabel(w.kind.c_str()), x + 24, y + 22, F26_M18, G6_DIM, cw - 48);
    g26Text(customWidgetValue(w.kind), x + 24, y + 58, cw >= 300 ? F26_B30 : F26_B28, G6_TEXT, cw - 48);
  }
  // Entrada explícita da edição, longe dos controles dos widgets.
  s26Button(1096, 97, 152, 44, "Editar", G6_SURF, G6_TEXT, g2Ready(), []() {
    const SceneItem* item = customSceneItem();
    if (!item || item->widgets.empty()) { toast("O Pi não publicou os widgets."); return; }
    panelcustom::Box boxes[panelcustom::MAX_WIDGETS];
    int count = 0;
    for (const auto& w : item->widgets) {
      if (count >= panelcustom::MAX_WIDGETS) break;
      panelcustom::Box& b = boxes[count++];
      snprintf(b.id, sizeof(b.id), "%s", w.id.c_str());
      snprintf(b.kind, sizeof(b.kind), "%s", w.kind.c_str());
      b.col = w.col; b.row = w.row; b.w = w.w; b.h = w.h;
    }
    if (panelcustom::begin(customEdit, item->id.c_str(), D.scenesRev, boxes, count)) dirty = true;
    else toast("Composição inválida no Pi. Nada foi alterado.");
  });
}

static void drawCustomEditor() {
  using namespace panelcustom;
  // Grade reduzida no topo; controles embaixo, sem rodapé de cenas.
  const int gx = 96, gy = 89, gw = 1160, gh = 400;
  for (int c = 0; c <= COLS; c++) g26Line(gx + c * gw / COLS, gy, gx + c * gw / COLS, gy + gh, 1, G6_SURF, 140);
  for (int r = 0; r <= ROWS; r++) g26Line(gx, gy + r * gh / ROWS, gx + gw, gy + r * gh / ROWS, 1, G6_SURF, 140);
  for (int i = 0; i < customEdit.count; i++) {
    const Box& b = customEdit.boxes[i];
    int x = gx + b.col * gw / COLS, y = gy + b.row * gh / ROWS;
    int cw = (b.col + b.w) * gw / COLS - b.col * gw / COLS;
    int ch = (b.row + b.h) * gh / ROWS - b.row * gh / ROWS;
    bool sel = i == customEdit.selected;
    g26Round(x + 5, y + 5, cw - 10, ch - 10, 10, sel ? 0x2A2E14u : 0x1E2022u);
    g26Stroke(x + 5, y + 5, cw - 10, ch - 10, 10, sel ? 3 : 1, sel ? G6_LIME : G6_SURF);
    g26Text(kindLabel(b.kind), x + cw / 2, y + ch / 2 - 14, F26_B22, sel ? G6_LIME : G6_TEXT, cw - 24, middle_center);
    g26Text(String(b.w) + "×" + String(b.h), x + cw / 2, y + ch / 2 + 16, F26_R16, G6_DIM, cw - 24, middle_center);
    addButton(x + 5, y + 5, cw - 10, ch - 10, [i]() { select(customEdit, i); dirty = true; });
  }

  const Box* sel = customEdit.selected >= 0 ? &customEdit.boxes[customEdit.selected] : nullptr;
  g26Text(sel ? String("Selecionado: ") + kindLabel(sel->kind) : String("Toque num widget"),
          96, 502, F26_M22, G6_TEXT, 560);
  g26Text(customEdit.changed ? "Alterações não salvas" : "Sem alterações", 1256, 502, F26_R18,
          customEdit.changed ? G6_YEL : G6_DIM, 400, top_right);

  auto act = [](bool ok, const char* recusado) {
    if (ok) dirty = true;
    else toast(recusado);
  };
  // Linha 1: mover, trocar tipo, adicionar/remover.
  s26Button(96, 536, 84, 52, "Esq.", G6_SURF, G6_TEXT, true, [act]() { act(moveSelected(customEdit, -1, 0), "Sem espaço para mover."); });
  s26Button(188, 536, 84, 52, "Dir.", G6_SURF, G6_TEXT, true, [act]() { act(moveSelected(customEdit, 1, 0), "Sem espaço para mover."); });
  s26Button(280, 536, 84, 52, "Cima", G6_SURF, G6_TEXT, true, [act]() { act(moveSelected(customEdit, 0, -1), "Sem espaço para mover."); });
  s26Button(372, 536, 84, 52, "Baixo", G6_SURF, G6_TEXT, true, [act]() { act(moveSelected(customEdit, 0, 1), "Sem espaço para mover."); });
  s26Button(472, 536, 150, 52, "< Tipo", G6_SURF, G6_TEXT, true, [act]() { act(cycleKind(customEdit, -1), "Selecione um widget."); });
  s26Button(630, 536, 150, 52, "Tipo >", G6_SURF, G6_TEXT, true, [act]() { act(cycleKind(customEdit, 1), "Selecione um widget."); });
  s26Button(796, 536, 210, 52, "Adicionar", G6_SURF, G6_TEXT, true, [act]() { act(addWidget(customEdit), "Sem espaço livre na grade."); });
  s26Button(1014, 536, 242, 52, "Remover", G6_SURF, G6_TEXT, true, [act]() { act(removeSelected(customEdit), "A cena precisa de ao menos um widget."); });
  // Linha 2: tamanho, cancelar e salvar (só Salvar fala com o Pi).
  s26Button(96, 600, 150, 56, "Largura -", G6_SURF, G6_TEXT, true, [act]() { act(resizeSelected(customEdit, -1, 0), "Não dá para encolher."); });
  s26Button(254, 600, 150, 56, "Largura +", G6_SURF, G6_TEXT, true, [act]() { act(resizeSelected(customEdit, 1, 0), "Sem espaço para crescer."); });
  s26Button(412, 600, 150, 56, "Altura -", G6_SURF, G6_TEXT, true, [act]() { act(resizeSelected(customEdit, 0, -1), "Não dá para encolher."); });
  s26Button(570, 600, 150, 56, "Altura +", G6_SURF, G6_TEXT, true, [act]() { act(resizeSelected(customEdit, 0, 1), "Sem espaço para crescer."); });
  s26Button(736, 600, 240, 56, "Cancelar", G6_SURF, G6_TEXT, true, []() {
    cancel(customEdit);
    dirty = true;
    toast("Edição descartada.");
  });
  s26Button(992, 600, 264, 56, "Salvar", G6_LIME, G6_BG, customEdit.changed, []() {
    if (!g2Ready()) { toast("Aguarde a atualização do Pi."); return; }
    char body[2048];
    int n = buildSaveBody(customEdit, body, (int)sizeof(body));
    if (n < 0) { toast("Composição inválida. Nada foi enviado."); return; }
    if (sendCommand("/api/display/scenes/widgets", String(body))) toast("Salvando widgets...");
  });
}

static void drawCustom() {
  if (customEdit.active) { drawCustomEditor(); return; }
  const SceneItem* scene = customSceneItem();
  if (scene && !scene->widgets.empty()) drawCustomWidgets(*scene);
  else drawCustomFallback();
}

// ---- Gerenciador de cenas -------------------------------------------------

static String sceneLayoutOf(const String& id) {
  for (const auto& s : D.scenes) if (s.id == id) return s.layout;
  return "";
}
static String sceneLayoutNow() {
  if (!D.scenesOk) return "spatial";
  String layout = sceneLayoutOf(D.sceneCurrent);
  return layout.length() ? layout : "spatial";
}
static String sceneTitleFor(const String& layout) {
  if (layout == "command_deck") return "Command Deck";
  if (layout == "gaming") return "Gaming";
  if (layout == "cinema") return "Cinema";
  if (layout == "security") return "Segurança";
  if (layout == "energy") return "Energia";
  if (layout == "custom") return "Minha cena";
  return "Sala de jogos";
}
static void sceneSelect(const String& id) {
  if (!g2Ready()) { toast("Aguarde a atualização do Pi."); return; }
  if (sendCommand("/api/display/select", "{\"target\":\"guition\",\"scene\":" + jsonStr(id) + "}")) {
    scenePicker = false;
    dirty = true;
    toast("Cena " + id);
  }
}
static const gh26icon::Icon& sceneIcon(const String& layout) {
  if (layout == "spatial") return gh26icon::layers_34;
  if (layout == "command_deck") return gh26icon::gamepad_34;
  if (layout == "ambient") return gh26icon::moon_34;
  if (layout == "gaming") return gh26icon::gamepad_34;
  if (layout == "cinema") return gh26icon::clapper_34;
  if (layout == "security") return gh26icon::camera_34;
  if (layout == "energy") return gh26icon::chart_34;
  return gh26icon::gear_34;
}
static String sceneDesc(const String& layout) {
  if (layout == "spatial") return "Ambiente imersivo com a sala e o status do sistema.";
  if (layout == "command_deck") return "Central de controle com atalhos e informações principais.";
  if (layout == "ambient") return "Exibição decorativa e informativa de baixa intervenção.";
  if (layout == "gaming") return "Foco em jogos, desempenho e recursos em tempo real.";
  if (layout == "cinema") return "Experiência de filmes e séries com visual cinematográfico.";
  if (layout == "security") return "Monitoramento e status de segurança do ambiente.";
  if (layout == "energy") return "Exibe consumo, economia e status de energia.";
  return "Cena criada por você, com exibição e comportamento próprios.";
}

static void drawScenePicker() {
  s26Panel(96, 89, 700, 566);
  g26Text("Cenas disponíveis (" + String((int)D.scenes.size()) + ")", 120, 105, F26_B28, G6_TEXT, 400);
  if (!D.scenesOk || D.scenes.empty()) {
    g26Text("O Pi ainda não publicou as cenas.", 120, 200, F26_R18, G6_GRAY, 600);
    g26Text("Confira /api/display/scenes no Pi.", 120, 232, F26_R16, G6_GRAY, 600);
    return;
  }
  for (size_t i = 0; i < D.scenes.size() && i < 8; i++) {
    const SceneItem& s = D.scenes[i];
    int y = 148 + (int)i * 62;
    bool on = s.id == D.sceneCurrent;
    g26Round(120, y, 652, 54, 8, on ? 0x2A2E14u : 0x1E2022u);
    if (on) g26Stroke(120, y, 652, 54, 8, 2, G6_LIME);
    g26Icon(sceneIcon(s.layout), 152, y + 27, s.enabled ? (on ? G6_LIME : G6_TEXT) : G6_GRAY);
    g26Text(s.name, 184, y + 8, F26_M22, s.enabled ? G6_TEXT : G6_GRAY, 420);
    g26Text(sceneDesc(s.layout), 184, y + 32, F26_R16, G6_DIM, 520);
    g26Text(on ? "Em exibição" : s.enabled ? "Toque para exibir" : "Desabilitada", 752, y + 19, F26_R16,
            on ? G6_LIME : G6_GRAY, 160, top_right);
    if (s.enabled) { String id = s.id; addButton(120, y, 652, 54, [id]() { sceneSelect(id); }); }
  }

  s26Panel(812, 89, 444, 566);
  g26Text("Configurar cena", 836, 105, F26_B28, G6_TEXT, 400);
  String cur = D.sceneCurrent;
  String layout = sceneLayoutOf(cur);
  g26Text(panelsceneevent::modeLabel(D.sceneMode.c_str(), D.sceneSource.c_str(),
                                     D.sceneEvent.c_str()),
          836, 145, F26_R18, D.sceneMode == "manual" ? G6_YEL : G6_LIME, 400);
  struct Field { const char* label; String value; };
  Field fields[5] = {
    {"Exibição", layout.length() ? layout : String("--")},
    {"Padrão", D.sceneDefault.length() ? D.sceneDefault : String("--")},
    {"Revisão", String((unsigned long)D.scenesRev)},
    {"Alvo", String("Guition · ESP32-P4")},
    {"Cenas", String((int)D.scenes.size()) + " publicadas"},
  };
  for (int i = 0; i < 5; i++) {
    int y = 190 + i * 62;
    g26Text(fields[i].label, 836, y, F26_M18, G6_DIM, 200);
    g26Round(836, y + 24, 396, 34, 6, 0x1E2022u);
    g26Text(fields[i].value, 850, y + 30, F26_R18, G6_TEXT, 370);
  }
  s26Button(836, 486, 396, 42, "Testar na Guition", G6_SURF, G6_TEXT, D.scenesOk && cur.length(), [cur]() {
    sceneSelect(cur);
  });
  // Voltar ao automático libera os gatilhos de evento; selecionar a padrão
  // manualmente travaria o modo manual e o evento nunca trocaria a cena.
  s26Button(836, 534, 396, 42, "Voltar ao automático", G6_SURF, G6_TEXT,
            D.scenesOk && D.sceneMode == "manual", []() {
    if (!g2Ready()) { toast("Aguarde a atualização do Pi."); return; }
    if (sendCommand("/api/display/mode", "{\"target\":\"guition\",\"mode\":\"auto\"}")) {
      scenePicker = false;
      dirty = true;
      toast("Modo automático");
    }
  });
  s26Button(836, 582, 396, 42, "Fechar", G6_SURF, G6_TEXT, true, []() { scenePicker = false; dirty = true; });
  g26Text("A cena muda só a tela.", 836, 632, F26_R16, G6_GRAY, 396);
}

// ---- Despacho -------------------------------------------------------------

static void drawSceneLayout() {
  String layout = sceneLayoutNow();
  if (layout == "command_deck") drawCommandDeck();
  else if (layout == "gaming") drawGaming();
  else if (layout == "cinema") drawCinema();
  else if (layout == "security") drawSecurity();
  else if (layout == "energy") drawEnergy();
  else if (layout == "custom") drawCustom();
  else drawHome26();
}
