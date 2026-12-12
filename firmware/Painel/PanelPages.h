#pragma once
// GameHub Guition — páginas internas (visual 2.5, compartilhadas com a 2.6):
// Casa, Luzes, PC, Consoles, Desligamento, LEDs, TV do quarto e Jogos.
// Extraído do Painel.ino sem mudança de comportamento (item 11): incluído
// depois das peças de desenho (toast, bigNum, label, toggle) e antes da
// montagem do quadro, no mesmo ponto em que o código vivia. Mesmas áreas
// de toque, textos e comandos de antes.

// ---- Casa ------------------------------------------------------------------

static void drawWindow(int x, int y, bool open, bool night) {
  const int w = 66, h = 60;
  cv->fillRoundRect(x - 5, y - 5, w + 10, h + 10, 8, 0xC9D2E3u);
  uint32_t top = night ? 0x0B1430u : 0x5FB6FFu, bot = night ? 0x23305Eu : 0xBFE6FFu;
  for (int i = 0; i < h; i++) cv->drawFastHLine(x, y + i, w, mix(top, bot, (float)i / h));
  cv->fillCircle(x + w - 16, y + 15, 7, night ? 0xF2F4FFu : 0xFFE48Au);
  if (open) {
    cv->fillRoundRect(x, y, 13, h - 6, 4, 0xE9E1D6u);          // cortinas
    cv->fillRoundRect(x + w - 13, y, 13, h - 6, 4, 0xE9E1D6u);
    cv->fillRect(x - 12, y + 2, 7, h - 4, 0xAAB4C8u);          // folhas abertas, vistas de lado
    cv->fillRect(x + w + 5, y + 2, 7, h - 4, 0xAAB4C8u);
  } else {
    cv->fillRect(x + w / 2 - 2, y, 4, h, 0xC9D2E3u);
    cv->drawWideLine(x + 7, y + h - 10, x + 20, y + 8, 1.5f, 0xFFFFFFu);   // reflexo do vidro
    cv->drawWideLine(x + w / 2 + 7, y + h - 10, x + w / 2 + 20, y + 8, 1.5f, 0xFFFFFFu);
  }
  cv->fillRoundRect(x - 12, y + h + 6, w + 24, 8, 4, 0xAAB4C8u);   // peitoril
}

static void tempCard(int x, int y, int w, int h, const Temp* t, bool withWeather, bool night) {
  card(x, y, w, h);
  label(t ? t->name : String("Lá fora"), x + 22, y + 18, t ? tempColor(t->temp) : C_ACCENT);
  int ty = y + 56;
  if (t && t->online && D.homeFresh && isfinite(t->temp)) {
    uint32_t c = t->online ? tempColor(t->temp) : C_FAINT;
    bigNum(num(t->temp), x + 22, ty, F_NUM_L, c, true);
    if (t->hum >= 0) text("umidade " + String(t->hum) + "%", x + 26, ty + 82, F_M, C_DIM);
  } else if (t) {
    text("Sem leitura",x+22,ty,F_M,C_DIM);
  } else if (D.wOk && isfinite(D.wTemp)) {
    bigNum(num(D.wTemp), x + 22, ty, F_NUM_L, C_TEXT, true);
  }
  if (withWeather && D.wOk) {
    weatherIcon(D.wText, x + w - 70, ty + 34, night);
    text(D.wText, x + w - 22, ty + 82, F_S, C_DIM, w / 2, top_right);
  }
  int by = ty + 126;
  if (t && isfinite(t->temp) && isfinite(t->min) && isfinite(t->max) && t->max > t->min - 0.01f) {
    // mínima -> máxima do dia, com a posição atual
    int bx = x + 22, bw = w - 44;
    for (int i = 0; i < bw; i++) cv->drawFastVLine(bx + i, by, 8, mix(tempColor(t->min), tempColor(t->max), (float)i / bw));
    float span = max(0.1f, t->max - t->min);
    int px = bx + (int)((t->temp - t->min) / span * bw);
    cv->fillCircle(px, by + 4, 10, 0xFFFFFFu);
    cv->fillCircle(px, by + 4, 5, tempColor(t->temp));
    text("mín " + num(t->min) + "°", bx, by + 20, F_M, C_TEXT);
    text("às " + hhmm(t->minAt), bx, by + 52, F_S, C_DIM);
    text("máx " + num(t->max) + "°", bx + bw, by + 20, F_M, C_TEXT, 0, top_right);
    text("às " + hhmm(t->maxAt), bx + bw, by + 52, F_S, C_DIM, 0, top_right);
  }
  if (withWeather && D.wOk && !D.days.empty()) {   // previsão no rodapé do cartão
    int fy = y + h - 64, n = min(3, (int)D.days.size()), fw = (w - 44 - (n - 1) * 8) / n;
    for (int i = 0; i < n; i++) {
      auto& d = D.days[i];
      int fx = x + 22 + i * (fw + 8);
      cv->fillRoundRect(fx, fy, fw, 48, 10, C_PANEL2);
      text(i == 0 ? "Hoje" : i == 1 ? "Amanhã" : "Depois", fx + 10, fy + 4, F_S, C_DIM);
      text(isfinite(d.max)&&isfinite(d.min)?String((int)round(d.max)) + "° / " + String((int)round(d.min)) + "°":String("-- / --"), fx + 10, fy + 24, F_S, C_TEXT);
      if (d.rain >= 30) cv->fillCircle(fx + fw - 14, fy + 13, 5, 0x7FB8FFu);   // chance de chuva, ao lado do dia
    }
  }
}

