#pragma once
// GameHub Guition 2.6 — cenas de exibição (Spatial, Command Deck, Ambient,
// Gaming, Cinema, Security, Energy, Personalizado).
// Incluído em Painel.ino depois de PanelHomeV2.h: reutiliza canvas, PanelData,
// navegação, callbacks e comandos existentes. Escolher cena só troca a
// apresentação: não aciona luz, TV, PC nem console.
// SPDX-License-Identifier: GPL-3.0-or-later

static String sceneLayoutOf(const String& id) {
  for (const auto& s : D.scenes) if (s.id == id) return s.layout;
  return "";
}
// Layout efetivo: o que o Pi publicou em display_scenes.current.
static String sceneLayoutNow() {
  if (!D.scenesOk) return "spatial";
  String layout = sceneLayoutOf(D.sceneCurrent);
  return layout.length() ? layout : "spatial";
}
static void sceneSelect(const String& id) {
  if (!g2Ready()) { toast("Aguarde a atualização do Pi."); return; }
  if (sendCommand("/api/display/select", "{\"target\":\"guition\",\"scene\":" + jsonStr(id) + "}")) {
    scenePicker = false;
    toast("Cena " + id);
  }
}

// Seletor: uma grade com as cenas publicadas pelo Pi. Só lista o que existe.
static void drawScenePicker() {
  cv->fillScreen(G2_BG);
  g2TextBg = g2C565(G2_BG);
  g2Text("Cenas de exibição", 24, 26, 23, G2_TEXT, 600, top_left, true);
  g2Text(D.scenesOk ? (D.sceneMode == "manual" ? "Seleção manual" : "Automático") : "Sem leitura do Pi",
         24, 58, 18, D.scenesOk ? G2_DIM : G2_SOFT, 400);
  addButton(W - 190, 20, 166, 56, []() { scenePicker = false; dirty = true; });
  cv->fillRoundRect(W - 190, 20, 166, 56, 14, G2_PILL);
  g2TextBg = g2C565(G2_PILL);
  g2Text("Fechar", W - 107, 48, 19, G2_TEXT, 140, middle_center, true);
  g2TextBg = g2C565(G2_BG);

  if (!D.scenesOk || D.scenes.empty()) {
    g2Text("O Pi ainda não publicou as cenas.", W / 2, H / 2, 19, G2_SOFT, W - 120, middle_center);
    return;
  }
  const int cols = 4, tw = 296, th = 150, gap = 16, x0 = 24, y0 = 110;
  for (size_t i = 0; i < D.scenes.size() && i < 8; i++) {
    const SceneItem& s = D.scenes[i];
    int x = x0 + (int)(i % cols) * (tw + gap), y = y0 + (int)(i / cols) * (th + gap);
    bool on = s.id == D.sceneCurrent;
    g2Tile(x, y, tw, th, on ? 0x203044u : G2_TILE);
    cv->fillRoundRect(x + 20, y + 20, 44, 44, 11, g2Tint(on ? G2_BLUE : G2_SOFT, 46));
    g2Icon(G2_MONITOR, x + 42, y + 42, on ? G2_BLUE : G2_SOFT, 0.75f);
    g2Text(s.name, x + 78, y + 26, 19, s.enabled ? G2_TEXT : G2_SOFT, tw - 96, top_left, true);
    g2Text(s.layout, x + 78, y + 54, 18, G2_DIM, tw - 96);
    g2Text(on ? "Em exibição" : (s.enabled ? "Toque para exibir" : "Desabilitada"),
           x + 20, y + 92, 18, on ? G2_GREEN : G2_SOFT, tw - 40, top_left, true);
    if (s.enabled) { String id = s.id; addButton(x, y, tw, th, [id]() { sceneSelect(id); }); }
  }
  g2Text("A cena muda só a tela. Luzes, TV e consoles ficam como estão.", 24, H - 40, 18, G2_SOFT, W - 48);
}

