#pragma once
// GameHub Guition — rede com o Pi em tarefas próprias: fila de comandos,
// feedback de comando pendente, HTTP (GET/POST/bytes), resolução do servidor
// (primário/reserva) e as tarefas commandTask/netTask. A tela nunca espera
// o Pi: comandos e buscas rodam fora da tarefa de desenho.
// Extraído do Painel.ino sem mudança de comportamento (item 11): incluído
// depois de PanelParse.h, no mesmo ponto em que o código vivia. A E/S da
// atualização de arte (PanelAssetUpdateIo.h) continua incluída mais abaixo,
// como antes; aqui ficam só as declarações que ela completa.
// Eventos por long-polling e token de comando: lógica pura em
// PanelEvents.h; o token real, quando provisionado, vive em
// PanelSecrets.h (fora do Git — ver PanelSecrets.example.h).
#if __has_include("PanelSecrets.h")
#include "PanelSecrets.h"
#endif
#ifndef GAMEHUB_COMMAND_TOKEN
#define GAMEHUB_COMMAND_TOKEN ""
#endif

// ---------------------------------------------------------------------------
//  Rede: tarefa própria (a tela nunca espera o Pi)
// ---------------------------------------------------------------------------

static std::vector<Cmd> cmdQueue;
static std::vector<String> imgWanted;
static std::vector<ImgBytes> imgReady;      // baixadas, esperando a tela decodificar
static volatile bool fetchNow = true;
static volatile bool commandBusy = false;
// Canal de eventos: globais e helpers (serverAliveNow/dataCurrentNow)
// vivem no Painel.ino, antes de PanelParse.h, para todas as telas usarem.
static String commandFeedback;
static volatile int customSaveResult = 0;  // widgets: 1 salvo, 2 conflito de revisão, 3 recusado
static String activeConsoleJob;
// Atualização da arte do cartão em duas fases (PanelAssetUpdateIo.h, incluído
// depois da biblioteca 2.6): estado visível nas Configurações e no status.
static panelasset::Machine assetUpdate;
static volatile bool assetUpdateRequested = false;
static void requestAssetUpdate();
static void restartForAssetApply();
static bool assetUpdateDownload();
static void assetUpdateBootApply();
static String activeJobStatusPath = "/api/consoles/jobs/";
static uint32_t consoleJobStarted = 0, lastConsoleJobPoll = 0;

static panelbrightness::Controller brightCtl;
static String brightSceneKey;      // id/brilho da cena já reconciliados
static bool brightSceneKnown = false;

// Brilho da tela (PanelBrightness.h): cena atual, descanso e manual.
// Chamado a cada volta do laço; a rampa avança sem bloquear toque/render.
static void updateBrightness() {
  // Pi fora do ar: mantém o último brilho de cena conhecido, sem limpar o
  // manual nem saltar para o configurado por uma falha de rede.
  static int lastScenePct = -1;
  int scenePct = lastScenePct;
  String key = brightSceneKey;
  if (D.scenesOk) {
    scenePct = -1;
    for (const auto& sc : D.scenes)
      if (sc.id == D.sceneCurrent) { scenePct = sc.brightness; break; }
    lastScenePct = scenePct;
    key = D.sceneCurrent + "/" + String(scenePct);
  }
  bool sceneChanged = brightSceneKnown && key != brightSceneKey;
  if (!brightSceneKnown && D.scenesOk) {
    // Primeira cena conhecida após ligar: se o manual foi ajustado nela
    // (Configurações salva e reinicia), ele continua vencendo.
    brightSceneKnown = true;
    if (cfgS.manualBrightScene.length() && cfgS.manualBrightScene == D.sceneCurrent)
      panelbrightness::setManual(brightCtl, cfgS.bright);
  }
  if (sceneChanged && cfgS.manualBrightScene.length()) {
    cfgS.manualBrightScene = "";   // troca de cena encerra o manual guardado
    saveSettings();
  }
  brightSceneKey = key;
  long now = nowPi();
  int hour = -1;
  if (now > 1700000000L) { time_t tt = (time_t)now; struct tm lt; localtime_r(&tt, &lt); hour = lt.tm_hour; }
  panelbrightness::update(brightCtl, cfgS.bright, scenePct, sceneChanged, idleClock, hour);
  int pwm = panelbrightness::tick(brightCtl, millis());
  if (pwm >= 0) display.setBrightness((uint8_t)pwm);
}