static void drawCasa() {
  const int y1 = TOP_H + 16, h1 = 330, y2 = y1 + h1 + 16, h2 = H - y2 - 16;
  const int w3 = (W - PAD * 2 - 32) / 3, w2 = (W - PAD * 2 - 16) / 2;
  time_t now = nowPi();
  struct tm lt;
  localtime_r(&now, &lt);
  bool night = lt.tm_hour < 6 || lt.tm_hour >= 18;

  // Linha de cima: lá fora (com previsão), cômodo, energia
  tempCard(PAD, y1, w3, h1, D.temps.size() > 0 ? &D.temps[0] : nullptr, true, night);
  if (D.temps.size() > 1) tempCard(PAD + w3 + 16, y1, w3, h1, &D.temps[1], false, night);
  else card(PAD + w3 + 16, y1, w3, h1);

  int ex = PAD + (w3 + 16) * 2;
  card(ex, y1, w3, h1);
  label("Energia", ex + 22, y1 + 18, C_GOLD);
  float wNow = 0, kwh = 0, top = 50;int validPower=0,validEnergy=0;
  for (auto& p : D.plugs) {
    if (D.homeFresh && p.online && isfinite(p.w) && p.w>=0) {wNow+=p.w;top=max(top,p.w);validPower++;}
    if(isfinite(p.kwh) && p.kwh>=0) {kwh+=p.kwh;validEnergy++;}
  }
  int nw = bigNum(validPower?String((int)round(wNow)):String("--"), ex + 22, y1 + 56, F_NUM_L, C_GOLD);
  text("W", ex + 30 + nw, y1 + 92, F_M, C_GOLD);
  text(validEnergy?"hoje " + num(kwh, 2) + " kWh" + (D.tarifa > 0 ? " · R$ " + num(kwh * D.tarifa, 2) : String("")):String("Consumo sem leitura"),
       ex + 26, y1 + 138, F_S, C_DIM, w3 - 44);
  int py = y1 + 178;
  for (auto& p : D.plugs) {
    if (py + 44 > y1 + h1) break;
    text(p.name, ex + 22, py, F_S, p.online ? C_TEXT : C_FAINT, w3 - 150);
    text(!D.homeFresh||!isfinite(p.w)?String("sem leitura"):p.online ? String((int)round(p.w)) + " W" : String("fora"), ex + w3 - 22, py, F_S, p.online ? C_TEXT : C_FAINT, 0, top_right);
    cv->fillRoundRect(ex + 22, py + 26, w3 - 44, 8, 4, C_PANEL2);
    if (D.homeFresh && p.online && isfinite(p.w) && p.w > 0) cv->fillRoundRect(ex + 22, py + 26, max(8, (int)(p.w / top * (w3 - 44))), 8, 4, C_ORANGE);
    py += 46;
  }

  // Linha de baixo: janelas e portões | movimento e eventos
  card(PAD, y2, w2, h2);
  label("Janelas e portões", PAD + 22, y2 + 18, C_OPEN);
  int nwin = 0;
  for (auto& d : D.doors) if (!d.gate) nwin++;
  int winW = nwin ? min(130, (w2 / 2 - 10) / max(1, nwin)) : 0, i = 0;
  for (auto& d : D.doors) {
    if (d.gate) continue;
    int cx = PAD + 22 + i * winW + winW / 2;
    if(D.homeFresh && d.online)drawWindow(cx - 33, y2 + 72, d.open, night);
    else text("?",cx,y2+100,F_L,C_DIM,0,middle_center);
    text(d.name, cx, y2 + 160, F_S, C_TEXT, winW - 4, top_center);
    text(!D.homeFresh||!d.online?"Sem leitura":d.open ? "Aberta" : "Fechada", cx, y2 + 186, F_S, D.homeFresh&&d.online&&d.open ? C_OPEN : C_DIM, winW - 4, top_center);
    i++;
  }
  int gx = PAD + 22 + (nwin ? w2 / 2 : 0), gw = PAD + w2 - 22 - gx, gy = y2 + 60;
  for (auto& d : D.doors) {
    if (!d.gate || gy + 92 > y2 + h2) continue;
    bool known=D.homeFresh && d.online;
    bool alert = known && d.open && ((d.since && nowPi() - d.since > 600) || lt.tm_hour < 6);
    uint32_t cc = alert ? C_ALERT : known&&d.open ? C_OPEN : C_DIM;
    cv->fillRoundRect(gx, gy, gw, 92, 14, C_PANEL2);
    if (alert) for (int k = 0; k < 3; k++) cv->drawRoundRect(gx + k, gy + k, gw - 2 * k, 92 - 2 * k, 14, C_ALERT);
    text(d.name, gx + 16, gy + 12, F_M, C_TEXT, gw - 32);
    String sub = !known?String("Sem leitura"):d.open ? "Aberto " + ago(d.since) : String("Fechado");
    String when = known && !d.open && d.lastOpen ? "abriu " + (nowPi() - d.lastOpen < 86400 ? "às " + hhmm(d.lastOpen) : ago(d.lastOpen)) : String("");
    // Estado e horário em linhas separadas: numa linha só o texto era cortado.
    int sy = when.length() ? gy + 44 : gy + 52;
    cv->fillCircle(gx + 24, sy + 10, 7, cc);
    text(sub, gx + 40, sy, F_S, cc, gw - 56);
    if (when.length()) text(when, gx + 40, sy + 24, F_S, C_DIM, gw - 56);
    gy += 104;
  }

  int mx = PAD + w2 + 16;
  card(mx, y2, w2, h2);
  label(D.hasMotion ? "Movimento · " + D.motionName : String("Últimos eventos"), mx + 22, y2 + 18, C_OPEN);
  int ly = y2 + 56;
  if (D.hasMotion) {
    bool recent = D.homeFresh && D.motionOnline && D.lastSeen && nowPi() - D.lastSeen < 120;
    cv->fillCircle(mx + 34, ly + 26, 10, recent ? C_OPEN : C_FAINT);
    String big = !D.homeFresh||!D.motionOnline?String("Sem leitura"):D.lastSeen ? ago(D.lastSeen) : String("Sem registro");
    if (big.length()) big[0] = toupper(big[0]);
    text(big, mx + 56, ly, F_L, C_TEXT, w2 / 2 - 60);
    text(D.lastSeen ? "às " + hhmm(D.lastSeen) + " · " + String(D.motionToday.size()) + " vezes hoje" : String(""),
         mx + w2 - 22, ly + 12, F_S, C_DIM, w2 / 2 - 30, top_right);
    int rx = mx + 22, rw = w2 - 44, ry = ly + 60;
    cv->fillRoundRect(rx, ry, rw, 30, 8, C_PANEL2);
    struct tm m0 = lt;
    m0.tm_hour = 0; m0.tm_min = 0; m0.tm_sec = 0;
    long mid = mktime(&m0);
    for (long t : D.motionToday) cv->fillRoundRect(rx + (int)((t - mid) * rw / 86400) - 2, ry + 6, 4, 18, 2, C_OPEN);
    cv->fillRect(rx + (int)((nowPi() - mid) * rw / 86400), ry, 3, 30, C_TEXT);
    for (int hh = 0; hh <= 24; hh += 6)
      text(String(hh) + "h", rx + rw * hh / 24, ry + 34, F_S, C_FAINT, 0, hh == 0 ? top_left : hh == 24 ? top_right : top_center);
    ly = ry + 70;
  }
  for (auto& e : D.events) {
    if (ly + 32 > y2 + h2 - 8) break;
    text(hhmm(e.t), mx + 22, ly, F_S, C_DIM);
    cv->fillCircle(mx + 98, ly + 11, 5, e.icon == "motion" ? C_OPEN : e.open ? C_GOLD : C_DIM);
    text(e.text, mx + 114, ly, F_S, C_TEXT, w2 - 136);
    ly += 32;
  }
}

