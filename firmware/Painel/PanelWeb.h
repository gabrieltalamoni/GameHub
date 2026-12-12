#pragma once
// GameHub Guition — Wi-Fi e servidor HTTP da placa: página de configuração
// (rede GameHub-Painel sem Wi-Fi salvo), captura de tela, status com a
// telemetria de saúde e conexão/reconexão ao Wi-Fi.
// Extraído do Painel.ino sem mudança de comportamento (item 11): incluído
// depois da montagem do quadro e antes de setup()/loop(), no mesmo ponto
// em que o código vivia. Mesmas rotas e textos de antes; nenhuma rota nova.

// ---------------------------------------------------------------------------
//  Wi-Fi e página de configuração
// ---------------------------------------------------------------------------

static WebServer web(80);
static DNSServer dns;
static String scanText;   // redes vistas na última busca (mostradas na página de configuração)

static String htmlEscape(const String& s) {
  String o = s;
  o.replace("&", "&amp;"); o.replace("<", "&lt;"); o.replace(">", "&gt;"); o.replace("\"", "&quot;");
  return o;
}

static void handleRoot() {
  String h = F("<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
               "<title>GameHub Painel</title><style>body{font-family:system-ui;background:#0c1020;color:#eceff4;"
               "max-width:520px;margin:auto;padding:16px}label{display:block;margin:14px 0 4px;color:#8b93a7}"
               "input{width:100%;box-sizing:border-box;padding:12px;border-radius:8px;border:1px solid #2a3350;"
               "background:#151b2c;color:#fff;font-size:16px}button{width:100%;padding:14px;margin-top:18px;border:0;"
               "border-radius:10px;background:#3b82f6;color:#fff;font-size:17px;font-weight:600}</style>"
               "<h2>GameHub Painel</h2><form method=post action=/save>");
  h += "<label>Rede Wi-Fi (2,4 GHz)</label><input name=ssid value=\"" + htmlEscape(cfgS.ssid) + "\">";
  h += String("<label>Senha do Wi-Fi</label><input type=password name=pass placeholder='") +
       (cfgS.pass.length() ? "(salva - deixe vazio para manter)" : "") + "'>";
  h += "<label>Endereço do Raspberry Pi</label><input name=pi value=\"" + htmlEscape(cfgS.pi) + "\" placeholder='gamehub.local'>";
  h += "<label>Servidor reserva (mini PC)</label><input name=pi2 value=\"" + htmlEscape(cfgS.pi2) + "\" placeholder='192.168.3.210'>";
  h += "<p style='color:#8b93a7'>O painel usa o primeiro que responder. Se o Pi estiver desligado, assume a reserva.</p>";
  h += "<label>Brilho da tela (%)</label><input name=bright type=number min=5 max=100 value=" + String(cfgS.bright) + ">";
  h += "<p>Após 15 minutos sem toque, a Guition mostra o relógio com clima. Toque para voltar.</p><p><a href=/ota style='color:#66c0f4'>Atualizar firmware pela rede</a></p>";
  h += String("<label><input type=checkbox name=flip style='width:auto'") + (cfgS.flip ? " checked" : "") + "> Tela de cabeça para baixo</label>";
  h += F("<button>Salvar e reiniciar</button></form>");
  if (scanText.length()) h += "<h3>Redes que o painel enxerga</h3><ul style='color:#8b93a7'>" + scanText + "</ul>"
                            "<p style='color:#8b93a7'>Sinal bom: acima de -70 dBm. Abaixo de -85 a conexão falha.</p>";
  web.send(200, "text/html; charset=utf-8", h);
}

static void handleSave() {
  cfgS.ssid = web.arg("ssid");
  if (web.arg("pass").length()) cfgS.pass = web.arg("pass");
  if (web.arg("pi").length()) cfgS.pi = web.arg("pi");
  if (web.hasArg("pi2")) cfgS.pi2 = web.arg("pi2");
  cfgS.bright = constrain(web.arg("bright").toInt(), 5, 100);
  cfgS.manualBrightScene = D.scenesOk ? D.sceneCurrent : String("");  // manual vence até trocar de cena
  cfgS.flip = web.hasArg("flip");
  saveSettings();
  web.send(200, "text/html; charset=utf-8", "<meta charset=utf-8><p style='font-family:system-ui'>Salvo! O painel vai reiniciar.</p>");
  delay(800);
  ESP.restart();
}