// Command Deck: sem planta, cartões grandes para toque.
static void drawCommandDeck() {
  g2TextBg = g2C565(G2_BG);
  g2Text("Command Deck", 24, 92, 23, G2_TEXT, 400, top_left, true);
  g2Text("Toque nos cartões · sem planta", 24, 124, 18, G2_DIM, 500);
  const int cw = 296, ch = 196, gap = 16, x0 = 24, y0 = 158;
  auto card = [&](int i, const String& title, const String& value, const String& sub,
                  uint32_t accent, G2Icon icon) {
    int x = x0 + (i % 4) * (cw + gap), y = y0 + (i / 4) * (ch + gap);
    g2Panel(x, y, cw, ch);
    cv->fillCircle(x + 40, y + 40, 24, g2Tint(accent, 46));
    g2Icon(icon, x + 40, y + 40, accent, 1.1f);
    g2Text(title, x + 76, y + 28, 19, G2_DIM, cw - 96, top_left, true);
    g2Text(value, x + 20, y + 82, 23, G2_TEXT, cw - 40, top_left, true);
    g2Text(sub, x + 20, y + 124, 18, G2_SOFT, cw - 40);
  };
  bool fresh = g2Fresh();
  String pc = fresh ? (D.pcOnline ? String("Ligado") : D.pcWaking ? String("Ligando...") : String("Sem conexão")) : String("Sem leitura");
  card(0, "PC", pc, fresh && D.pcMetricsFresh ? "CPU " + metric(D.cpuTemp, "°", true) : String("Sem telemetria"),
       G2_BLUE, G2_MONITOR);
  String tv = !fresh || !D.tvConnected || !D.tvPowerKnown ? "Sem leitura" : D.tvOn ? "Ligada" : "Desligada";
  card(1, "TV", tv, g2TvSource(), G2_BLUE, G2_TV);
  for (int i = 0; i < 2; i++) {
    String id = i == 0 ? "ps5" : "xbox";
    const Console* con = nullptr;
    for (const auto& c : D.consoles) if (c.id == id) { con = &c; break; }
    bool ok = con && D.consoleApi && consoleFresh(*con);
    String st = ok ? consolePower(*con) : String("Sem leitura");
    if (st == "Estado desconhecido") st = "Desconhecido";
    card(2 + i, i == 0 ? "PS5" : "Xbox", st, ok ? String("Pronto") : String("Sem leitura"),
         ok && con->power == "on" ? G2_GREEN : G2_DIM, i == 0 ? G2_PS5 : G2_XBOX);
  }
  struct LightRow { const char* name; const char* dev; bool configured, ok, on; int bri; uint32_t accent; };
  const LightRow rows[3] = {
    {"Consoles", "cob", true, D.cobOk, D.cobOn, D.cobBri, G2_AMBER},
    {"Mesa PC", "ws", true, D.wsOk, D.wsOn, D.wsBri, G2_VIOLET},
    {"LED teto", "ceiling", D.ceilingConfigured, D.ceilingOk, D.ceilingOn, D.ceilingBri, G2_AMBER},
  };
  for (int i = 0; i < 3; i++) {
    const LightRow& r = rows[i];
    int x = x0 + i * (cw + gap), y = y0 + 2 * (ch + gap);
    g2Panel(x, y, cw, ch);
    bool known = g2Fresh() && r.configured && r.ok;
    bool active = known && r.on;
    g2Text(r.name, x + 20, y + 18, 19, G2_TEXT, cw - 40, top_left, true);
    g2Text(!r.configured ? "Indisponível" : !known ? "Sem leitura" : active ? String(constrain(r.bri, 0, 100)) + "% · Acesa" : String("0% · Apagada"),
           x + 20, y + 48, 18, active ? G2_GREEN : G2_DIM, cw - 40);
    String dev = r.dev;
    g2Slider(x + 20, y + 86, cw - 40, 56, active ? constrain(r.bri, 0, 100) : 0, r.accent, [dev](int v) {
      if (!g2Ready()) { toast("Controle indisponível."); return; }
      if (sendCommand("/api/lights", "{\"dev\":" + jsonStr(dev) + ",\"bri\":" + String(v) + ",\"on\":true}"))
        toast("Brilho " + String(v) + "%");
    });
    bool on = r.on;
    addButton(x + 20, y + 150, cw - 40, 34, [dev, known, on]() {
      if (!known || !g2Ready()) { toast("Controle indisponível."); return; }
      sendCommand("/api/lights", "{\"dev\":" + jsonStr(dev) + ",\"on\":" + String(on ? "false" : "true") + "}");
    });
    g2Text(active ? "Toque para apagar" : "Toque para acender", x + 20, y + 158, 18, G2_SOFT, cw - 40);
  }
}