// ---- Luzes -----------------------------------------------------------------

static String jsonStr(const String& s) { String o = s; o.replace("\"", "\\\""); return "\"" + o + "\""; }

static bool partyDetails = false;

static void partyPost(const String& fields) {
  if (D.partyControlsVersion < 2) { toast("Atualize o GameHub do Pi."); return; }
  if (D.partyBusy) { toast("Aguarde o PartyLight."); return; }
  if (sendCommand("/api/lights", String("{\"dev\":\"partylight\",") + fields + "}"))
    toast("PartyLight: comando enviado...");
}

// Página de detalhes do PartyLight, dentro da aba Iluminação (sem mudar abas ou Home).
static void drawPartyDetails() {
  const int x = PAD, y = TOP_H + 16, w = W - 2 * PAD;
  drawButton(x, y, 152, 50, "Voltar", C_PANEL2, C_TEXT, []() { partyDetails = false; dirty = true; }, F_S);
  text("PartyLight · Grupo", x + 170, y + 5, F_L, C_TEXT, w - 392);
  drawButton(x + w - 210, y, 210, 50, "Buscar barras", C_PANEL2, C_TEXT, []() {
    partyPost("\"refresh\":true");
  }, F_S);
  String status = D.partyBusy ? String("Enviando para o grupo...") : D.partyOk ?
    (D.partyOn ? String("Aceso") : String("Apagado")) : (D.partyErr.length() ? D.partyErr : String("Sem resposta"));
  if (D.partyDetected) status += " · " + String(D.partyDetected) + " detectada(s)";
  text(status, x, y + 62, F_S, D.partyOk || D.partyBusy ? C_DIM : C_ALERT, w);
  if (D.partyControlsVersion < 2) {
    text("Atualize primeiro o GameHub do Raspberry Pi.", x, y + 142, F_M, C_TEXT, w);
    return;
  }
  const int left = (w * 42) / 100, gap = 16, rx = x + left + gap, rw = w - left - gap;
  int cy = y + 104, cw = (left - 12) / 2;
  const uint32_t glow = rgb(D.partyR, D.partyG, D.partyB);
  drawButton(x, cy, cw, 52, "Acender grupo", D.partyOn ? mix(C_PANEL2, glow, .45f) : C_PANEL2, C_TEXT,
    []() { partyPost("\"on\":true"); }, F_S);
  drawButton(x + cw + 12, cy, cw, 52, "Apagar grupo", C_PANEL2, C_TEXT,
    []() { partyPost("\"on\":false"); }, F_S);
  String report;
  if (D.partyPowerTotal) report = String(D.partyPowerOk) + "/" + String(D.partyPowerTotal) + " barras responderam";
  if (D.partyPowerMissing) report += " · " + String(D.partyPowerMissing) + " ausente(s)";
  text(report, x, cy + 60, F_S, C_DIM, left);
  text("Brilho  " + String(D.partyBri) + "%", x, cy + 98, F_M, C_TEXT, left);
  brightSlider(x + 16, cy + 135, left - 32, constrain(D.partyBri, 0, 100), glow, [](int v) {
    partyPost(String("\"bri\":") + String(v) + ",\"on\":true");
  });
  text(D.partySpeed < 0 ? String("Velocidade —") : "Velocidade  " + String(D.partySpeed) + "%", x, cy + 199, F_M, C_TEXT, left);
  brightSlider(x + 16, cy + 234, left - 32, D.partySpeed < 0 ? 50 : constrain(D.partySpeed, 0, 100), 0x78B7FFu, [](int v) {
    partyPost(String("\"speed\":") + String(v) + ",\"on\":true");
  });

  text("Cores", x, cy + 300, F_M, C_TEXT, left);
  const uint32_t palette[] = {0xFF0000,0xFF5A00,0xFF8C28,0xFFFF00,0x00FF00,0x00B4AA,
                              0x00FFFF,0x0080FF,0x1E28FF,0x8C00FF,0xFF00FF,0xFFFFFF};
  const int side = (left - 50) / 6;
  for (int i = 0; i < 12; ++i) {
    uint32_t color = palette[i];
    int px = x + (i % 6) * (side + 10), py = cy + 340 + (i / 6) * (side + 10);
    cv->fillRoundRect(px, py, side, side, 8, color);
    addButton(px, py, side, side, [color]() {
      partyPost(String("\"color\":[") + String(int(color >> 16)) + "," +
                String(int((color >> 8) & 255)) + "," + String(int(color & 255)) + "],\"on\":true");
    });
  }

  const char* keys[] = {"random","glitch","gravity","lightning","neon","loop","bounce","trim",
    "switch","freeze","campfire","universe","firefly","sea","aurora","bloom","beer","storm","float","sky"};
  const char* labels[] = {"Aleatório","Falha","Gravidade","Relâmpago","Neon","Repetição","Salto","Ajuste",
    "Mudança","Congelar","Fogueira","Universo","Vagalume","Mar","Aurora","Florada","Cerveja","Tempestade","Flutuar","Céu"};
  text("Efeitos de iluminação", rx, cy, F_M, C_TEXT, rw);
  const int ew = (rw - 3 * 8) / 4, eh = 54;
  for (int i = 0; i < 20; i++) {
    String key = keys[i];
    bool sel = D.partyPattern == key;
    drawButton(rx + (i % 4) * (ew + 8), cy + 40 + (i / 4) * (eh + 8), ew, eh, labels[i],
      sel ? mix(C_PANEL2, glow, .50f) : C_PANEL2, C_TEXT,
      [key]() { partyPost(String("\"pattern\":") + jsonStr(key) + ",\"on\":true"); }, F_S);
  }
  const char* flagKeys[] = {"rear", "sound", "auracast"};
  const char* flagNames[] = {"Traseira", "Reagir ao som", "Auracast"};
  const int values[] = {D.partyRear, D.partySound, D.partyAuracast};
  int fw = (rw - 16) / 3;
  for (int i = 0; i < 3; i++) {
    String key = flagKeys[i], name = String(flagNames[i]) + (values[i] < 0 ? " · —" : values[i] ? " · Sim" : " · Não");
    bool enabled = values[i] == 1;
    drawButton(rx + i * (fw + 8), cy + 370, fw, 60, name, enabled ? C_OK : C_PANEL2, C_TEXT,
      [key, enabled]() { partyPost(jsonStr(key) + ":" + String(enabled ? "false" : "true")); }, F_S);
  }
  text(D.partyVerified == 1 ? "Estado confirmado" : D.partyVerified == 0 ? "Estado divergente" : "Sem confirmação de leitura",
       rx, cy + 449, F_S, C_DIM, rw);
  text("Controle em grupo; desligamento visual.", rx, cy + 478, F_S, C_DIM, rw);
}

