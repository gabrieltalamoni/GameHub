#pragma once
// GameHub Guition — leitura do /api/panel do Pi: parsePanel() preenche um
// PanelData a partir do JSON, nowPi() estima a hora do Pi e
// updateDoorIndicator() resume portões/janelas (somente leitura).
// Extraído do Painel.ino sem mudança de comportamento (item 11): incluído
// depois dos globais de dados (D, incoming, netOk) e antes da rede, no
// mesmo ponto em que o código vivia.

static bool updateDoorIndicator() {
  panelidlealert::Sample samples[16];
  int n = 0;
  for (const auto& d : D.doors) {
    if (n >= 16) break;
    samples[n++] = {d.online, d.open, d.gate};
  }
  bool fresh = dataCurrentNow() && D.homeFresh;
  return panelidlealert::indicatorUpdate(
      panelidlealert::doorIndicator, panelidlealert::countSamples(samples, n), fresh, millis());
}


static long nowPi() {   // hora do Pi, andando com o relógio da placa
  return D.piTime ? D.piTime + (long)((millis() - D.gotAt) / 1000) : (long)time(nullptr);
}

static bool parsePanel(const String& body, PanelData& p) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  p = PanelData();
  p.ok = true;
  p.signature = panelDataSignature(body.c_str(), body.length());
  p.piTime = doc["t"] | 0L;
  p.gotAt = millis();
  long homeAt=doc["home_status"]["at"]|0L;
  p.homeFresh=(doc["home_status"]["ok"]|false) && homeAt>0 && p.piTime>=homeAt && p.piTime-homeAt<=600;
  JsonObject charts=doc["home_charts"];
  p.charts.ok=(charts["version"]|0)==1;
  p.charts.at=charts["at"]|0L;
  for (JsonPair kv : charts["temperatures"].as<JsonObject>()) {
    TempChart item; item.id=kv.key().c_str();
    JsonObject s=kv.value();
    item.series.from=s["from"]|0L; item.series.to=s["to"]|0L; item.series.step=s["step"]|1800;
    for (JsonArray pt : s["points"].as<JsonArray>()) {
      ChartPoint cp; cp.t=pt[0]|0L; cp.has=!pt[1].isNull(); cp.v=cp.has?(pt[1]|NAN):NAN;
      item.series.points.push_back(cp);
    }
    p.charts.temps.push_back(item);
  }
  JsonObject et=charts["energy_today"];
  p.charts.energy.from=et["from"]|0L; p.charts.energy.to=et["to"]|0L; p.charts.energy.step=et["step"]|1800;
  p.charts.energyComplete=et["complete"]|false;
  for (JsonArray pt : et["points"].as<JsonArray>()) {
    ChartPoint cp; cp.t=pt[0]|0L; cp.has=!pt[1].isNull(); cp.v=cp.has?(pt[1]|NAN):NAN;
    p.charts.energy.points.push_back(cp);
  }
  for (JsonObject sensor : doc["temperature_history"]["sensors"].as<JsonArray>()) {
    TemperatureSensor item;
    item.id = sensor["id"] | ""; item.name = sensor["name"] | "";
    for (JsonObject day : sensor["days"].as<JsonArray>())
      item.days.push_back({day["date"] | "", day["min_time"] | "", day["max_time"] | "", day["has_data"] | false,
                          day["min"] | NAN, day["max"] | NAN});
    p.temperatureSensors.push_back(item);
  }
  JsonObject energy = doc["energy_history"];
  p.energyTotal = energy["total_kwh"] | 0.0f;
  p.energyToday = energy["today_kwh"] | 0.0f;
  p.energyCost = energy["total_cost"] | 0.0f;
  p.energyHasData = energy["has_data"] | false;
  p.energyTodayHasData = energy["today_has_data"] | false;
  for (JsonObject device : energy["devices"].as<JsonArray>()) {
    EnergyDevice item;
    item.id = device["id"] | ""; item.name = device["name"] | "";
    item.online = device["online"] | false; item.present = device["present"] | false;
    item.today = device["today"] | 0.0f; item.total = device["total"] | 0.0f;
    item.hasData = device["has_data"] | false; item.todayHasData = device["today_has_data"] | false;
    for (JsonObject day : device["days"].as<JsonArray>())
      item.days.push_back({day["date"] | "", day["kwh"] | 0.0f, day["has_data"] | false});
    p.energyDevices.push_back(item);
  }
  JsonObject w = doc["weather"];
  p.wOk = w["ok"] | false;
  p.wAt = w["at"] | 0L;
  p.cameraConfigured = (doc["camera"]["configured"] | false) && !(doc["camera"]["paused"] | false);
  for (int channel : doc["camera"]["channels"].as<JsonArray>())
    if(channel>=1 && channel<=32) p.cameraChannels.push_back(channel);
  p.city = w["city"] | "";
  p.wTemp = w["now"]["temp"] | NAN;
  p.wText = w["now"]["text"] | "";
  for (JsonObject d : w["days"].as<JsonArray>())
    p.days.push_back({d["date"] | "", d["text"] | "", d["max"] | NAN, d["min"] | NAN, d["rain"] | 0});
  for (JsonObject h : doc["home"].as<JsonArray>()) {
    String k = h["kind"] | "";
    if (k == "temp")
      p.temps.push_back({h["name"] | "", h["online"] | false, h["temp"] | NAN, h["min"] | NAN, h["max"] | NAN,
                         h["hum"] | -1, h["min_at"] | 0L, h["max_at"] | 0L,h["id"]|""});
    else if (k == "window" || k == "gate")
      p.doors.push_back({h["name"] | "", h["online"] | false, h["open"] | false, k == "gate",
                         h["since"] | 0L, h["last_open"] | 0L});
    else if (k == "plug")
      p.plugs.push_back({h["name"] | "", h["online"] | false, h["on"] | false, h["w"] | NAN, h["kwh"] | NAN});
    else if (k == "motion") {
      p.hasMotion = true;
      p.motionOnline=h["online"]|false;
      p.motionName = h["name"] | "";
      p.lastSeen = h["last_seen"] | 0L;
      for (long t : h["today"].as<JsonArray>()) p.motionToday.push_back(t);
    }
  }
  for (JsonObject e : doc["events"].as<JsonArray>())
    p.events.push_back({e["t"] | 0L, e["icon"] | "", e["text"] | "", e["open"] | false});
  JsonObject cob = doc["lights"]["cob"], ws = doc["lights"]["ws"];
  JsonObject ceiling = doc["lights"]["ceiling"];
  p.ceilingConfigured = ceiling["configured"] | false;
  p.ceilingOk = ceiling["ok"] | false;
  p.ceilingOn = ceiling["on"] | false;
  p.ceilingBri = ceiling["bri"] | 0;
  p.cobOk = cob["ok"] | false; p.cobOn = cob["on"] | false; p.cobBri = cob["bri"] | 0;
  p.wsOk = ws["ok"] | false; p.wsOn = ws["on"] | false; p.wsBri = ws["bri"] | 0;
  p.wsR = ws["rgb"][0] | 0; p.wsG = ws["rgb"][1] | 0; p.wsB = ws["rgb"][2] | 0;
  JsonObject party = doc["lights"]["partylight"];
  p.partyConfigured = party["configured"] | false;
  p.partyOk = party["ok"] | false; p.partyOn = party["on"] | false; p.partyBusy = party["busy"] | false;
  p.partyAnim = String(party["pattern"] | "freeze") != "freeze"; p.partyBri = party["bri"] | 0;
  p.partyR = party["rgb"][0] | 0; p.partyG = party["rgb"][1] | 0; p.partyB = party["rgb"][2] | 0;
  p.partyControlsVersion = party["controls_version"] | 0;
  p.partyPattern = party["pattern"] | "freeze"; p.partyErr = party["err"] | "";
  p.partySpeed = party["speed"] | -1;
  p.partyRear = party["rear"].isNull() ? -1 : (party["rear"].as<bool>() ? 1 : 0);
  p.partySound = party["sound"].isNull() ? -1 : (party["sound"].as<bool>() ? 1 : 0);
  p.partyAuracast = party["auracast"].isNull() ? -1 : (party["auracast"].as<bool>() ? 1 : 0);
  p.partyVerified = party["verified"].isNull() ? -1 : (party["verified"].as<bool>() ? 1 : 0);
  p.partyDetected = party["detected"] | 0; p.partyPowerTotal = party["power_total"] | 0;
  p.partyPowerOk = party["power_ok"] | 0; p.partyPowerMissing = party["power_missing"] | 0;
  for (JsonObject li : doc["lights"]["list"].as<JsonArray>()) {
    LightItem item;
    item.id = li["id"] | ""; item.kind = li["kind"] | ""; item.name = li["name"] | "";
    item.configured = li["configured"] | true; item.ok = li["ok"] | false;
    item.on = li["on"] | false;
    item.busy = (li["busy"] | false) || (li["pending"] | false);
    item.bri = li["bri"].isNull() ? -1 : (li["bri"] | 0);
    item.r = li["rgb"][0] | 0; item.g = li["rgb"][1] | 0; item.b = li["rgb"][2] | 0;
    item.canPower = li["caps"]["power"] | true; item.canBri = li["caps"]["bri"] | false;
    item.canColor = li["caps"]["color"] | false; item.canEffects = li["caps"]["effects"] | false;
    // Servidor novo: último estado conhecido vem stale/cache em vez de
    // ok=false imediato; pending = comando em andamento no Pi. Pi antigo
    // não manda nada disso e a placa retém o cache por conta própria
    // (PanelLightState.h).
    item.stale = (li["stale"] | false) || (li["cache"] | false) || (li["cached"] | false);
    item.fails = li["fails"] | 0;
    long at = li["at"] | 0L;
    if (item.stale && !item.busy && at > 0 && p.piTime >= at)
      item.staleAgeS = (int)(p.piTime - at);
    if (item.id.length()) p.lights.push_back(item);
  }
  if (p.lights.empty()) {   // Pi antigo, sem lights.list: monta dos campos fixos
    p.lights.push_back({"cob", "cob", "Mesa · consoles", true, p.cobOk, p.cobOn, false,
                        p.cobBri, 255, 170, 90, true, true, false, false});
    p.lights.push_back({"ws", "ws", "Mesa · PC", true, p.wsOk, p.wsOn, false,
                        p.wsBri, p.wsR, p.wsG, p.wsB, true, true, true, false});
    if (p.ceilingConfigured)
      p.lights.push_back({"ceiling", "ceiling", "LED do teto", true, p.ceilingOk, p.ceilingOn, false,
                          p.ceilingBri, 255, 224, 160, true, true, false, false});
    if (p.partyConfigured)
      p.lights.push_back({"partylight", "partylight", "PartyLight", true, p.partyOk, p.partyOn, p.partyBusy,
                          p.partyBri, p.partyR, p.partyG, p.partyB, true, true, true, true});
    // Campos fixos também podem vir stale/pending no servidor novo.
    JsonObject fixed[4] = {cob, ws, ceiling, party};
    const char* fixedIds[4] = {"cob", "ws", "ceiling", "partylight"};
    for (int i = 0; i < 4; i++)
      for (auto& item : p.lights)
        if (item.id == fixedIds[i]) {
          item.stale = (fixed[i]["stale"] | false) || (fixed[i]["cache"] | false);
          item.busy = item.busy || (fixed[i]["pending"] | false);
          item.fails = fixed[i]["fails"] | 0;
          long at = fixed[i]["at"] | 0L;
          if (item.stale && !item.busy && at > 0 && p.piTime >= at)
            item.staleAgeS = (int)(p.piTime - at);
        }
  }
  for (JsonPair kv : doc["colors"].as<JsonObject>())
    p.colors.push_back({kv.key().c_str(), kv.value()[0] | 0, kv.value()[1] | 0, kv.value()[2] | 0});
  for (JsonObject t : doc["tuya"].as<JsonArray>())
    p.tuya.push_back({t["id"] | "", t["name"] | "", t["on"] | false, t["light"] | false, t["code"] | ""});
  JsonObject pc = doc["pc"];
  p.pcOnline = pc["online"] | false; p.pcWaking = pc["waking"] | false; p.pcName = pc["name"] | "";
  JsonObject monitors = pc["monitors"];
  p.monitorReady = monitors["ready"] | false;
  p.monitorChange = monitors["change"]["id"] | ""; p.monitorState = monitors["change"]["state"] | "";
  p.monitorMessage = monitors["message"] | "";
  if (!p.monitorMessage.length()) p.monitorMessage = monitors["change"]["message"] | "";
  p.monitorExpires = monitors["change"]["expires_at"].as<long>();
  p.monitorRemaining = monitors["remaining_seconds"].isNull() ? max(0L,p.monitorExpires-p.piTime) : monitors["remaining_seconds"].as<float>();
  for (JsonObject preset : monitors["presets"].as<JsonArray>())
    p.monitorPresets.push_back({preset["id"] | "", preset["name"] | "", preset["can_apply"] | false, preset["active"] | false});
  JsonObject scenes = doc["display_scenes"];
  p.scenesOk = scenes["ok"] | false;
  p.scenesRev = scenes["revision"] | 0u;
  p.sceneCurrent = scenes["current"] | ""; p.sceneDefault = scenes["default"] | "";
  p.sceneMode = scenes["mode"] | "auto";
  p.sceneEvent = scenes["event"] | ""; p.sceneSource = scenes["source"] | "";
  for (JsonObject item : scenes["scenes"].as<JsonArray>()) {
    SceneItem scene{item["id"] | "", item["name"] | "", item["layout"] | "", item["enabled"] | false,
                    item["brightness"].isNull() ? -1 : (item["brightness"] | -1), {}};
    for (JsonObject w : item["widgets"].as<JsonArray>())
      scene.widgets.push_back({w["id"] | "", w["widget"] | "", w["col"] | 0, w["row"] | 0,
                               w["w"] | 4, w["h"] | 2});
    p.scenes.push_back(scene);
  }
  p.piRebootReady = doc["system"]["can_reboot"] | false; p.piRebootPending = doc["system"]["pending"] | false;
  p.piToken = doc["system"]["token"] | ""; p.piError = doc["system"]["error"] | "";
  JsonObject metrics = pc["metrics"];
  p.pcMetricsFresh = metrics["available"] | false; p.pcMetricsAt = metrics["sampled_at"] | 0L;
  p.cpuName = metrics["cpu_name"] | ""; p.gpuName = metrics["gpu_name"] | "";
  p.cpuLoad = metrics["cpu_load"] | NAN; p.cpuTemp = metrics["cpu_temp"] | NAN;
  p.gpuLoad = metrics["gpu_load"] | NAN; p.gpuTemp = metrics["gpu_temp"] | NAN;
  p.ramLoad = metrics["ram_load"] | NAN; p.ramUsed = metrics["ram_used_gb"] | NAN; p.ramTotal = metrics["ram_total_gb"] | NAN;
  p.gpuHotspot = metrics["gpu_hotspot"] | NAN; p.gpuFan = metrics["gpu_fan_rpm"] | NAN; p.gpuPower = metrics["gpu_power"] | NAN;
  p.pcRgbOn = pc["rgb"]["on"] | false; p.pcRgbColor = pc["rgb"]["color"] | ""; p.pcRgbBri = pc["rgb"]["bri"] | 0;
  p.tarifa = doc["tarifa"] | 0.0f;
  JsonObject tv = doc["tv"];
  p.tvConfigured = tv["configured"] | false; p.tvPaired = tv["paired"] | false;
  p.tvConnected = tv["connected"] | false; p.tvOn = tv["on"] | false;
  p.tvPowerKnown=tv["on"].is<bool>();
  p.tvApp = tv["app_name"] | ""; p.tvActiveInput = tv["active_input"] | ""; p.tvModel = tv["model"] | ""; p.tvErr = tv["err"] | "";
  p.tvVol = tv["volume"]["level"] | 0; p.tvVolMax = tv["volume"]["max"] | 0; p.tvMuted = tv["volume"]["muted"] | false;
  for (const char* s : tv["inputs"].as<JsonArray>()) p.tvInputs.push_back(s);
  for (const char* s : tv["apps"].as<JsonArray>()) p.tvApps.push_back(s);
  for (JsonObject r : doc["remotes"].as<JsonArray>()) {
    Remote rm{r["hub"] | "", r["id"] | "", r["name"] | "", r["online"] | false, {}};
    for (JsonObject k : r["keys"].as<JsonArray>()) rm.keys.push_back({k["id"] | "", k["name"] | ""});
    p.remotes.push_back(rm);
  }
  p.consoleApi = (doc["console_controls_version"] | 0) == 1;
  p.shutdownApi = (doc["shutdown_controls_version"] | 0) == 1;
  JsonObject shutdown = doc["shutdown"];
  p.shutdownCanStart = shutdown["can_start"] | false;
  JsonObject shutdownJob = shutdown["job"];
  p.shutdownJob = shutdownJob["job_id"] | "";
  p.shutdownMessage = shutdownJob["message"] | "";
  p.shutdownDone = shutdownJob["done"] | false;
  p.shutdownOk = shutdownJob["ok"] | false;
  p.shutdownCanCancel = shutdownJob["can_cancel_pc"] | false;
  for (JsonObject group : shutdown["groups"].as<JsonArray>()) {
    String devices;
    for (const char* name : group["devices"].as<JsonArray>()) {
      if (devices.length()) devices += " · ";
      devices += name;
    }
    p.shutdownGroups.push_back({group["id"] | "", group["name"] | "", devices, group["can_start"] | false, group["can_on"] | false});
  }
  JsonArray shutdownRows = shutdownJob.isNull() ? shutdown["plan"].as<JsonArray>() : shutdownJob["steps"].as<JsonArray>();
  for (JsonObject row : shutdownRows)
    p.shutdownRows.push_back({row["name"] | "", row["mode"] | "", row["state"] | "ready",
                             row["message"] | (row["reason"] | "")});
  if (p.consoleApi) {
    for (const char* id : {"ps5", "xbox"}) {
      JsonObject c = doc["consoles"][id];
      Console item;
      item.id = id;
      item.name = c["name"] | id;
      item.power = c["power"] | "unknown";
      item.err = c["err"] | "";
      item.ready = String(id) == "ps5" ? (c["paired"] | false) : (c["authenticated"] | false);
      item.canWake = c["can_wake"] | false;
      item.canSleep = c["can_sleep"] | false;
      item.busy = c["busy"] | false;
      item.at = c["at"] | 0L;
      p.consoles.push_back(item);
    }
  }
  // Jogando agora/recentes: o Pi sempre publicou playing/recent no
  // /api/panel, mas o parse nunca preenchia — a página Jogos vivia de
  // "Nenhum jogo ainda". Defensivo: sem título não entra, listas curtas.
  for (JsonObject g : doc["playing"].as<JsonArray>()) {
    if (p.playing.size() >= 6) break;
    String title = g["title"] | "";
    if (!title.length()) continue;
    p.playing.push_back({g["pf"] | "", g["name"] | "", title, g["sub"] | "",
                         g["img"] | "", g["last"] | 0L, g["min"] | 0});
  }
  for (JsonObject g : doc["recent"].as<JsonArray>()) {
    if (p.recent.size() >= 6) break;
    String title = g["title"] | "";
    if (!title.length()) continue;
    p.recent.push_back({g["pf"] | "", g["name"] | "", title, g["sub"] | "",
                        g["img"] | "", g["last"] | 0L, g["min"] | 0});
  }
  // Futebol (bloco compacto "football", somente leitura). Pi antigo não
  // publica o bloco: present fica false e a página mostra sem leitura.
  // Campo ausente/nulo vira default honesto (gol/minuto -1, sem placar
  // inventado); partida sem os dois times não entra.
  JsonObject fb = doc["football"];
  if (!fb.isNull()) {
    FootballData& f = p.football;
    f.present = true;
    f.ok = fb["ok"] | false;
    f.at = fb["at"] | 0L;
    f.source = fb["source"] | "";
    if (!fb["age_s"].isNull()) f.ageS = fb["age_s"] | -1;
    else if (f.at > 0 && p.piTime >= f.at) f.ageS = (int)(p.piTime - f.at);
    if (f.ageS < -1) f.ageS = -1;
    auto readMatches = [](JsonArray arr, std::vector<FootballMatch>& out, size_t cap) {
      for (JsonObject m : arr) {
        if (out.size() >= cap) break;
        FootballMatch item;
        item.league = m["league"] | "";
        item.home = m["home"] | "";
        item.away = m["away"] | "";
        item.status = m["status"] | "";
        if (!item.home.length() || !item.away.length()) continue;
        item.homeGoals = m["home_goals"].isNull() ? -1 : constrain(m["home_goals"] | -1, -1, 99);
        item.awayGoals = m["away_goals"].isNull() ? -1 : constrain(m["away_goals"] | -1, -1, 99);
        item.minute = m["minute"].isNull() ? -1 : constrain(m["minute"] | -1, -1, 130);
        item.start = m["start"] | 0L;
        item.favorite = m["favorite"] | false;
        out.push_back(item);
      }
    };
    readMatches(fb["live"].as<JsonArray>(), f.live, 6);
    readMatches(fb["next"].as<JsonArray>(), f.next, 8);
    readMatches(fb["recent"].as<JsonArray>(), f.recent, 8);
    JsonObject standings = fb["standings"];
    f.standingsLeague = standings["league"] | "";
    for (JsonObject row : standings["rows"].as<JsonArray>()) {
      if (f.standings.size() >= 10) break;
      String team = row["team"] | "";
      if (!team.length()) continue;
      f.standings.push_back({max(0, row["pos"] | 0), team,
                             max(0, row["points"] | 0), max(0, row["played"] | 0)});
    }
    JsonObject notification = fb["notification"];
    if (!notification.isNull()) {
      f.notification = notification["text"] | "";
      f.notificationAt = notification["at"] | 0L;
    }
  }
  // Fase 1: energia estimada e luz adaptativa (somente leitura). Pi
  // antigo não publica os blocos: present fica false e a Casa mostra
  // "sem leitura". Valores fora da faixa são cortados, não exibidos crus.
  JsonObject ee = doc["energy_estimate"];
  if (!ee.isNull()) {
    Phase1Data& ph = p.phase1;
    ph.energyPresent = true;
    auto nonNeg = [](float v, float cap) {
      return isfinite(v) && v > 0 ? min(v, cap) : 0.0f;
    };
    ph.wattsNow = nonNeg(ee["watts_now"] | 0.0f, 100000.0f);
    ph.todayKwh = nonNeg(ee["today_kwh"] | 0.0f, 100000.0f);
    ph.monthKwh = nonNeg(ee["month_kwh"] | 0.0f, 1000000.0f);
    ph.sessionKwh = nonNeg(ee["session_kwh"] | 0.0f, 100000.0f);
  }
  JsonObject ad = doc["adaptive_lights"];
  if (!ad.isNull()) {
    Phase1Data& ph = p.phase1;
    ph.adaptivePresent = true;
    ph.adaptiveEnabled = ad["enabled"] | false;
    ph.adaptiveObserveOnly = ad["observe_only"] | true;
    ph.adaptiveNight = ad["night_mode"] | false;
    ph.adaptivePaused = ad["paused"] | false;
    ph.adaptiveBri = ad["target_bri"].isNull() ? -1 : (ad["target_bri"] | -1);
    ph.adaptiveTempK = ad["target_temp_k"] | 0;
  }
  return true;
}