// Gaming: CPU/GPU em destaque. Temperatura é leitura, sem alça de slider.
static void drawGaming() {
  g2TextBg = g2C565(G2_BG);
  g2Text("Gaming", 24, 92, 23, G2_TEXT, 400, top_left, true);
  bool fresh = g2Fresh();
  bool metrics = fresh && D.pcOnline && D.pcMetricsFresh && D.pcMetricsAt > 0 &&
                 nowPi() - D.pcMetricsAt <= 30 && nowPi() >= D.pcMetricsAt;
  auto gauge = [&](int x, int y, int w, int h, const String& label, float value, const String& unit,
                   uint32_t accent) {
    g2Panel(x, y, w, h);
    g2Text(label, x + 20, y + 18, 19, G2_DIM, w - 40, top_left, true);
    bool ok = metrics && isfinite(value);
    if (ok) { int nw = g2Number(num(value, 0), x + 20, y + 56, 45, accent, 150); g2Text(unit, x + 26 + nw, y + 76, 23, accent, 60, top_left, true); }
    else g2Text("--", x + 20, y + 56, 45, G2_SOFT, 150, top_left, true);
    // Barra proporcional: só desenho, sem toque.
    int barY = y + h - 34, barW = w - 40;
    cv->fillRoundRect(x + 20, barY, barW, 12, 6, 0x393B3Eu);
    if (ok) {
      float pct = constrain(value, 0.0f, 100.0f) / 100.0f;
      int fw = (int)(barW * pct);
      if (fw > 0) cv->fillRoundRect(x + 20, barY, fw, 12, 6, accent);
    }
    g2Text(ok ? "leitura" : "sem fonte", x + 20, barY + 20, 18, G2_SOFT, w - 40);
  };
  gauge(24, 140, 296, 200, "CPU", D.cpuTemp, "°C", G2_AMBER);
  gauge(336, 140, 296, 200, "GPU", D.gpuTemp, "°C", G2_VIOLET);
  gauge(648, 140, 296, 200, "CPU uso", D.cpuLoad, "%", G2_BLUE);
  gauge(960, 140, 296, 200, "RAM", D.ramLoad, "%", G2_CYAN);

  g2Panel(24, 356, 604, 200);
  g2Text("PC", 44, 376, 19, G2_DIM, 300, top_left, true);
  g2Text(fresh ? (D.pcOnline ? String("Ligado") : D.pcWaking ? String("Ligando...") : String("Sem conexão")) : String("Sem leitura"),
         44, 404, 23, fresh && D.pcOnline ? G2_GREEN : G2_DIM, 400, top_left, true);
  g2Text(D.cpuName.length() ? D.cpuName : String("CPU não informada"), 44, 444, 18, G2_SOFT, 560);
  g2Text(D.gpuName.length() ? D.gpuName : String("GPU não informada"), 44, 472, 18, G2_SOFT, 560);
  g2Text(metrics ? "Amostra " + ago(D.pcMetricsAt) : String("Sem telemetria do PC"), 44, 508, 18, G2_SOFT, 560);

  g2Panel(648, 356, 608, 200);
  g2Text("Iluminação", 668, 376, 19, G2_DIM, 300, top_left, true);
  struct Row { const char* name; const char* dev; bool configured, ok, on; int bri; uint32_t accent; };
  const Row rows[3] = {
    {"Consoles", "cob", true, D.cobOk, D.cobOn, D.cobBri, G2_AMBER},
    {"Mesa PC", "ws", true, D.wsOk, D.wsOn, D.wsBri, G2_VIOLET},
    {"LED teto", "ceiling", D.ceilingConfigured, D.ceilingOk, D.ceilingOn, D.ceilingBri, G2_AMBER},
  };
  for (int i = 0; i < 3; i++) {
    const Row& r = rows[i];
    int y = 404 + i * 50;
    bool known = g2Fresh() && r.configured && r.ok;
    bool active = known && r.on;
    g2Text(r.name, 668, y, 18, G2_TEXT, 120, top_left, true);
    String dev = r.dev;
    g2Slider(800, y - 8, 300, 40, active ? constrain(r.bri, 0, 100) : 0, r.accent, [dev](int v) {
      if (!g2Ready()) { toast("Controle indisponível."); return; }
      if (sendCommand("/api/lights", "{\"dev\":" + jsonStr(dev) + ",\"bri\":" + String(v) + ",\"on\":true}"))
        toast("Brilho " + String(v) + "%");
    });
    g2Text(!r.configured ? "—" : !known ? "?" : String(constrain(r.bri, 0, 100)) + "%", 1120, y, 18,
           active ? G2_GREEN : G2_SOFT, 60, top_left, true);
  }
  g2Text("Temperaturas são somente leitura.", 24, H - 44, 18, G2_SOFT, W - 48);
}