#include "PanelLights26.h"

static int lightPage = 0;
static String lightDetailId;   // vazio = grade; senão, detalhe desta luz

static const LightItem* findLight(const String& id) {
  for (auto& it : D.lights) if (it.id == id) return &it;
  return nullptr;
}

// Comandos da grade/detalhe: só com estado conhecido, pelos comandos que já
// existem. PartyLight mantém as guardas próprias (versão e ocupado).
static panellights::Callbacks lightCallbacks() {
  panellights::Callbacks cb;
  cb.onToggle = [](const LightItem& it) {
    if (!panellights::knownOf(it)) { toast("Sem leitura desta luz. Nada foi comandado."); return; }
    if (it.kind == "partylight") { partyPost(String("\"on\":") + (it.on ? "false" : "true")); return; }
    sendCommand("/api/lights", panellights::commandBody(it, String("\"on\":") + (it.on ? "false" : "true")));
  };
  cb.onOpen = [](const LightItem& it) { lightDetailId = it.id; dirty = true; };
  cb.onBri = [](const LightItem& it, int v) {
    if (!panellights::knownOf(it)) { toast("Sem leitura desta luz. Nada foi comandado."); return; }
    if (it.kind == "partylight") { partyPost(String("\"bri\":") + String(v) + ",\"on\":true"); return; }
    if (sendCommand("/api/lights", panellights::commandBody(it, "\"bri\":" + String(v) + ",\"on\":true")))
      toast("Brilho " + String(v) + "%");
  };
  cb.onColor = [](const LightItem& it, const String& key) {
    if (!panellights::knownOf(it)) { toast("Sem leitura desta luz. Nada foi comandado."); return; }
    if (it.kind == "partylight") { partyPost("\"color\":" + jsonStr(key) + ",\"on\":true"); return; }
    sendCommand("/api/lights", panellights::commandBody(it, "\"color\":" + jsonStr(key) + ",\"on\":true"));
  };
  cb.onBack = []() { lightDetailId = ""; dirty = true; };
  cb.onPage = [](int delta) {
    lightPage = panellightgrid::clampPage(lightPage + delta, (int)D.lights.size());
    dirty = true;
  };
  cb.onEffects = []() { partyDetails = true; dirty = true; };
  return cb;
}

static void drawLuzes() {
  if (partyDetails) { drawPartyDetails(); return; }
  if (lightDetailId.length()) {
    if (const LightItem* it = findLight(lightDetailId)) {
      panellights::drawDetail({PAD, TOP_H + 16, W - PAD * 2, H - TOP_H - 32}, *it, D.colors, lightCallbacks());
      return;
    }
    lightDetailId = "";   // luz sumiu da lista: volta para a grade
  }
  int y = TOP_H + 16, half = (W - PAD * 2 - 16) / 2;
  drawButton(PAD, y, half, 72, "Ligar tudo", 0xFFB45Au, 0x2A1600u, []() {
    sendCommand("/api/lights", "{\"dev\":\"all\",\"on\":true}"); toast("Ligando tudo..."); }, F_L);
  drawButton(PAD + half + 16, y, half, 72, "Apagar tudo", C_PANEL, C_TEXT, []() {
    sendCommand("/api/lights", "{\"dev\":\"all\",\"on\":false}"); toast("Apagando tudo..."); }, F_L, C_LINE);
  y += 84;

  const char* sk[] = {"jogar", "filme", "noite", "acesas", "apagar"};
  const char* sn[] = {"Jogar", "Filme", "Noite", "Tudo aceso", "Apagar"};
  const uint32_t sc[] = {0x00B4AAu, 0x3A46FFu, 0xFF8C28u, 0xFFE0A0u, 0x5B6378u};
  int sw = (W - PAD * 2 - 4 * 14) / 5;
  for (int i = 0; i < 5; i++) {
    int x = PAD + i * (sw + 14);
    String key = sk[i], name = sn[i];
    cv->fillRoundRect(x, y, sw, 72, 14, C_PANEL2);
    cv->fillRoundRect(x, y, sw, 72, 14, mix(C_PANEL2, sc[i], 0.16f));
    cv->fillCircle(x + 34, y + 36, 14, sc[i]);
    text(name, x + 58, y + 36, F_M, C_TEXT, sw - 66, middle_left);
    addButton(x, y, sw, 72, [key, name]() { sendCommand("/api/lights", "{\"scene\":\"" + key + "\"}"); toast("Cena " + name + "..."); });
  }
  y += 84;

  // Grade 4x2 orientada pela lista do Pi: interruptor liga/desliga em um
  // toque; o restante do bloco abre o detalhe daquela luz.
  lightPage = panellightgrid::clampPage(lightPage, (int)D.lights.size());
  panellights::drawGrid({PAD, y, W - PAD * 2, 268}, D.lights, lightPage, lightCallbacks());
  y += 280;

  // Rodapé: LEDs do PC (quando ligado) e luzes Tuya
  int fh = H - y - 16;
  card(PAD, y, half, fh);
  label(D.pcOnline ? "LEDs do PC" : "LEDs do PC (PC desligado)", PAD + 22, y + 12, 0xB98CFFu);
  if (D.pcOnline) {
    int cx = PAD + 46;
    for (auto& c : D.colors) {
      cv->fillCircle(cx, y + 76, 22, rgb(c.r, c.g, c.b));
      if (D.pcRgbOn && D.pcRgbColor == c.key) for (int k = 26; k <= 28; k++) cv->drawCircle(cx, y + 76, k, C_TEXT);
      String key = c.key;
      addButton(cx - 30, y + 46, 60, 60, [key]() { sendCommand("/api/pc", "{\"action\":\"rgb\",\"color\":\"" + key + "\",\"on\":true}"); });
      cx += 64;
    }
    cv->fillCircle(cx, y + 76, 22, C_PANEL2);
    text("off", cx, y + 76, F_S, C_DIM, 0, middle_center);
    addButton(cx - 30, y + 46, 60, 60, []() { sendCommand("/api/pc", "{\"action\":\"rgb\",\"on\":false}"); });
  }
  int tx = PAD + half + 16;
  card(tx, y, half, fh);
  label("Casa (Tuya)", tx + 22, y + 12, C_OK);
  int bw = (half - 44 - 2 * 10) / 3;      // até 6 botões (3 x 2): cada botão de interruptor conta como um
  for (size_t i = 0; i < D.tuya.size() && i < 6; i++) {
    auto& t = D.tuya[i];
    int bx = tx + 22 + (i % 3) * (bw + 10), byy = y + 42 + (i / 3) * 58;
    String id = t.id, code = t.code;
    bool on = t.on;
    drawButton(bx, byy, bw, 50, t.name, on ? mix(C_PANEL2, C_OK, 0.55f) : C_PANEL2, C_TEXT, [id, code, on]() {
      sendCommand("/api/lights", "{\"tuya\":" + jsonStr(id) + (code.length() ? ",\"code\":\"" + code + "\"" : String("")) +
                                 ",\"on\":" + String(on ? "false" : "true") + "}"); }, F_S);
  }
}