// Foto da tela pelo cabo USB: comando "tela" no serial devolve um BMP em base64
// entre as linhas ===TELA=== e ===FIM=== (para conferir o visual mesmo sem Wi-Fi).
static void serialScreenshot(int s) {
  const int ow = W / s, oh = H / s, row = ow * 3, pad = (4 - row % 4) % 4, size = 54 + (row + pad) * oh;
  std::vector<uint8_t> bmp(size, 0);
  bmp[0] = 'B'; bmp[1] = 'M';
  auto put32 = [&](int off, uint32_t v) { for (int i = 0; i < 4; i++) bmp[off + i] = (v >> (8 * i)) & 255; };
  put32(2, size); put32(10, 54); put32(14, 40); put32(18, ow); put32(22, oh);
  bmp[26] = 1; bmp[28] = 24;
  for (int y = 0; y < oh; y++) {
    uint8_t* line = &bmp[54 + (oh - 1 - y) * (row + pad)];
    for (int x = 0; x < ow; x++) {
      uint16_t c = frame.readPixel(x * s, y * s);
      line[x * 3] = (c & 31) << 3; line[x * 3 + 1] = ((c >> 5) & 63) << 2; line[x * 3 + 2] = (c >> 11) << 3;
    }
  }
  static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  Serial.println("===TELA===");
  char out[77];
  int o = 0;
  for (int i = 0; i < size; i += 3) {
    uint32_t v = bmp[i] << 16 | (i + 1 < size ? bmp[i + 1] << 8 : 0) | (i + 2 < size ? bmp[i + 2] : 0);
    out[o++] = B64[(v >> 18) & 63]; out[o++] = B64[(v >> 12) & 63];
    out[o++] = i + 1 < size ? B64[(v >> 6) & 63] : '=';
    out[o++] = i + 2 < size ? B64[v & 63] : '=';
    if (o >= 76) { out[o] = 0; Serial.println(out); o = 0; }
  }
  if (o) { out[o] = 0; Serial.println(out); }
  Serial.println("===FIM===");
}

// Foto da tela (BMP reduzido) para conferir o visual pelo PC: http://<placa>/tela.bmp?s=2
static void handleScreenshot() {
  int s = constrain(web.arg("s").toInt(), 1, 4);
  if (!web.hasArg("s")) s = 2;
  const int ow = W / s, oh = H / s, row = ow * 3, pad = (4 - row % 4) % 4, size = 54 + (row + pad) * oh;
  uint8_t hdr[54] = {'B', 'M'};
  auto put32 = [&](int off, uint32_t v) { for (int i = 0; i < 4; i++) hdr[off + i] = (v >> (8 * i)) & 255; };
  put32(2, size); put32(10, 54); put32(14, 40); put32(18, ow); put32(22, oh);
  hdr[26] = 1; hdr[28] = 24;
  web.setContentLength(size);
  web.send(200, "image/bmp", "");
  web.sendContent((const char*)hdr, 54);
  std::vector<uint8_t> line(row + pad, 0);
  for (int y = oh - 1; y >= 0; y--) {          // BMP vai de baixo para cima
    for (int x = 0; x < ow; x++) {
      uint16_t c = frame.readPixel(x * s, y * s);
      uint8_t r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
      line[x * 3] = b; line[x * 3 + 1] = g; line[x * 3 + 2] = r;
    }
    web.sendContent((const char*)line.data(), line.size());
  }
}

static void bootMessage(const String& l1, const String& l2 = "") {
  cv->fillScreen(C_BG);
  text("GameHub Painel", W / 2, H / 2 - 80, F_L, C_TEXT, 0, middle_center);
  text(l1, W / 2, H / 2, F_M, C_TEXT, 0, middle_center);
  if (l2.length()) text(l2, W / 2, H / 2 + 50, F_S, C_DIM, 0, middle_center);
  present();
}

// Procura as redes e conecta no aparelho (roteador ou repetidor) com o sinal mais forte.
static void wifiConnect() {
  int n = WiFi.scanNetworks(false, true);
  int best = -1;
  scanText = "";
  for (int i = 0; i < n; i++) {
    Serial.printf("[WIFI] rede '%s' canal %d sinal %d dBm %s\n", WiFi.SSID(i).c_str(), WiFi.channel(i), WiFi.RSSI(i),
                  WiFi.BSSIDstr(i).c_str());
    if (i < 15) scanText += "<li>" + WiFi.SSID(i) + " - " + String(WiFi.RSSI(i)) + " dBm (canal " + String(WiFi.channel(i)) + ")</li>";
    if (WiFi.SSID(i) == cfgS.ssid && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) best = i;
  }
  if (best >= 0) {
    Serial.printf("[WIFI] usando o aparelho mais forte: %s (%d dBm)\n", WiFi.BSSIDstr(best).c_str(), WiFi.RSSI(best));
    uint8_t bssid[6];
    memcpy(bssid, WiFi.BSSID(best), 6);
    int ch = WiFi.channel(best);
    WiFi.scanDelete();
    WiFi.begin(cfgS.ssid.c_str(), cfgS.pass.c_str(), ch, bssid);
  } else {
    Serial.printf("[WIFI] a rede '%s' não apareceu na busca (%d redes vistas)\n", cfgS.ssid.c_str(), n);
    WiFi.scanDelete();
    WiFi.begin(cfgS.ssid.c_str(), cfgS.pass.c_str());
  }
}