// Cinema: TV com alvos amplos. Só habilita o que a integração permite.
static void drawCinema() {
  g2TextBg = g2C565(G2_BG);
  g2Text("Cinema", 24, 92, 23, G2_TEXT, 400, top_left, true);
  bool fresh = g2Fresh();
  bool known = fresh && D.tvConnected && D.tvPowerKnown;
  bool on = known && D.tvOn;
  g2Panel(24, 140, 604, 300);
  g2Text("TV do quarto", 44, 160, 19, G2_DIM, 300, top_left, true);
  g2Text(!fresh || !D.tvConnected ? "Sem leitura" : !D.tvPowerKnown ? "Estado desconhecido" : on ? "Ligada" : "Desligada",
         44, 190, 23, on ? G2_GREEN : G2_DIM, 400, top_left, true);
  g2Text(g2TvSource(), 44, 232, 18, G2_SOFT, 560);
  g2Text(D.tvModel.length() ? D.tvModel : String("Modelo não informado"), 44, 260, 18, G2_SOFT, 560);
  bool canOn = g2Ready() && known && !on, canOff = g2Ready() && known && on;
  auto bigButton = [&](int x, int y, int w, int h, const String& label, bool enabled, uint32_t fill,
                       uint32_t fg, std::function<void()> fn) {
    cv->fillRoundRect(x, y, w, h, 17, enabled ? fill : G2_TILE);
    g2TextBg = g2C565(enabled ? fill : G2_TILE);
    g2Text(label, x + w / 2, y + h / 2, 19, enabled ? fg : G2_SOFT, w - 24, middle_center, true);
    g2TextBg = g2C565(G2_SURFACE);
    if (enabled) addButton(x, y, w, h, fn);
  };
  bigButton(44, 300, 272, 60, "Ligar", canOn, 0x29463Du, 0x8DDD9Fu, []() {
    if (sendCommand("/api/tv", "{\"action\":\"on\"}")) toast("Ligando a TV...");
  });
  bigButton(336, 300, 272, 60, "Desligar", canOff, 0x462B33u, 0xFF929Fu, []() {
    if (sendCommand("/api/tv", "{\"action\":\"off\"}")) toast("Desligando a TV...");
  });
  bigButton(44, 372, 272, 52, "Mudo", g2Ready() && known, G2_PILL, G2_TEXT, []() {
    if (sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"mute\"}")) toast("Mudo");
  });
  bigButton(336, 372, 272, 52, "Home", g2Ready() && known, G2_PILL, G2_TEXT, []() {
    if (sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"home\"}")) toast("Home");
  });

  g2Panel(648, 140, 608, 300);
  g2Text("Volume", 668, 160, 19, G2_DIM, 300, top_left, true);
  g2Text(known && D.tvVolMax > 0 ? String(D.tvVol) + " / " + String(D.tvVolMax) : String("--"),
         668, 190, 45, known ? G2_TEXT : G2_SOFT, 300, top_left, true);
  g2Text(known && D.tvMuted ? "Mudo ativo" : "Som normal", 668, 250, 18, D.tvMuted ? G2_AMBER : G2_SOFT, 300);
  bigButton(668, 300, 130, 60, "−", g2Ready() && known, G2_PILL, G2_TEXT, []() {
    if (sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"vol_down\"}")) toast("Volume −");
  });
  bigButton(810, 300, 130, 60, "+", g2Ready() && known, G2_PILL, G2_TEXT, []() {
    if (sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"vol_up\"}")) toast("Volume +");
  });
  bigButton(952, 300, 284, 60, "Play/Pause", g2Ready() && known, G2_PILL, G2_TEXT, []() {
    if (sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"play\"}")) toast("Play/Pause");
  });
  g2Text(D.tvApp.length() ? "App: " + D.tvApp : String("Aplicativo não informado"), 668, 380, 18, G2_SOFT, 560);

  g2Panel(24, 460, 1232, 96);
  g2Text("Iluminação da cena Filme", 44, 480, 19, G2_DIM, 400, top_left, true);
  g2Text("A cena física só muda pelo atalho Filme, não por abrir esta tela.", 44, 512, 18, G2_SOFT, 1180);
}