// ---- PC ----------------------------------------------------------------------

static bool confirmed(const String& key) {
  if (confirmKey == key && millis() - confirmAt < 5000) { confirmKey = ""; return true; }
  confirmKey = key;
  confirmAt = millis();
  dirty = true;
  return false;
}

static String metric(float value, const String& unit, bool fresh) {
  return fresh && isfinite(value) ? num(value, 0) + unit : String("—");
}
static void metricBar(int x, int y, int w, float value, bool fresh) {
  cv->fillRoundRect(x, y, w, 8, 4, C_PANEL2);
  if (fresh && isfinite(value)) {
    int filled = (int)(w * constrain(value, 0.0f, 100.0f) / 100);
    if (filled > 0) cv->fillRoundRect(x, y, filled, 8, 4, C_ACCENT);
  }
}
static bool pcScreensView = false;
static void drawPCMetrics() {
  int x = PAD, y = TOP_H + 24, w = 360, h = H - y - PAD;
  card(x, y, w, h);
  int mx = x + w / 2 - 110, my = y + 30;
  cv->fillRoundRect(mx, my, 220, 136, 10, 0xC9D2E3u);
  cv->fillRoundRect(mx + 8, my + 8, 204, 120, 6, D.pcOnline ? C_ACCENT : C_PANEL2);
  cv->fillRect(mx + 98, my + 136, 24, 24, 0xAAB4C8u);
  cv->fillRoundRect(mx + 60, my + 158, 100, 10, 5, 0xAAB4C8u);
  text(D.pcOnline ? "PC conectado" : D.pcWaking ? "Ligando..." : "PC desconectado", x + w/2, y + 220, F_M, C_TEXT, w-32, top_center);
  text(D.pcName, x + w/2, y + 260, F_S, C_DIM, w-32, top_center);
  int by = y + 310;
  if (!D.pcOnline) {
    drawButton(x+20, by, w-40, 90, "Ligar o PC", C_ACCENT, C_TEXT, []() {
      sendCommand("/api/pc", "{\"action\":\"on\"}"); toast("Sinal enviado para ligar o PC.");
    }, F_M);
  } else {
    const char* keys[] = {"sleep", "off", "restart", "cancel"};
    const char* names[] = {"Suspender", "Desligar", "Reiniciar", "Cancelar"};
    int bw = (w-56)/2;
    for (int i=0; i<4; i++) {
      String key=keys[i], name=names[i];
      bool asking=confirmKey==key && millis()-confirmAt<5000;
      drawButton(x+20+(i%2)*(bw+16), by+(i/2)*88, bw, 76, asking ? "Confirmar?" : name,
        asking ? C_ALERT : C_PANEL2, C_TEXT, [key]() {
          if (key!="cancel" && !confirmed(key)) return;
          sendCommand("/api/pc", "{\"action\":"+jsonStr(key)+"}");
          toast(key=="off" ? "Desligando em 60 s (pode cancelar)." : key=="restart" ? "Reiniciando em 30 s." : key=="sleep" ? "Suspendendo..." : "Cancelamento enviado.");
        }, F_S);
    }
    text("Energia: confirme com dois toques.", x+w/2, y+h-50, F_S, C_DIM, w-32, top_center);
  }
  bool fresh=netOk && millis()-D.gotAt<15000 && D.pcOnline && D.pcMetricsFresh && D.pcMetricsAt>0 && nowPi()-D.pcMetricsAt<=30;
  int rx=x+w+24, rw=W-rx-PAD, cw=(rw-20)/2;
  for (int i=0; i<2; i++) {
    int cx=rx+i*(cw+20);
    float load=i ? D.gpuLoad : D.cpuLoad, temp=i ? D.gpuTemp : D.cpuTemp;
    card(cx,y,cw,238);
    text(i ? "GPU" : "CPU",cx+24,y+20,F_M,C_TEXT);
    text(i ? D.gpuName : D.cpuName,cx+24,y+58,F_S,C_DIM,cw-48);
    text(metric(load,"%",fresh),cx+24,y+106,F_L,C_TEXT,cw/2-24);
    text(metric(temp," °C",fresh),cx+cw/2,y+106,F_L,C_TEXT,cw/2-24);
    text("Uso",cx+24,y+158,F_S,C_DIM);
    text("Temperatura",cx+cw/2,y+158,F_S,C_DIM,cw/2-24);
    metricBar(cx+24,y+202,cw-48,load,fresh);
  }
  card(rx,y+262,rw,132);
  text("MEMÓRIA RAM",rx+24,y+280,F_S,C_DIM);
  text(metric(D.ramLoad,"%",fresh),rx+24,y+315,F_L,C_TEXT);
  text(metric(D.ramUsed," GB",fresh)+" / "+metric(D.ramTotal," GB",fresh),rx+230,y+326,F_M,C_DIM,rw-260);
  metricBar(rx+24,y+372,rw-48,D.ramLoad,fresh);
  card(rx,y+418,rw,132);
  text("GPU · detalhes",rx+24,y+434,F_S,C_DIM);
  text("Hotspot: "+metric(D.gpuHotspot," °C",fresh),rx+24,y+470,F_M,C_TEXT,260);
  text("Ventoinha: "+metric(D.gpuFan," RPM",fresh),rx+300,y+470,F_M,C_TEXT,280);
  text(metric(D.gpuPower," W",fresh),rx+625,y+470,F_M,C_TEXT,180);
  text(fresh ? "Leitura a cada 5 s · — = sensor indisponível" : "Aguardando leituras recentes do PC",rx,H-43,F_S,C_DIM,rw);
  drawButton(x+20,H-124,w-40,48,"Telas do PC",C_ACCENT,C_TEXT,[]() {pcScreensView=true;dirty=true;},F_S);
}