// Confirmação visual (PanelFeedback.h): destaque do botão tocado e selo de
// comando pendente. Só a tarefa da tela mexe aqui; sendCommand() roda nela.
static panelfeedback::Press pressMark;
static panelfeedback::Pending pendingMark;
static uint32_t genericSeqCounter = 0, pendingMarkSeq = 0;
static std::vector<uint32_t> genericDone;   // seqs genericos concluidos (mutex)
static Tab pendingTab = T_HOME;              // selo só aparece na tela do comando
static panelfeedback::Rect lastPressedRect;  // botão do toque atual
static uint32_t lastPressedAt = 0;
static bool pendingAwaitData = false;        // comando acabou; falta o estado seguinte
static uint32_t pendingDataVer = 0, pendingDotsAt = 0;

static void feedback(const String& message) {
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  commandFeedback = message;
  xSemaphoreGive(dataMutex);
}

static bool commandsAllowedNow() {
  // Offline gracioso: estado em cache não comanda nada; o comando não é
  // guardado para depois (a casa pode ter mudado quando o Pi voltar).
  // Frescor: /api/panel recente OU long-polling provando que nada mudou
  // desde a última leitura (reserva de 45 s não bloqueia comando à toa).
  if (paneloffline::commandsAllowed(offlineTracker, WiFi.status() == WL_CONNECTED,
                                    serverAliveNow(), dataCurrentNow()))
    return true;
  feedback(offlineTracker.cause == paneloffline::Cause::Wifi
               ? "Sem Wi-Fi. O comando não foi guardado."
               : "Sem conexão atual com o Pi. O comando não foi guardado.");
  return false;
}

// Resultado de comando de luz para a tarefa da tela (PanelLightState.h).
static void pushLightResult(uint32_t seq, const String& id, int outcome,
                            const String& message = "") {
  if (!id.length()) return;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  lightResults.push_back({seq, id, outcome, message});
  xSemaphoreGive(dataMutex);
}

// Comando de uma luz específica: entra na fila mesmo com outra luz lenta
// em andamento (antes o segundo toque era recusado com "aguarde"), e um
// comando novo para a mesma luz substitui o pendente ainda não enviado.
// O retorno otimista/selo é do registro em PanelLightState.h, sem o selo
// global de comando pendente.
static bool sendLightQueued(const String& body, const String& id, uint32_t seq) {
  if (!commandsAllowedNow()) return false;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  for (auto& queued : cmdQueue) {
    if (queued.lightId == id) {   // coalesce na fila: só o valor final sai
      queued.body = body;
      queued.seq = seq;
      queued.queuedAt = millis();
      commandBusy = true;
      xSemaphoreGive(dataMutex);
      return true;
    }
  }
  if (cmdQueue.size() >= 8) {
    xSemaphoreGive(dataMutex);
    feedback("Muitos comandos de luz na fila. Aguarde um instante.");
    return false;
  }
  commandBusy = true;
  cmdQueue.push_back({"/api/lights", body, millis(), seq, id});
  xSemaphoreGive(dataMutex);
  return true;
}