// Security: janelas, movimento e câmeras. Sem comando físico e sem feed falso.
static void drawSecurity() {
  g2TextBg = g2C565(G2_BG);
  g2Text("Security", 24, 92, 23, G2_TEXT, 400, top_left, true);
  bool fresh = g2Fresh() && D.homeFresh;
  g2Panel(24, 140, 604, 240);
  g2Text("Janelas", 44, 160, 19, G2_DIM, 300, top_left, true);
  std::vector<const Door*> list;
  for (const auto& d : D.doors) if (!d.gate) list.push_back(&d);
  std::sort(list.begin(), list.end(), [](const Door* a, const Door* b) { return a->name < b->name; });
  if (list.empty()) g2Text("Nenhuma janela cadastrada", 44, 210, 18, G2_SOFT, 560);
  for (size_t i = 0; i < list.size() && i < 3; i++) {
    const Door* d = list[i];
    int y = 200 + (int)i * 56;
    bool ok = fresh && d->online;
    cv->fillCircle(52, y + 16, 6, !ok ? G2_SOFT : d->open ? G2_AMBER : G2_GREEN);
    g2Text(d->name, 72, y, 19, G2_TEXT, 300, top_left, true);
    g2Text(ok ? (d->open ? "Aberta" : "Fechada") : String("Sem leitura"), 72, y + 26, 18,
           ok ? (d->open ? G2_AMBER : G2_GREEN) : G2_SOFT, 300);
  }
  g2Text("Sensor não abre nem fecha janela.", 44, 356, 18, G2_SOFT, 560);

  g2Panel(648, 140, 608, 240);
  g2Text("Movimento", 668, 160, 19, G2_DIM, 300, top_left, true);
  bool motion = fresh && D.hasMotion && D.motionOnline && D.lastSeen > 0;
  g2Text(D.motionName.length() ? D.motionName : String("Sem sensor"), 668, 196, 23, G2_TEXT, 560, top_left, true);
  g2Text(motion ? "Último: " + ago(D.lastSeen) : String("Sem leitura"), 668, 236, 19,
         motion ? G2_CYAN : G2_SOFT, 560, top_left, true);
  g2Text(D.motionToday.empty() ? String("Sem histórico hoje") : String((int)D.motionToday.size()) + " eventos hoje",
         668, 268, 18, G2_SOFT, 560);
  g2Text("Histórico só aparece quando o Pi registra.", 668, 356, 18, G2_SOFT, 560);

  g2Panel(24, 400, 1232, 156);
  g2Text("Câmeras", 44, 420, 19, G2_DIM, 300, top_left, true);
  if (!D.cameraConfigured || D.cameraChannels.empty()) {
    g2Text("Sem acesso ao DVR configurado.", 44, 456, 19, G2_SOFT, 800);
    g2Text("Cadastre na aba Câmeras do site GameHub.", 44, 488, 18, G2_SOFT, 800);
  } else {
    g2Text(String((int)D.cameraChannels.size()) + " canais publicados pelo Pi", 44, 456, 19, G2_TEXT, 800);
    g2Text("O quadro 2 × 2 fica na aba Câmeras.", 44, 488, 18, G2_SOFT, 800);
    addButton(1000, 440, 236, 76, []() { g2Go(T_CAMERAS); });
    cv->fillRoundRect(1000, 440, 236, 76, 17, 0x1F3350u);
    g2TextBg = g2C565(0x1F3350u);
    g2Text("Abrir câmeras", 1118, 478, 19, G2_TEXT, 210, middle_center, true);
    g2TextBg = g2C565(G2_SURFACE);
  }
}