// ---- Consoles ----------------------------------------------------------------

static String consolePower(const Console& c) {
  if (c.power == "on") return "Ligado";
  if (c.power == "standby") return "Em repouso";
  if (c.power == "off") return "Desligado";
  return "Estado desconhecido";
}

static bool consoleFresh(const Console& c) {
  return netOk && millis() - D.gotAt < 15000 && c.at > 0 && nowPi() - c.at <= 120;
}

static void consoleCommand(size_t index, const String& action) {
  if (index >= D.consoles.size()) return;
  const Console& c = D.consoles[index];
  if (!consoleFresh(c) || commandBusy || c.busy || !c.ready) {
    toast("Controle indisponível. Aguarde a atualização.");
    return;
  }
  if (action == "sleep") {
    if (!c.canSleep) return;
    if (!confirmed("console-" + c.id)) return;
  } else if (action != "wake" || !c.canWake) return;
  if (sendCommand("/api/consoles/jobs", "{\"console\":" + jsonStr(c.id) + ",\"action\":" + jsonStr(action) + "}")) {
    confirmKey = "";
    toast("Aguardando resposta do console...");
  }
}

static void drawConsoles() {
  if (!D.consoleApi) {
    text("O servidor precisa da atualização do painel.", W / 2, H / 2 - 20, F_L, C_DIM, W - 100, middle_center);
    text("Os controles permanecem disponíveis no celular.", W / 2, H / 2 + 34, F_M, C_FAINT, W - 100, middle_center);
    return;
  }
  const int gap = 24, width = (W - PAD * 2 - gap) / 2;
  const int y = TOP_H + 32, height = H - TOP_H - 64;
  for (size_t i = 0; i < D.consoles.size() && i < 2; i++) {
    const Console& c = D.consoles[i];
    int x = PAD + i * (width + gap);
    uint32_t accent = c.id == "ps5" ? 0x5F9DFFu : 0x5DC96Au;
    card(x, y, width, height);
    label(c.id == "ps5" ? "PLAYSTATION 5" : "XBOX SERIES X", x + 28, y + 24, accent);
    text(c.name, x + 28, y + 64, F_L, C_TEXT, width - 56, top_left);
    // Silhuetas simples dos aparelhos, sem imagens ou downloads.
    int cx = x + width / 2;
    if (c.id == "ps5") {
      cv->fillRoundRect(cx - 30, y + 122, 60, 122, 8, C_PANEL2);
      cv->fillRoundRect(cx - 43, y + 112, 16, 142, 6, 0xC8D3E4u);
      cv->fillRoundRect(cx + 27, y + 112, 16, 142, 6, 0xC8D3E4u);
      cv->fillRect(cx - 28, y + 124, 3, 114, accent);
    } else {
      cv->fillRoundRect(cx - 45, y + 112, 90, 142, 10, 0x222A32u);
      for (int row = 0; row < 3; row++) for (int col = 0; col < 7; col++)
        cv->fillCircle(cx - 30 + col * 10, y + 125 + row * 10, 3, accent);
      cv->drawCircle(cx + 26, y + 180, 7, C_TEXT);
    }
    bool fresh = consoleFresh(c);
    String status = fresh ? consolePower(c) : "Sem comunicação";
    uint32_t color = c.power == "on" ? C_OK : c.power == "standby" ? 0xFFBF66u : C_DIM;
    text(status, cx, y + 278, F_L, fresh ? color : C_ALERT, width - 50, top_center);
    String info = !c.ready ? "Conclua a conexão no celular ou Windows." : c.err;
    if (commandBusy || c.busy) info = "Operação em andamento...";
    else if (!info.length()) info = c.id == "xbox" ? "Estado informado pela Microsoft; pode atrasar." : "Ligar funciona a partir do modo de repouso.";
    text(info, cx, y + 326, F_S, C_DIM, width - 56, top_center);
    int bx = x + 24, by = y + height - 132, bw = (width - 60) / 2;
    bool wakeReady = fresh && c.ready && c.canWake && !c.busy && !commandBusy;
    bool sleepReady = fresh && c.ready && c.canSleep && !c.busy && !commandBusy;
    bool asking = confirmKey == "console-" + c.id && millis() - confirmAt < 5000;
    drawButton(bx, by, bw, 86, "Ligar", wakeReady ? accent : C_PANEL2, wakeReady ? 0x08121Cu : C_FAINT,
               [i, wakeReady]() { if (wakeReady) consoleCommand(i, "wake"); }, F_L);
    drawButton(bx + bw + 12, by, bw, 86, asking ? "Confirmar?" : c.id == "ps5" ? "Repouso" : "Desligar",
               asking ? C_ALERT : C_PANEL2, sleepReady ? C_TEXT : C_FAINT,
               [i, sleepReady]() { if (sleepReady) consoleCommand(i, "sleep"); }, F_L);
    text("Repousar/desligar: toque duas vezes", cx, by + 101, F_S, C_FAINT, width - 50, top_center);
  }
}

// ---- Desligamento coordenado --------------------------------------------------

static String shutdownPhase(const String& value) {
  if (value == "running") return "Aguardando";
  if (value == "done") return "Confirmado";
  if (value == "sent") return "Enviado";
  if (value == "scheduled") return "Agendado";
  if (value == "canceled") return "Cancelado";
  if (value == "failed") return "Pendente";
  return "";
}