static bool sendCommand(const String& path, const String& body) {
  if (!commandsAllowedNow()) return false;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  // Luzes (cena/tudo) também enfileiram atrás de uma luz lenta; os demais
  // comandos continuam um por vez, como sempre.
  bool queueable = path == "/api/lights" && cmdQueue.size() < 8;
  if ((!cmdQueue.empty() || commandBusy) && !queueable &&
      path != "/api/shutdown/cancel-pc") {
    xSemaphoreGive(dataMutex);
    feedback("Aguarde a operação em andamento.");
    return false;
  }
  commandBusy = true;
  uint32_t seq = ++genericSeqCounter;
  cmdQueue.push_back({path, body, millis(), seq, ""});
  xSemaphoreGive(dataMutex);
  // Selo "enviando…" no botão tocado até o estado seguinte confirmar. Jobs
  // longos (console/desligamento) ganham o timeout do acompanhamento deles.
  uint32_t timeout = path == "/api/shutdown/jobs" ? 185000
                     : path == "/api/consoles/jobs" ? 100000
                                                    : panelfeedback::PENDING_MS;
  panelfeedback::Rect rect = lastPressedRect;
  if (rect.w <= 0 || millis() - lastPressedAt > 2000)
    rect = {SCREEN_W / 2 - 110, H - 168, 220, 48};   // sem botão: selo no rodapé
  // Comando enfileirado atrás de outro não rouba o selo do que já está
  // em andamento; o dele aparece no estado/toast quando sair.
  if (!pendingMark.active) {
    pendingMarkSeq = seq;
    panelfeedback::startPending(pendingMark, rect, millis(), timeout);
    pendingTab = tab;
    pendingAwaitData = false;
    pendingDotsAt = millis();
  }
  fetchNow = true;
  return true;
}

static String piBase() {
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  String ip = cfgS.piIp;
  xSemaphoreGive(dataMutex);
  return "http://" + ip + ":8080";
}

static String resolveHost(const String& host) {
  if (!host.length()) return "";
  if (host.endsWith(".local")) {
    IPAddress ip = MDNS.queryHost(host.substring(0, host.length() - 6), 2000);
    return ip != IPAddress((uint32_t)0) ? ip.toString() : String("");
  }
  IPAddress ip;
  if (ip.fromString(host)) return host;
  return WiFi.hostByName(host.c_str(), ip) ? ip.toString() : String("");
}

// Sonda rápida: só troca de servidor quando o outro realmente responde /api/panel.
static bool probeServer(const String& ip, uint32_t timeoutMs) {
  if (!ip.length()) return false;
  WiFiClient c;
  if (!c.connect(ip.c_str(), 8080, timeoutMs)) { c.stop(); return false; }
  c.print(String("GET /api/panel HTTP/1.1\r\nHost: ") + ip +
          "\r\nX-GameHub-Panel: guition\r\nConnection: close\r\n\r\n");
  uint32_t until = millis() + timeoutMs;
  while (millis() < until && !c.available()) delay(10);
  String line;
  if (c.available()) line = c.readStringUntil('\n');
  c.stop();
  return line.startsWith("HTTP/1.1 200") || line.startsWith("HTTP/1.0 200");
}

// Servidor ativo: o primário (Pi) tem prioridade; se não responder, a reserva
// (mini PC) assume. cfgS.piIp guarda sempre o IP que está no ar, então o painel
// nunca fica sem servidor enquanto um dos dois estiver ligado.
static void resolvePi() {
  const String* hosts[2] = { &cfgS.pi, &cfgS.pi2 };
  String* last[2] = { &cfgS.piIp, &cfgS.piIp2 };
  for (int i = 0; i < 2; i++) {
    String ip = resolveHost(*hosts[i]);
    if (!ip.length()) ip = *last[i];   // nome não resolveu: tenta o último IP conhecido
    if (!ip.length() || !probeServer(ip, 1500)) continue;
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    *last[i] = ip;
    cfgS.piIp = ip;
    xSemaphoreGive(dataMutex);
    Serial.printf("[REDE] servidor %d ativo: %s\n", i + 1, ip.c_str());
    return;
  }
  Serial.println("[REDE] nenhum servidor respondeu");
}

static bool httpGet(const String& path, String& out) {
  HTTPClient http;
  http.setTimeout(6000);
  http.setConnectTimeout(3000);
  if (!http.begin(piBase() + path)) return false;
  http.addHeader(panelevents::PANEL_HEADER, panelevents::PANEL_ID);
  int code = http.GET();
  if (code == 200) out = http.getString();
  http.end();
  return code == 200;
}