static void startWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  if (cfgS.ssid.length()) {
    bootMessage("Conectando ao Wi-Fi", cfgS.ssid);
    WiFi.setHostname("gamehub-painel");
    WiFi.setAutoReconnect(true);
    wifiConnect();
    for (int i = 0; i < 60 && WiFi.status() != WL_CONNECTED; i++) delay(500);
  }
  if (WiFi.status() == WL_CONNECTED) {
    ipText = WiFi.localIP().toString();
    Serial.printf("[WIFI] conectado, IP %s, sinal %d dBm\n", ipText.c_str(), WiFi.RSSI());
    MDNS.begin("gamehub-painel");
    MDNS.addService("http", "tcp", 80);
  } else {
    Serial.println("[WIFI] sem rede, abrindo GameHub-Painel");
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP("GameHub-Painel");
    dns.start(53, "*", WiFi.softAPIP());
    apMode = true;
  }
  configTzTime("<-03>3", "pool.ntp.org", "time.google.com");
}

// Telemetria de saúde para o /api/status: agregados desde o boot e anel de
// amostras recentes. Sem SSID, senha, token ou MAC — só números de operação.
// Amostra: [uptime_s, render_medio_ms, heap_livre, psram_livre, wifi, falhas_pi].
static String healthJson() {
  uint32_t now = millis();
  String j = "{\"uptime_s\":" + String(panelhealth::uptimeSeconds(health)) +
    ",\"boot_count\":" + String(bootCount) +
    ",\"reset_reason\":\"" + panelhealth::resetReasonName(bootResetReason) + "\"" +
    ",\"frames_drawn\":" + String(health.framesDrawn) +
    ",\"frames_skipped\":" + String(health.framesSkipped) +
    ",\"render_ms_avg\":" + String(panelhealth::renderAvgMs(health)) +
    ",\"render_ms_max_window\":" + String(panelhealth::renderMaxWindowMs(health)) +
    ",\"render_ms_max\":" + String(health.renderMaxEverMs) +
    ",\"render_samples\":" + String(health.renderWindowCount) +
    ",\"present_ms_avg\":" + String(panelhealth::presentAvgMs(health)) +
    ",\"present_ms_max\":" + String(health.presentMaxMs) +
    ",\"touches\":" + String(health.touches) +
    ",\"touches_hit\":" + String(health.touchesHit) +
    ",\"touches_miss\":" + String(health.touchesMiss) +
    ",\"touches_ignored\":" + String(health.touchesIgnored) +
    ",\"wifi_connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") +
    ",\"wifi_drops\":" + String(health.wifiDrops) +
    ",\"wifi_reconnects\":" + String(health.wifiReconnects) +
    ",\"wifi_offline_ms\":" + String((uint32_t)panelhealth::wifiOfflineTotalMs(health, now)) +
    ",\"wifi_offline_now_ms\":" + String(panelhealth::wifiOfflineNowMs(health, now)) +
    ",\"panel_fetch_ok\":" + String(panelFetchOkCount) +
    ",\"panel_fetch_fail\":" + String(panelFetchFailCount) +
    ",\"panel_fetch_consecutive_fails\":" + String(netFailCount) +
    ",\"panel_last_ok_age_ms\":" +
      String(panelFetchLastOkAt ? (int32_t)(now - panelFetchLastOkAt) : -1) +
    ",\"heap_free\":" + String(ESP.getFreeHeap()) +
    ",\"heap_free_min\":" + String(health.heapFreeMin) +
    ",\"heap_block_min\":" + String(health.heapBlockMin) +
    ",\"psram_free_min\":" + String(health.psramFreeMin) +
    ",\"psram_block_min\":" + String(health.psramBlockMin) +
    ",\"samples\":[";
  for (int i = 0; i < health.sampleCount; i++) {
    const panelhealth::Sample& sm = panelhealth::sampleAt(health, i);
    if (i) j += ",";
    j += "[" + String(sm.uptimeS) + "," + String(sm.renderAvgMs) + "," +
         String(sm.heapFree) + "," + String(sm.psramFree) + "," +
         String(sm.wifiConnected ? 1 : 0) + "," + String(sm.panelFails) + "]";
  }
  j += "]}";
  return j;
}