static bool shutdownResult = false;
static void drawShutdown() {
  if (!D.shutdownApi) {
    text("Aguardando a atualização do servidor.", W / 2, H / 2, F_L, C_DIM, W - 80, middle_center);
    return;
  }
  if (!cfgS.ui26) text("Cenas · ligar e desligar", PAD, TOP_H + 18, F_L, C_TEXT, 0, top_left);   // 2.6: título no cabeçalho
  drawButton(W - PAD - 220, TOP_H + 16, 220, 48, shutdownResult ? "Ver cenas" : "Ver resultados",
             C_PANEL2, C_TEXT, []() { shutdownResult = !shutdownResult; dirty = true; }, F_S);
  bool connected = netOk && millis() - D.gotAt < 15000 && !commandBusy;
  if (!shutdownResult && !D.shutdownGroups.empty()) {
    int cw = (W - PAD * 2 - 32) / 3;
    for (size_t i = 0; i < D.shutdownGroups.size() && i < 12; i++) {
      const auto& group = D.shutdownGroups[i];
      int gx = PAD + (i % 3) * (cw + 16), gy = TOP_H + 84 + (i / 3) * 88;
      text(group.name,gx+8,gy+1,F_S,C_TEXT,cw-16,top_left);
      int half=(cw-4)/2;
      for (int side=0;side<2;side++) {
        bool on=side==0;
        bool ready=connected && (on ? group.canOn : group.canStart);
        String key="scene:"+group.id+(on ? ":on" : ":off");
        bool asking=confirmKey==key && millis()-confirmAt<5000;
        String id=group.id;
        drawButton(gx+side*(half+4),gy+26,half,49,asking ? "Confirmar?" : on ? "Ligar" : "Desligar",
          ready ? (on ? C_ACCENT : 0x823B46u) : C_PANEL2, ready ? C_TEXT : C_FAINT,
          [ready,key,id,on]() {
            if (!ready || !confirmed(key)) return;
            String body="{\"confirmed\":true,\"scene\":"+jsonStr(id)+",\"intent\":"+jsonStr(on ? "on" : "off")+"}";
            if (sendCommand("/api/shutdown/jobs",body)) {
              shutdownResult=true;
              toast(on ? "Ativando a cena..." : "Desligando a cena...");
            }
          },F_S);
      }
    }
    text("Ligar: consoles em repouso/suspensão. PC desliga em 60 s. Confirme com dois toques.", PAD, H - 190, F_S, C_DIM, W - PAD * 2, top_left);
  } else {
  text("PC completo (60 s após receber) · PS5 em repouso · Xbox conforme o modo de energia", PAD, TOP_H + 66, F_S, C_DIM, W - PAD * 2, top_left);
  const int gap = 12, cw = (W - PAD * 2 - gap * 2) / 3, top = TOP_H + 108;
  for (size_t i = 0; i < D.shutdownRows.size() && i < 12; i++) {
    const auto& row = D.shutdownRows[i];
    int x = PAD + (i % 3) * (cw + gap), y = top + (i / 3) * 80;
    card(x, y, cw, 70);
    String phase = shutdownPhase(row.state);
    text(row.name + (phase.length() ? " · " + phase : String("")), x + 16, y + 10, F_S,
         row.state == "failed" ? C_ALERT : C_TEXT, cw - 32, top_left);
    text(row.message.length() ? row.message : row.mode, x + 16, y + 38, F_S, C_DIM, cw - 32, top_left);
  }
  }
  if (D.shutdownMessage.length()) text(D.shutdownMessage, W / 2, H - 161, F_S,
      D.shutdownDone && !D.shutdownOk ? C_ALERT : C_DIM, W - PAD * 2, top_center);
  bool ready = netOk && millis() - D.gotAt < 15000 && D.shutdownCanStart && !commandBusy;
  bool asking = confirmKey == "shutdown-all" && millis() - confirmAt < 5000;
  int bx = D.shutdownCanCancel ? PAD : W / 2 - 300;
  drawButton(bx, H - 118, 600, 70, asking ? "Confirmar desligamento?" : "Desligar tudo · 2 toques",
             ready ? C_ALERT : C_PANEL2, ready ? C_TEXT : C_FAINT, [ready]() {
    if (!ready || !confirmed("shutdown-all")) return;
    if (sendCommand("/api/shutdown/jobs", "{\"confirmed\":true}")) { shutdownResult = true; toast("Desligamento em andamento..."); }
  }, F_M);
  if (D.shutdownCanCancel) drawButton(PAD + 620, H - 118, W - PAD * 2 - 620, 70,
      "Cancelar PC", C_PANEL2, C_TEXT, []() {
    sendCommand("/api/shutdown/cancel-pc", "{\"job_id\":" + jsonStr(D.shutdownJob) + "}");
  }, F_M);
  text("Fora: Led total (Power alterna), LED TV e mesa, tomadas, portões e fechaduras.", W / 2, H - 26, F_S, C_FAINT, W - PAD * 2, top_center);
}

// ---- LEDs do Controle Universal (infravermelho e RF) -----------------------------

static void drawLeds() {
  int y = TOP_H + 16;
  if (D.remotes.empty()) {
    text("Nenhum LED do Controle Universal disponível.", W / 2, H / 2 - 20, F_M, C_DIM, W - 100, middle_center);
    text("Confira no celular: Luzes > Outros LEDs > atualizar.", W / 2, H / 2 + 24, F_S, C_FAINT, W - 100, middle_center);
    return;
  }
  for (auto& r : D.remotes) {
    int cols = 4, rows = (r.keys.size() + cols - 1) / cols, ch = 70 + rows * 76;
    if (y + ch > H - 16) break;
    card(PAD, y, W - PAD * 2, ch);
    label(r.name + (r.online ? "" : "  (fora do ar)"), PAD + 22, y + 18, r.online ? 0xB98CFFu : C_FAINT);
    int bw = (W - PAD * 2 - 44 - (cols - 1) * 12) / cols;
    for (size_t i = 0; i < r.keys.size(); i++) {
      int bx = PAD + 22 + (i % cols) * (bw + 12), by = y + 56 + (i / cols) * 76;
      String hub = r.hub, id = r.id, key = r.keys[i].id, name = r.keys[i].name, dev = r.name;
      drawButton(bx, by, bw, 64, name, C_PANEL2, r.online ? C_TEXT : C_FAINT, [hub, id, key, name, dev]() {
        sendCommand("/api/lights", "{\"remote\":{\"hub_id\":\"" + hub + "\",\"id\":\"" + id + "\",\"key\":\"" + key + "\"}}");
        toast(dev + ": " + name);
      }, F_M);
    }
    y += ch + 16;
  }
}

// ---- TV do quarto -------------------------------------------------------------

static void tvKey(const String& k) { sendCommand("/api/tv", "{\"action\":\"key\",\"key\":\"" + k + "\"}"); }