// Devolve 0 falha, 1 confirmado/final ok, 2 aceito aguardando confirmação
// (servidor novo: accepted sem confirmed; o BLE segue no Pi e quem
// confirma é o estado seguinte). Comando de luz (lightId) não usa o
// feedback genérico: sucesso é silencioso e falha vira reversão com toast
// no registro otimista (PanelLightState.h).
static int httpPost(const String& path, const String& body,
                    const String& lightId = "", String* outMessage = nullptr) {
  HTTPClient http;
  bool jobRequest = path == "/api/consoles/jobs" || path == "/api/shutdown/jobs";
  // Luz: servidor novo responde aceito na hora; servidor antigo pode
  // segurar no BLE, mas 28 s limita a fila (o timeout do pendente é 30 s).
  http.setTimeout((jobRequest || path == "/api/shutdown/cancel-pc") ? 8000
                  : lightId.length() ? 28000 : 45000);
  http.setConnectTimeout(3000);
  if (!http.begin(piBase() + path)) {
    if (outMessage) *outMessage = "Não foi possível contatar o Pi.";
    if (!lightId.length()) feedback("Não foi possível contatar o Pi.");
    return 0;
  }
  http.addHeader("Content-Type", "application/json");
  http.addHeader(panelevents::PANEL_HEADER, panelevents::PANEL_ID);
  if (panelevents::shouldSendToken(GAMEHUB_COMMAND_TOKEN))
    http.addHeader(panelevents::TOKEN_HEADER, GAMEHUB_COMMAND_TOKEN);
  int code = http.POST(body);
  String reply = code > 0 ? http.getString() : "";
  http.end();
  if (code != 200) {
    if (path == "/api/display/scenes/widgets") {
      // 409 = o Pi mudou desde a leitura: nada foi sobrescrito. A tela fecha
      // a edição ao consumir o retorno e recarrega na próxima leitura.
      customSaveResult = code == 409 ? 2 : 3;
      feedback(code == 409 ? "A cena mudou no Pi. Edição fechada para recarregar; tente de novo."
                           : "O Pi recusou os widgets. Nada foi salvo.");
      return 0;
    }
    if (path == "/api/pc/monitors" && reply.length()) {
      JsonDocument failure;
      if (!deserializeJson(failure,reply) && failure["message"].is<const char*>()) {
        feedback(failure["message"].as<String>());
        return 0;
      }
    }
    if (outMessage) *outMessage = "Resultado não confirmado.";
    if (!lightId.length())
      feedback("Resultado não confirmado. Confira o aparelho antes de repetir.");
    return 0;
  }
  JsonDocument filter, response;
  filter["ok"] = true;
  filter["accepted"] = true;
  filter["confirmed"] = true;
  filter["status"] = true;
  filter["message"] = true;
  filter["job_id"] = true;
  filter["remote_result"]["ok"] = true;
  filter["remote_result"]["message"] = true;
  filter["tuya"]["err"] = true;
  filter["state"]["cob"]["err"] = true;
  filter["state"]["ws"]["err"] = true;
  if (deserializeJson(response, reply, DeserializationOption::Filter(filter))) {
    if (outMessage) *outMessage = "Resposta do servidor ilegível.";
    if (!lightId.length()) feedback("A resposta do servidor não pôde ser interpretada.");
    return 0;
  }
  bool ok = true;
  String message = response["message"] | "";
  if (!response["ok"].isNull()) ok = response["ok"].as<bool>();
  if (!response["remote_result"].isNull()) {
    ok = response["remote_result"]["ok"] | false;
    message = response["remote_result"]["message"] | "";
  }
  JsonDocument request;
  deserializeJson(request, body);
  String deviceError = response["tuya"]["err"] | "";
  if (!request["tuya"].isNull() && deviceError.length()) { ok = false; message = deviceError; }
  if (jobRequest && response["ok"].isNull()) {
    ok = false; message = "Resposta incompleta: resultado não confirmado.";
  }
  if (jobRequest && ok) {
    String id = response["job_id"] | "";
    bool valid = id.length() >= 16 && id.length() <= 80;
    for (size_t i = 0; i < id.length(); i++) if (!isalnum((unsigned char)id[i]) && id[i] != '-' && id[i] != '_') valid = false;
    if (!valid) { ok = false; message = "O resultado não pôde ser acompanhado."; }
    else {
      activeConsoleJob = id; consoleJobStarted = millis(); lastConsoleJobPoll = 0;
      activeJobStatusPath = path + "/";
      message = path == "/api/shutdown/jobs" ? "Desligamento em andamento..." : "Pedido enviado. Aguardando o console...";
    }
  }
  if (!ok && !message.length()) message = "O servidor recusou o comando.";
  if (path == "/api/display/scenes/widgets") customSaveResult = ok ? 1 : 3;
  // Aceite rápido do servidor novo (accepted/confirmed; status como
  // sinônimo defensivo). Servidor antigo não manda os campos: ok final.
  bool accepted = response["accepted"] | false;
  bool confirmed = response["confirmed"] | false;
  String status = response["status"] | "";
  if (status == "accepted" || status == "pending") accepted = true;
  if (status == "confirmed" || status == "done") confirmed = true;
  if (outMessage) *outMessage = message;
  if (accepted && !confirmed) {
    if (!lightId.length() && message.length()) feedback(message);
    // ok=true: aceite assíncrono (aguardando). ok=false: confirmação
    // síncrona falhou (cob/ceiling) — reverte já, sem aguardar 45 s.
    return ok ? 2 : 3;
  }
  if (confirmed) ok = true;
  if (!lightId.length() && message.length()) feedback(message);
  return ok ? 1 : 0;
}