// Energy: potência agora, energia do dia e custo. Lacuna não vira curva.
static void drawEnergy() {
  g2TextBg = g2C565(G2_BG);
  g2Text("Energy", 24, 92, 23, G2_TEXT, 400, top_left, true);
  bool fresh = g2Fresh() && D.homeFresh;
  float watts = 0; int valid = 0;
  if (fresh) for (const auto& p : D.plugs) if (p.online && isfinite(p.w) && p.w >= 0) { watts += p.w; valid++; }
  bool partial = valid > 0 && (size_t)valid < D.plugs.size();
  g2Panel(24, 140, 400, 200);
  g2Text("Potência agora", 44, 160, 19, G2_DIM, 340, top_left, true);
  if (valid) { int nw = g2Number(num(watts, 0), 44, 196, 45, G2_AMBER, 220); g2Text("W", 50 + nw, 216, 23, G2_AMBER, 60, top_left, true); }
  else g2Text("-- W", 44, 196, 45, G2_SOFT, 220, top_left, true);
  g2Text(partial ? "Parcial: nem toda tomada respondeu" : "Soma das tomadas online", 44, 288, 18, G2_SOFT, 360);

  g2Panel(440, 140, 400, 200);
  g2Text("Energia hoje", 460, 160, 19, G2_DIM, 340, top_left, true);
  bool hasToday = g2Fresh() && D.energyTodayHasData && isfinite(D.energyToday);
  g2Text(hasToday ? num(D.energyToday, 2) + " kWh" : String("-- kWh"), 460, 196, 45,
         hasToday ? G2_TEXT : G2_SOFT, 340, top_left, true);
  g2Text(hasToday && D.tarifa > 0 ? "R$ " + num(D.energyToday * D.tarifa, 2) : String("Tarifa não configurada"),
         460, 288, 18, G2_SOFT, 360);

  g2Panel(856, 140, 400, 200);
  g2Text("Hoje · série real", 876, 160, 19, G2_DIM, 340, top_left, true);
  g2Spark(876, 196, 360, 96, &D.charts.energy, G2_VIOLET);
  g2Text(D.charts.energyComplete ? "Série completa" : "Série com lacunas", 876, 300, 18, G2_SOFT, 340);

  g2Panel(24, 356, 1232, 200);
  g2Text("Tomadas", 44, 376, 19, G2_DIM, 300, top_left, true);
  if (D.plugs.empty()) g2Text("Nenhuma tomada cadastrada", 44, 420, 18, G2_SOFT, 800);
  for (size_t i = 0; i < D.plugs.size() && i < 4; i++) {
    const Plug& p = D.plugs[i];
    int x = 44 + (int)i * 300;
    bool ok = fresh && p.online;
    g2Text(p.name, x, 412, 19, G2_TEXT, 280, top_left, true);
    g2Text(ok ? num(p.w, 0) + " W" : String("Sem leitura"), x, 444, 23, ok ? G2_AMBER : G2_SOFT, 280, top_left, true);
    g2Text(ok ? num(p.kwh, 2) + " kWh" : String("-- kWh"), x, 484, 18, G2_SOFT, 280);
  }
  g2Text("Sem submedição individual quando a tomada não informa.", 24, H - 44, 18, G2_SOFT, W - 48);
}