static void drawTV() {
  const int y = TOP_H + 16, h = H - y - 16, lw = 640, rx = PAD + lw + 16, rw = W - PAD - rx;
  card(PAD, y, lw, h);
  // TV desenhada: tela acesa quando ligada
  int ix = PAD + 24, iy = y + 26;
  cv->fillRoundRect(ix, iy, 150, 92, 8, 0xC9D2E3u);
  for (int i = 0; i < 80; i++)
    cv->drawFastHLine(ix + 6, iy + 6 + i, 138, D.tvOn ? mix(0xFF5A78u, 0x3D8BFFu, i / 80.0f) : C_PANEL2);
  cv->fillRect(ix + 66, iy + 92, 18, 12, 0xAAB4C8u);
  cv->fillRoundRect(ix + 40, iy + 102, 70, 8, 4, 0xAAB4C8u);
  text("TV do quarto", ix + 176, iy + 4, F_L, C_TEXT, lw - 230);
  String st = !D.tvConfigured ? "Não configurada" : !D.tvPaired ? "Não pareada" : !D.tvConnected ? (D.tvErr.length() ? D.tvErr : String("Conectando..."))
              : D.tvOn ? "Ligada" + (D.tvApp.length() ? " · " + D.tvApp : String("")) : "Desligada";
  text(st, ix + 178, iy + 54, F_M, D.tvConnected && D.tvOn ? C_OPEN : C_DIM, lw - 230);
  if (D.tvModel.length()) text(D.tvModel, ix + 178, iy + 88, F_S, C_FAINT, lw - 230);

  if (!D.tvConnected) {
    text(D.tvPaired ? "A TV está fora da rede ou desligada da tomada."
                    : "Pareie pelo celular: Luzes > Aparelhos > TV do quarto.", PAD + 24, y + 170, F_M, C_DIM, lw - 48);
    return;
  }
  int by = y + 150, bw = (lw - 48 - 3 * 12) / 4;
  const char* keys[] = {"power", "vol_down", "mute", "vol_up"};
  String names[] = {D.tvOn ? "Desligar" : "Ligar", "Volume -", D.tvMuted ? "Som" : "Mudo", "Volume +"};
  for (int i = 0; i < 4; i++) {
    String k = keys[i];
    drawButton(PAD + 24 + i * (bw + 12), by, bw, 84, names[i], i == 0 ? (D.tvOn ? C_PANEL2 : C_ACCENT) : C_PANEL2, C_TEXT,
               [k]() { tvKey(k); }, F_M);
  }
  if (D.tvVolMax > 0) {   // nem toda TV informa o volume
    int vy = by + 100;
    cv->fillRoundRect(PAD + 24, vy, lw - 48, 10, 5, C_PANEL2);
    cv->fillRoundRect(PAD + 24, vy, max(10, (lw - 48) * D.tvVol / D.tvVolMax), 10, 5, D.tvMuted ? C_FAINT : C_ACCENT);
  }
  int iy2 = by + 124;
  label("Entrada", PAD + 24, iy2, 0xFF5A78u);
  drawButton(PAD + 24, iy2 + 36, lw - 48, 78, "Escolher entrada na TCL", C_ACCENT, C_TEXT, []() {
    tvKey("inputs");
  }, F_M);
  text("Use as setas ao lado e confirme com OK.", PAD + 24, iy2 + 126, F_S, C_DIM, lw - 48);

  drawButton(PAD + 24, iy2 + 178, lw - 48, 64, "Abrir GameHub na TCL", C_PANEL2, C_TEXT, []() {
    if (sendCommand("/api/tv", "{\"action\":\"gamehub\"}")) toast("Abrindo GameHub na TCL...");
  }, F_M);

  // Direita: apps e setas
  card(rx, y, rw, h);
  label("Apps", rx + 22, y + 18, 0xFF5A78u);
  int na = min(6, (int)D.tvApps.size()), aw = (rw - 44 - 12) / 2;
  for (int i = 0; i < na; i++) {
    String name = D.tvApps[i];
    drawButton(rx + 22 + (i % 2) * (aw + 12), y + 54 + (i / 2) * 70, aw, 60, name, C_PANEL2, C_TEXT, [name]() {
      sendCommand("/api/tv", "{\"action\":\"app\",\"name\":\"" + name + "\"}"); toast("Abrindo " + name); }, F_M);
  }
  // controle direcional
  int cx = rx + rw / 2, cy = y + 54 + 3 * 70 + 110, k = 76;
  auto pad = [&](int x, int yy, const char* lbl, const char* key) {
    String kk = key;
    drawButton(x - 34, yy - 30, 68, 60, lbl, C_PANEL2, C_TEXT, [kk]() { tvKey(kk); }, F_M);
  };
  pad(cx, cy - k, "^", "up");
  pad(cx - k - 10, cy, "<", "left");
  pad(cx, cy, "OK", "ok");
  pad(cx + k + 10, cy, ">", "right");
  pad(cx, cy + k, "v", "down");
  drawButton(rx + 22, cy + k - 30, 110, 60, "Voltar", C_PANEL2, C_TEXT, []() { tvKey("back"); }, F_S);
  drawButton(rx + rw - 132, cy + k - 30, 110, 60, "Início", C_PANEL2, C_TEXT, []() { tvKey("home"); }, F_S);
}

// ---- Jogos -----------------------------------------------------------------

static void drawJogos() {
  int y = TOP_H + 16;
  card(PAD, y, W - PAD * 2, 330, D.playing.empty() ? "ÚLTIMO JOGO" : "JOGANDO AGORA");
  Game g;
  bool live = !D.playing.empty();
  if (live) g = D.playing[0];
  else if (!D.recent.empty()) g = D.recent[0];
  if (g.title.length()) {
    String cover = g.img;
    if (live && cover.isEmpty())   // sem capa ao vivo: usa a do jogo nos recentes
      for (auto& r : D.recent) if (r.title == g.title && r.img.length()) { cover = r.img; break; }
    if (cover.length()) cover.replace("w=200", "w=320");
    drawCover(cover, PAD + 24, y + 50, 256, 256, pfColor(g.pf));
    int tx = PAD + 310;
    cv->fillCircle(tx + 8, y + 74, 7, pfColor(g.pf));
    text(pfName(g.pf), tx + 24, y + 62, F_S, pfColor(g.pf));
    text(g.title, tx, y + 100, F_L, C_TEXT, W - tx - 60);
    if (g.sub.length()) text(g.sub, tx, y + 156, F_M, C_DIM, W - tx - 60);
    if (!live) text(ago(g.last) + (g.min >= 60 ? " · " + String(g.min / 60) + " h jogadas" : ""), tx, y + 156, F_M, C_DIM, W - tx - 60);
  } else {
    text("Nenhum jogo ainda", PAD + 24, y + 60, F_M, C_DIM);
  }
  y += 346;
  text("JOGADOS RECENTEMENTE", PAD, y, F_S, C_DIM);
  y += 30;
  int n = min((int)D.recent.size(), 6), cw = (W - PAD * 2 - 5 * 14) / 6;
  for (int i = 0; i < n; i++) {
    auto& r = D.recent[i];
    int x = PAD + i * (cw + 14);
    drawCover(r.img, x, y, cw, cw - 20, pfColor(r.pf));
    text(r.title, x, y + cw - 12, F_S, C_TEXT, cw);
    text(pfName(r.pf) + " · " + ago(r.last), x, y + cw + 14, F_S, pfColor(r.pf), cw);
  }
}