static bool httpBytes(const String& path, uint8_t*& buf, size_t& len) {
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(piBase() + path)) return false;
  http.addHeader(panelevents::PANEL_HEADER, panelevents::PANEL_ID);
  bool mosaic=path=="/api/camera/mosaic.jpg";
  const char* cameraHeaders[]={"X-Camera-Refreshing","X-Camera-Refresh-In","X-Snapshot-At"};
  if(mosaic)http.collectHeaders(cameraHeaders,3);
  bool ok = false;
  int code=http.GET();
  if(mosaic) {
    cameraPreparing=http.header("X-Camera-Refreshing")=="1";
    float seconds=http.header("X-Camera-Refresh-In").toFloat();
    cameraWaitMs=cameraPreparing?2000:(uint32_t)(constrain(seconds,2.0f,30.0f)*1000);
    if(!seconds && !cameraPreparing)cameraWaitMs=30000;
    if(code==200)cameraSnapshotAt=http.header("X-Snapshot-At").toInt();
  }
  if (code == 200) {
    int n = http.getSize();
    if (n > 0 && n < 400000) {
      buf = (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
      if (buf) {
        WiFiClient* s = http.getStreamPtr();
        size_t got = 0;
        uint32_t t0 = millis();
        while (got < (size_t)n && millis() - t0 < 8000) {
          int a = s->available();
          if (a > 0) got += s->readBytes(buf + got, min((size_t)a, (size_t)n - got));
          else delay(2);
        }
        ok = got == (size_t)n;
        len = got;
        if (!ok) { free(buf); buf = nullptr; }
      }
    }
  }
  http.end();
  return ok;
}