// Personalizado: composição definida no Pi. Sem editor arbitrário na placa.
static void drawCustom() {
  g2TextBg = g2C565(G2_BG);
  g2Text("Personalizado", 24, 92, 23, G2_TEXT, 400, top_left, true);
  g2Text("Composição definida no Pi", 24, 124, 18, G2_DIM, 500);
  bool fresh = g2Fresh();
  long now = nowPi();
  bool hasTime = now > 1700000000;
  time_t value = now; struct tm local = {}; localtime_r(&value, &local);
  const char* weekdays[] = {"domingo", "segunda-feira", "terça-feira", "quarta-feira", "quinta-feira", "sexta-feira", "sábado"};
  const char* months[] = {"janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro", "outubro", "novembro", "dezembro"};

  g2Panel(24, 158, 400, 200);
  g2Text(hasTime ? String(weekdays[local.tm_wday]) + ", " + String(local.tm_mday) + " de " + months[local.tm_mon]
                 : String("Sincronizando o horário..."), 44, 176, 18, G2_DIM, 360);
  g2Text(hasTime ? hhmm(now) : String("--:--"), 44, 206, 45, G2_TEXT, 360, top_left, true);

  g2Panel(440, 158, 400, 200);
  g2Text("Clima", 460, 176, 19, G2_DIM, 340, top_left, true);
  bool weather = g2WeatherFresh();
  g2Text(weather ? num(D.wTemp, 0) + "°" : String("--"), 460, 206, 45, weather ? G2_TEXT : G2_SOFT, 200, top_left, true);
  g2Text(weather ? D.wText : String("Clima indisponível"), 460, 288, 18, G2_SOFT, 340);

  g2Panel(856, 158, 400, 200);
  g2Text("Consumo", 876, 176, 19, G2_DIM, 340, top_left, true);
  float watts = 0; int valid = 0;
  if (fresh && D.homeFresh) for (const auto& p : D.plugs) if (p.online && isfinite(p.w) && p.w >= 0) { watts += p.w; valid++; }
  g2Text(valid ? num(watts, 0) + " W" : String("-- W"), 876, 206, 45, valid ? G2_AMBER : G2_SOFT, 340, top_left, true);

  g2Panel(24, 374, 604, 182);
  g2Text("Janelas", 44, 394, 19, G2_DIM, 300, top_left, true);
  int total = 0, known = 0, open = 0;
  if (fresh && D.homeFresh) for (const auto& d : D.doors) if (!d.gate) { total++; if (d.online) { known++; if (d.open) open++; } }
  g2Text(!total ? String("Sem janelas") : !known ? String("Sem leitura")
         : open ? String(open) + (open == 1 ? " aberta" : " abertas") : String(known) + " fechadas",
         44, 428, 23, open ? G2_AMBER : known ? G2_GREEN : G2_SOFT, 560, top_left, true);
  g2Text("Estado real do sensor", 44, 480, 18, G2_SOFT, 560);

  g2Panel(648, 374, 608, 182);
  g2Text("Iluminação", 668, 394, 19, G2_DIM, 300, top_left, true);
  int lit = 0;
  if (D.cobOk && D.cobOn) lit++;
  if (D.wsOk && D.wsOn) lit++;
  if (D.ceilingConfigured && D.ceilingOk && D.ceilingOn) lit++;
  g2Text(lit == 0 ? String("Apagadas") : lit == 1 ? String("1 acesa") : String(lit) + " acesas",
         668, 428, 23, lit ? G2_GREEN : G2_SOFT, 560, top_left, true);
  g2Text("Edição de composição é feita no Pi.", 668, 480, 18, G2_SOFT, 560);
}

// Despacho: Spatial reutiliza a Home; Ambient reutiliza o relógio de repouso.
static void drawSceneLayout() {
  if (scenePicker) { drawScenePicker(); return; }
  String layout = sceneLayoutNow();
  if (layout == "command_deck") drawCommandDeck();
  else if (layout == "gaming") drawGaming();
  else if (layout == "cinema") drawCinema();
  else if (layout == "security") drawSecurity();
  else if (layout == "energy") drawEnergy();
  else if (layout == "custom") drawCustom();
  else drawHomeV2();
}