// Comandos lentos e suas confirmações têm um único consumidor.
static void commandTask(void*) {
  for (;;) {
    if (panelOta.uploading) { delay(100); continue; }
    if (WiFi.status() != WL_CONNECTED) {
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      if (!cmdQueue.empty()) {
        for (const auto& queued : cmdQueue)
          if (queued.lightId.length())
            lightResults.push_back({queued.seq, queued.lightId, 3,
                                    "Conexão perdida; comando descartado."});
        cmdQueue.clear(); commandBusy = activeConsoleJob.length() > 0;
        commandFeedback = "Conexão perdida: comando pendente descartado.";
      }
      xSemaphoreGive(dataMutex);
      delay(500); continue;
    }
    // Atualização da arte pedida no painel: baixa e valida aqui, sem travar
    // a tela. O cartão só é escrito no próximo boot, antes do Wi-Fi.
    if (assetUpdateRequested) {
      assetUpdateRequested = false;
      assetUpdateDownload();
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      commandBusy = !cmdQueue.empty() || activeConsoleJob.length() > 0;
      xSemaphoreGive(dataMutex);
      fetchNow = true;
      continue;
    }
    // 1) comandos pendentes (fila: várias luzes podem esperar uma lenta)
    Cmd c;
    bool has = false;
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    if (!cmdQueue.empty()) { c = cmdQueue.front(); cmdQueue.erase(cmdQueue.begin()); has = true; }
    xSemaphoreGive(dataMutex);
    if (has) {
      // Luz enfileirada atrás de outra lenta não expira em 12 s: o limite
      // dela é o timeout do pendente (reversão com aviso na tela).
      uint32_t expiry = c.lightId.length() ? 60000 : 12000;
      if (millis() - c.queuedAt > expiry) {
        if (c.lightId.length())
          pushLightResult(c.seq, c.lightId, 3, "Comando expirado na fila.");
        else
          feedback("Comando expirado e descartado.");
      } else {
        pushLightResult(c.seq, c.lightId, 0);   // começou: relógio da resposta
        String message;
        int outcome = httpPost(c.path, c.body, c.lightId, &message);
        if (c.lightId.length())
          pushLightResult(c.seq, c.lightId,
                          outcome == 2 ? 1 : outcome == 1 ? 2 : 3, message);
        else if (c.seq && c.path != "/api/consoles/jobs" &&
                 c.path != "/api/shutdown/jobs") {
          xSemaphoreTake(dataMutex, portMAX_DELAY);
          genericDone.push_back(c.seq);
          xSemaphoreGive(dataMutex);
        }
      }
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      commandBusy = !cmdQueue.empty() || activeConsoleJob.length() > 0;
      xSemaphoreGive(dataMutex);
      fetchNow = true;
      continue;
    }

    // Acompanhamento sem bloquear as leituras: nenhuma repetição do POST.
    if (activeConsoleJob.length() && millis() - lastConsoleJobPoll > 1000) {
      lastConsoleJobPoll = millis();
      String body;
      if (httpGet(activeJobStatusPath + activeConsoleJob, body)) {
        JsonDocument result;
        if (!deserializeJson(result, body) && (result["done"] | false)) {
          feedback(result["message"] | ((result["ok"] | false) ? "Operação concluída" : "Resultado não confirmado"));
          activeConsoleJob = "";
      xSemaphoreTake(dataMutex, portMAX_DELAY);
          commandBusy = !cmdQueue.empty();
          xSemaphoreGive(dataMutex);
          fetchNow = true;
        }
      }
    }
    if (activeConsoleJob.length() && millis() - consoleJobStarted > (activeJobStatusPath == "/api/shutdown/jobs/" ? 180000 : 95000)) {
      feedback("Resultado não confirmado. Confira os aparelhos antes de repetir.");
      activeConsoleJob = "";
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      commandBusy = !cmdQueue.empty();
      xSemaphoreGive(dataMutex);
      fetchNow = true;
    }
    delay(50);
  }
}

static void netTask(void*) {
  uint32_t lastFetch = 0, lastResolve = 0;
  int fails = 0;
  for (;;) {
    if(panelOta.uploading) { delay(100); continue; }
    if (WiFi.status() != WL_CONNECTED) {
      netOk = false; netErr = "Sem Wi-Fi";
      delay(500); continue;
    }
    if (millis() - lastResolve > 300000 || (fails >= 3 && millis() - lastResolve > 20000)) {
      lastResolve = millis();
      resolvePi();
    }
    // 2) resumo do Pi: na hora após comando/evento; reserva periódica de
    // 45 s com o canal de eventos são, 5 s sem ele (comportamento de hoje).
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    bool monitorFast = D.monitorState=="preview" || D.monitorState=="applying" || D.monitorState=="starting" || D.monitorState=="confirm";
    xSemaphoreGive(dataMutex);
    if (fetchNow || millis() - lastFetch > panelevents::reserveMs(eventsHealthy, monitorFast)) {
      fetchNow = false;
      lastFetch = millis();
      String body;
      PanelData p;
      if (httpGet("/api/panel", body) && parsePanel(body, p)) {
        fails = 0; netFailCount = 0;
        panelFetchOkCount++; panelFetchLastOkAt = millis();
        xSemaphoreTake(dataMutex, portMAX_DELAY);
        incoming = std::move(p);
        dataVer++;
        xSemaphoreGive(dataMutex);
        if (!netOk) {   // guarda o IP que funcionou
          prefs.begin("painel", false); prefs.putString("piip", cfgS.piIp); prefs.end();
        }
        netOk = true;
      } else {
        fails++; netFailCount = fails; panelFetchFailCount++;
        if (fails >= paneloffline::FAILS_TO_OFFLINE) netOk = false;
        netErr = "Servidor não respondeu (" + cfgS.piIp + ")";
      }
    }
    // 3) uma capa por vez
    String want;
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    if (!imgWanted.empty()) { want = imgWanted.front(); imgWanted.erase(imgWanted.begin()); }
    xSemaphoreGive(dataMutex);
    if (want.startsWith("/api/camera/") && (idleClock || tab!=T_CAMERAS)) { cameraPending=false; continue; }
    if (want.length()) {
      uint8_t* buf = nullptr;
      size_t len = 0;
      bool ok = httpBytes(want, buf, len);
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      imgReady.push_back({want, ok ? buf : nullptr, ok ? len : 0});
      xSemaphoreGive(dataMutex);
      continue;
    }
    delay(50);
  }
}

// Uma espera de long-polling em socket cru, para poder abortar no meio se
// comando ou OTA começar (prioridade deles sobre o canal de eventos).
// Leitura livre: sem token, como todo GET.
static panelevents::Outcome eventsWaitOnce(long since, long& version) {
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  String ip = cfgS.piIp;
  xSemaphoreGive(dataMutex);
  if (!ip.length()) return panelevents::Outcome::Failed;
  WiFiClient c;
  if (!c.connect(ip.c_str(), 8080, 3000)) { c.stop(); return panelevents::Outcome::Failed; }
  c.printf("GET /api/events/wait?since=%ld&timeout=%d HTTP/1.1\r\nHost: %s\r\n"
           "X-GameHub-Panel: guition\r\nConnection: close\r\n\r\n",
           since, panelevents::WAIT_TIMEOUT_S, ip.c_str());
  String resp;
  uint32_t deadline = millis() + (panelevents::WAIT_TIMEOUT_S + 4) * 1000;
  while ((int32_t)(millis() - deadline) < 0) {
    if (panelOta.uploading || commandBusy) { c.stop(); return panelevents::Outcome::Aborted; }
    while (c.available()) {
      char ch = (char)c.read();
      if (resp.length() < 1024) resp += ch;
    }
    if (!c.connected() && !c.available()) break;
    delay(20);
  }
  c.stop();
  if (!resp.startsWith("HTTP/1.1 200") && !resp.startsWith("HTTP/1.0 200"))
    return panelevents::Outcome::Failed;   // Pi antigo (404) entra no recuo
  bool changed = false;
  if (!panelevents::parseWait(resp.c_str(), version, changed))
    return panelevents::Outcome::Failed;
  return changed ? panelevents::Outcome::Changed : panelevents::Outcome::Timeout;
}

// Canal de eventos: versão nova -> fetchNow (a netTask busca /api/panel já,
// como após comando). Falha -> recuo crescente e reserva volta a 5 s; o
// selo offline só declara com os dois canais falhando (PanelOffline.h).
static void eventsTask(void*) {
  panelevents::Tracker tracker;
  for (;;) {
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    bool queued = !cmdQueue.empty();
    xSemaphoreGive(dataMutex);
    if (!panelevents::shouldWait(tracker, millis(), WiFi.status() == WL_CONNECTED,
                                 panelOta.uploading, commandBusy || queued)) {
      delay(100);
      continue;
    }
    long version = tracker.seen;
    panelevents::Outcome outcome = eventsWaitOnce(tracker.seen, version);
    bool fetch = panelevents::onResult(tracker, outcome, version, millis());
    eventsHealthy = tracker.healthy;
    eventsAliveAt = tracker.aliveAt;
    eventsLastOkAt = tracker.lastOkAt;
    if (fetch) fetchNow = true;
    if (outcome == panelevents::Outcome::Changed ||
        outcome == panelevents::Outcome::Timeout)
      delay(50);
  }
}
