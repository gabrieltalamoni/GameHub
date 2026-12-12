// GameHub Painel - painel secundário para a Guition JC8012P4A1 (ESP32-P4, 10.1")
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Não busca nada na internet: lê o resumo do Raspberry Pi (/api/panel) a cada
// poucos segundos e manda para ele os mesmos comandos do celular (/api/lights,
// /api/pc). Tela e toque reaproveitam a porta Guition do MiSTer Monitor
// (https://github.com/chipster6502/MiSTer_monitor, GPL-3.0).
//
// Configuração (Wi-Fi e endereço do Pi) fica na memória da placa (NVS). Sem
// Wi-Fi configurado, a placa abre a rede "GameHub-Painel" com uma página para
// preencher.

#include "board_hal.h"
#include "Model.h"
#include "PanelOta.h"
#include "PanelDirty.h"
#include "PanelFeedback.h"
#include "PanelBrightness.h"
#include "PanelSceneEvent.h"
#include "PanelCustomEdit.h"
#include "PanelLightGrid.h"
#include "PanelOffline.h"
#include "PanelIdleAlert.h"
#include "PanelHealth.h"
#include "PanelAssetUpdate.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <esp_cache.h>
#include <esp_system.h>  // esp_reset_reason() p/ telemetria
#include <time.h>
#include <sys/time.h>
#include <functional>
#include <vector>

// ---------------------------------------------------------------------------
//  Configuração
// ---------------------------------------------------------------------------

struct Settings {
  String ssid, pass;
  String pi = "gamehub.local";   // nome ou IP do Raspberry Pi (primário)
  String piIp = "192.168.3.107"; // IP do servidor que está no ar
  String pi2 = "192.168.3.210";  // reserva: mini PC
  String piIp2 = "";             // último IP da reserva que funcionou
  int    bright = 80;            // % (manual/configurado)
  String manualBrightScene;      // cena em que o manual foi ajustado (vence até trocar de cena)
  bool   flip = false;
  bool   panelV2 = true;
  bool   ui26 = true;              // interface 2.6 (false = Home 2.5 de retorno)
} cfgS;

static Preferences prefs;
static PanelOta panelOta;
static Tab tab = T_HOME;
static constexpr uint32_t IDLE_CLOCK_MS = 15UL * 60UL * 1000UL;
static bool idleClock = false;
static uint32_t lastInteractionAt = 0;
static LGFX_Sprite* cameraSprite = nullptr;
static int cameraSelected = 1;
static String cameraRequestedPath, cameraMessage;
static bool cameraPending = false;
static uint32_t cameraRequestedAt = 0, cameraImageAt = 0;
static uint32_t cameraWaitMs = 2000;
static bool cameraPreparing = false;
static long cameraSnapshotAt = 0;


static void loadSettings() {
  prefs.begin("painel", true);
  cfgS.ssid    = prefs.getString("ssid", "");
  cfgS.pass    = prefs.getString("pass", "");
  cfgS.pi      = prefs.getString("pi", cfgS.pi);
  cfgS.piIp    = prefs.getString("piip", cfgS.piIp);
  cfgS.pi2     = prefs.getString("pi2", cfgS.pi2);
  cfgS.piIp2   = prefs.getString("piip2", cfgS.piIp2);
  cfgS.bright  = prefs.getInt("bright", cfgS.bright);
  cfgS.manualBrightScene = prefs.getString("brightScene", "");
  cfgS.flip    = prefs.getBool("flip", false);
  cfgS.panelV2 = prefs.getBool("v2", true);
  cfgS.ui26    = prefs.getBool("ui26", true);
  prefs.end();
}

// Primeira vez: aproveita o Wi-Fi (e a revisão do painel) que ficaram no cartão
// microSD do firmware antigo (gamehub.ini) ou do MiSTer Monitor (config.ini).
static String iniValue(const char* path, const char* section, const char* key) {
  File f = SD_MMC.open(path, FILE_READ);
  if (!f) return "";
  String sec, out;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (!line.length() || line[0] == ';' || line[0] == '#') continue;
    if (line[0] == '[') { sec = line.substring(1, line.indexOf(']')); sec.toLowerCase(); continue; }
    int eq = line.indexOf('=');
    if (eq < 0) continue;
    String k = line.substring(0, eq);
    k.trim();
    k.toLowerCase();
    if (sec == section && k == key) { out = line.substring(eq + 1); out.trim(); break; }
  }
  f.close();
  return out.startsWith("YOUR_") ? "" : out;
}

static bool importFromSD() {
  if (!SD_MMC.begin("/sdcard", false)) return false;
  String s = iniValue("/gamehub.ini", "wifi", "ssid"), p = iniValue("/gamehub.ini", "wifi", "password");
  if (!s.length()) { s = iniValue("/config.ini", "wifi", "ssid"); p = iniValue("/config.ini", "wifi", "password"); }
  String rev = iniValue("/config.ini", "ui", "panel_rev");
  SD_MMC.end();
  if (rev.length()) cfgS.panelV2 = rev == "v2" || rev == "2";
  if (!s.length()) return false;
  cfgS.ssid = s;
  cfgS.pass = p;
  Serial.println("[CONFIG] Wi-Fi importado do cartão microSD");
  return true;
}

static void saveSettings() {
  prefs.begin("painel", false);
  prefs.putString("ssid", cfgS.ssid);
  prefs.putString("pass", cfgS.pass);
  prefs.putString("pi", cfgS.pi);
  prefs.putString("piip", cfgS.piIp);
  prefs.putString("pi2", cfgS.pi2);
  prefs.putString("piip2", cfgS.piIp2);
  prefs.putInt("bright", cfgS.bright);
  prefs.putString("brightScene", cfgS.manualBrightScene);
  prefs.putBool("flip", cfgS.flip);
  prefs.putBool("v2", cfgS.panelV2);
  prefs.putBool("ui26", cfgS.ui26);
  prefs.end();
}

// ---------------------------------------------------------------------------
//  Aparência
// ---------------------------------------------------------------------------

// Derive logical landscape dimensions from the actual framebuffer window.
static constexpr int SCREEN_W = m5gfx_user::Panel_JD9365::PANEL_H;
static constexpr int H = m5gfx_user::Panel_JD9365::UI_W;
// Largura lógica de desenho: 1280 no quadro; 1206 enquanto uma página antiga
// é desenhada no sprite de páginas (à direita do menu lateral da 2.6).
static int W = SCREEN_W;
static constexpr int PAGE_W = SCREEN_W - 74;
static_assert(SCREEN_W == 1280 && H == 800 && JD9365_UI_INSET == 0,
              "GameHub full-area build requires 1280x800 with zero UI inset");
static const int TOP_H = 76, PAD = 24;

static constexpr uint32_t C_BG     = 0x090B0Cu;
static constexpr uint32_t C_PANEL  = 0x1C1E20u;
static constexpr uint32_t C_PANEL2 = 0x2A2C2Fu;
static constexpr uint32_t C_LINE   = 0x34363Au;
static constexpr uint32_t C_TEXT   = 0xF5F5F5u;
static constexpr uint32_t C_DIM    = 0xA4A6A8u;
static constexpr uint32_t C_FAINT  = 0x6A6C6Eu;
static constexpr uint32_t C_ACCENT = 0x2B8FA3u;
static constexpr uint32_t C_OK     = 0x557F00u;
static constexpr uint32_t C_OPEN   = 0x7FE3D0u;
static constexpr uint32_t C_ALERT  = 0xFF5D5Du;
static constexpr uint32_t C_GOLD   = 0xFFCC00u;
static constexpr uint32_t C_ORANGE = 0xFF9A3Cu;

// F_S/F_M/F_L são só identificadores: text() desenha com o atlas Roboto 2.6
// (acentos completos). As fontes japonesas (~1 MB de flash) saíram do binário.
#define F_S  ((const lgfx::IFont*)&fonts::Font0)
#define F_M  ((const lgfx::IFont*)&fonts::Font2)
#define F_L  ((const lgfx::IFont*)&fonts::Font4)

static uint32_t pfColor(const String& pf) {
  if (pf == "steam") return 0x66C0F4u;
  if (pf == "ra") return 0xF5B400u;
  if (pf == "xbox") return 0x3FBF5Fu;
  if (pf == "psn") return 0x3D8BFFu;
  if (pf == "sw1") return 0xFF2D3Du;
  if (pf == "sw2") return 0xFF6B8Au;
  if (pf == "mister") return 0xB98CFFu;
  return C_DIM;
}
static String pfName(const String& pf) {
  if (pf == "steam") return "Steam";
  if (pf == "ra") return "RetroAchievements";
  if (pf == "xbox") return "Xbox";
  if (pf == "psn") return "PlayStation";
  if (pf == "sw1") return "Switch 1";
  if (pf == "sw2") return "Switch 2";
  if (pf == "mister") return "MiSTer";
  return pf;
}

static uint32_t rgb(int r, int g, int b) { return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b; }
static uint32_t mix(uint32_t a, uint32_t b, float k) {
  auto ch = [&](int s) { return (int)(((a >> s) & 255) * (1 - k) + ((b >> s) & 255) * k); };
  return rgb(ch(16), ch(8), ch(0));
}
// Cor da temperatura: azul (frio) -> verde -> âmbar -> vermelho (quente)
static uint32_t tempColor(float t) {
  const float st[] = {12, 20, 25, 29, 34};
  const uint32_t cs[] = {0x5AA0FFu, 0x50D2C8u, 0x78DC78u, 0xFFBE46u, 0xFF5A46u};
  if (t <= st[0]) return cs[0];
  for (int i = 1; i < 5; i++)
    if (t <= st[i]) return mix(cs[i - 1], cs[i], (t - st[i - 1]) / (st[i] - st[i - 1]));
  return cs[4];
}

// ---------------------------------------------------------------------------
//  Dados vindos do Pi
// ---------------------------------------------------------------------------

static PanelData D;                 // cópia usada para desenhar (só a tarefa principal)
static PanelData incoming;          // preenchida pela tarefa de rede
static SemaphoreHandle_t dataMutex;
static volatile uint32_t dataVer = 0;
static volatile bool netOk = false;
static volatile int netFailCount = 0;   // falhas seguidas de /api/panel (tarefa de rede)
static paneloffline::Tracker offlineTracker;   // modo offline gracioso (só a tarefa da tela)
static panelidlealert::Gesture idleGesture;     // toque longo de atalho no descanso
static panelhealth::Tracker health;            // telemetria de saúde (só a tarefa da tela)
static uint32_t bootCount = 0;                 // boots registrados na NVS (1 gravação/boot)
static int bootResetReason = 0;                // esp_reset_reason() deste boot
// Buscas ao Pi contadas na tarefa de rede; a tela/status só leem (32 bits).
static volatile uint32_t panelFetchOkCount = 0, panelFetchFailCount = 0;
static volatile uint32_t panelFetchLastOkAt = 0;
static String netErr = "Conectando ao Raspberry Pi...";
// Indicador de portão/janela: resume D.doors (somente leitura) com a
// anti-oscilação de PanelIdleAlert.h. Dado fresco exige Pi respondendo E
// home_status recente; senão congela como cache.
static bool updateDoorIndicator() {
  panelidlealert::Sample samples[16];
  int n = 0;
  for (const auto& d : D.doors) {
    if (n >= 16) break;
    samples[n++] = {d.online, d.open, d.gate};
  }
  bool fresh = D.ok && netOk && (uint32_t)(millis() - D.gotAt) < 15000 && D.homeFresh;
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
    item.on = li["on"] | false; item.busy = li["busy"] | false;
    item.bri = li["bri"].isNull() ? -1 : (li["bri"] | 0);
    item.r = li["rgb"][0] | 0; item.g = li["rgb"][1] | 0; item.b = li["rgb"][2] | 0;
    item.canPower = li["caps"]["power"] | true; item.canBri = li["caps"]["bri"] | false;
    item.canColor = li["caps"]["color"] | false; item.canEffects = li["caps"]["effects"] | false;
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
  return true;
}

// ---------------------------------------------------------------------------
//  Rede: tarefa própria (a tela nunca espera o Pi)
// ---------------------------------------------------------------------------

static std::vector<Cmd> cmdQueue;
static std::vector<String> imgWanted;
static std::vector<ImgBytes> imgReady;      // baixadas, esperando a tela decodificar
static volatile bool fetchNow = true;
static volatile bool commandBusy = false;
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

static bool sendCommand(const String& path, const String& body) {
  // Offline gracioso: estado em cache não comanda nada; o comando não é
  // guardado para depois (a casa pode ter mudado quando o Pi voltar).
  if (!paneloffline::commandsAllowed(offlineTracker, WiFi.status() == WL_CONNECTED,
                                     netOk, D.gotAt, millis())) {
    feedback(offlineTracker.cause == paneloffline::Cause::Wifi
                 ? "Sem Wi-Fi. O comando não foi guardado."
                 : "Sem conexão atual com o Pi. O comando não foi guardado.");
    return false;
  }
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  if (!cmdQueue.empty() || (commandBusy && path != "/api/shutdown/cancel-pc")) {
    xSemaphoreGive(dataMutex);
    feedback("Aguarde a operação em andamento.");
    return false;
  }
  commandBusy = true;
  cmdQueue.push_back({path, body, millis()});
  xSemaphoreGive(dataMutex);
  // Selo "enviando…" no botão tocado até o estado seguinte confirmar. Jobs
  // longos (console/desligamento) ganham o timeout do acompanhamento deles.
  uint32_t timeout = path == "/api/shutdown/jobs" ? 185000
                     : path == "/api/consoles/jobs" ? 100000
                                                    : panelfeedback::PENDING_MS;
  panelfeedback::Rect rect = lastPressedRect;
  if (rect.w <= 0 || millis() - lastPressedAt > 2000)
    rect = {SCREEN_W / 2 - 110, H - 168, 220, 48};   // sem botão: selo no rodapé
  panelfeedback::startPending(pendingMark, rect, millis(), timeout);
  pendingTab = tab;
  pendingAwaitData = false;
  pendingDotsAt = millis();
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
  c.print(String("GET /api/panel HTTP/1.1\r\nHost: ") + ip + "\r\nConnection: close\r\n\r\n");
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
  int code = http.GET();
  if (code == 200) out = http.getString();
  http.end();
  return code == 200;
}

static bool httpPost(const String& path, const String& body) {
  HTTPClient http;
  bool jobRequest = path == "/api/consoles/jobs" || path == "/api/shutdown/jobs";
  http.setTimeout((jobRequest || path == "/api/shutdown/cancel-pc") ? 8000 : 45000);
  http.setConnectTimeout(3000);
  if (!http.begin(piBase() + path)) { feedback("Não foi possível contatar o Pi."); return false; }
  http.addHeader("Content-Type", "application/json");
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
      return false;
    }
    if (path == "/api/pc/monitors" && reply.length()) {
      JsonDocument failure;
      if (!deserializeJson(failure,reply) && failure["message"].is<const char*>()) {
        feedback(failure["message"].as<String>());
        return false;
      }
    }
    feedback("Resultado não confirmado. Confira o aparelho antes de repetir.");
    return false;
  }
  JsonDocument filter, response;
  filter["ok"] = true;
  filter["message"] = true;
  filter["job_id"] = true;
  filter["remote_result"]["ok"] = true;
  filter["remote_result"]["message"] = true;
  filter["tuya"]["err"] = true;
  filter["state"]["cob"]["err"] = true;
  filter["state"]["ws"]["err"] = true;
  if (deserializeJson(response, reply, DeserializationOption::Filter(filter))) {
    feedback("A resposta do servidor não pôde ser interpretada.");
    return false;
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
  if (message.length()) feedback(message);
  return ok;
}

static bool httpBytes(const String& path, uint8_t*& buf, size_t& len) {
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(piBase() + path)) return false;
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
      commandBusy = activeConsoleJob.length() > 0;
      fetchNow = true;
      continue;
    }
    // 1) comandos pendentes
    Cmd c;
    bool has = false;
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    if (!cmdQueue.empty()) { c = cmdQueue.front(); cmdQueue.erase(cmdQueue.begin()); has = true; }
    xSemaphoreGive(dataMutex);
    if (has) {
      if (millis() - c.queuedAt > 12000) feedback("Comando expirado e descartado.");
      else httpPost(c.path, c.body);
      commandBusy = activeConsoleJob.length() > 0;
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
          activeConsoleJob = ""; commandBusy = false; fetchNow = true;
        }
      }
    }
    if (activeConsoleJob.length() && millis() - consoleJobStarted > (activeJobStatusPath == "/api/shutdown/jobs/" ? 180000 : 95000)) {
      feedback("Resultado não confirmado. Confira os aparelhos antes de repetir.");
      activeConsoleJob = ""; commandBusy = false; fetchNow = true;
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
    // 2) resumo do Pi a cada 5 s (ou logo depois de um comando)
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    bool monitorFast = D.monitorState=="preview" || D.monitorState=="applying" || D.monitorState=="starting" || D.monitorState=="confirm";
    xSemaphoreGive(dataMutex);
    if (fetchNow || millis() - lastFetch > (monitorFast ? 1000 : 5000)) {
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

// ---------------------------------------------------------------------------
//  Desenho: tudo numa camada em memória, enviada inteira à tela
// ---------------------------------------------------------------------------

static M5Canvas frame(&display);
static M5Canvas* cv = &frame;
static bool dirty = true;
static uint32_t lastRenderMs = 0;
static M5Canvas pageCanvas(&display);   // páginas antigas na 2.6 (1206x800)
static bool pageReady = false;

#include "assets/GH25Icons.h"
#include "PanelGfx26.h"
#include "PanelFeedbackDraw.h"
#include "PanelOfflineDraw.h"
static G26Map frameMap, pageMap;

static uint32_t lastPresentMs = 0;
static void present() {
  uint32_t t0 = millis();
  esp_cache_msync(frame.getBuffer(), (size_t)W * H * 2, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
  auto& p = display.panel();
  p.blitLayer(frame.getBuffer(), H, 0, 0, H);
  p.drawToBack();
  p.present(W - 1, W);
  lastPresentMs = millis() - t0;
  panelhealth::notePresent(health, lastPresentMs);
}

// Destaque/selo sobre o quadro atual, sem redesenhar a página: desenha no
// frame e apresenta na hora. É o que faz o toque ser percebido já no "down"
// e o "enviando…" aparecer enquanto o próximo quadro ainda é desenhado.
static bool feedbackOnScreen() { return !idleClock; }   // apMode é barrado por quem chama
static void drawFeedbackOverlay() {
  if (!feedbackOnScreen()) return;
  if (panelfeedback::pendingVisible(pendingMark, millis()) && tab == pendingTab)
    panelfeedback::drawPendingMark(pendingMark.rect, panelfeedback::pendingDots(pendingMark, millis()));
  if (pressMark.active) panelfeedback::drawPressHighlight(pressMark.rect);
}
static void showFeedbackNow() {
  if (!feedbackOnScreen()) return;
  cv = &frame; W = SCREEN_W; g26Use(frameMap);
  drawFeedbackOverlay();
  present();
}

// Troca por "·" os caracteres que a fonte não tem e tira os invisíveis de emojis.
static String sanitizeText(const String& s, const lgfx::IFont* font) {
  String o;
  o.reserve(s.length());
  const uint8_t* p = (const uint8_t*)s.c_str();
  while (*p) {
    uint32_t cp;
    int n;
    if (*p < 0x80) { cp = *p; n = 1; }
    else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; n = 2; }
    else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; n = 3; }
    else if ((*p & 0xF8) == 0xF0) { cp = *p & 0x07; n = 4; }
    else { p++; continue; }
    bool okSeq = true;
    for (int i = 1; i < n; i++) {
      if ((p[i] & 0xC0) != 0x80) { okSeq = false; break; }
      cp = (cp << 6) | (p[i] & 0x3F);
    }
    if (!okSeq) { p++; continue; }
    bool invisible = (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0x200D || cp == 0x20E3 || (cp >= 0x1F3FB && cp <= 0x1F3FF);
    lgfx::FontMetrics fm;
    bool missing = cp >= 0x80 && (cp > 0xFFFF || !font || !font->updateFontMetric(&fm, (uint16_t)cp));
    if (invisible) {
    } else if (missing) {
      if (!o.endsWith("· ") && o.length()) o += " · ";
    } else {
      for (int i = 0; i < n; i++) o += (char)p[i];
    }
    p += n;
  }
  while (o.indexOf("  ") >= 0) o.replace("  ", " ");
  o.trim();
  if (o.endsWith("·")) { o.remove(o.length() - 1); o.trim(); }
  return o;
}

static String fitText(const String& s, int maxW) {
  if (cv->textWidth(s) <= maxW) return s;
  String t = s;
  while (t.length() && cv->textWidth(t + "...") > maxW) {
    int n = t.length() - 1;
    while (n > 0 && ((uint8_t)t[n] & 0xC0) == 0x80) n--;
    t.remove(n);
  }
  return t + "...";
}

static bool legacyAtlas(const lgfx::IFont* f) { return f == F_S || f == F_M || f == F_L; }
static const gh26font::Font& legacyFont(const lgfx::IFont* f, float size) {
  const float px = (f == F_S ? 20 : f == F_M ? 28 : 40) * size;
  static const struct { int px; const gh26font::Font* font; } opts[] = {
    {16, &gh26font::r16}, {18, &gh26font::r18}, {20, &gh26font::r20}, {28, &gh26font::r28}, {40, &gh26font::r40}, {46, &gh26font::b46}};
  const gh26font::Font* best = opts[0].font; float diff = 1e9f;
  for (auto& o : opts) if (fabsf(o.px - px) < diff) { diff = fabsf(o.px - px); best = o.font; }
  return *best;
}

static void text(const String& s, int x, int y, const lgfx::IFont* f, uint32_t color, int maxW = 0,
                 textdatum_t datum = top_left, float size = 1.0f, float stretch = 1.0f) {
  if (legacyAtlas(f)) { g26TextF(legacyFont(f, size), s, x, y, color, maxW, datum); return; }
  cv->setFont(f);
  cv->setTextSize(size*stretch,size);
  cv->setTextColor(color);
  cv->setTextDatum(datum);
  String clean = sanitizeText(s, f);
  cv->drawString(maxW > 0 ? fitText(clean, maxW) : clean, x, y);
  cv->setTextSize(1.0f);
}

static String num(float v, int dec = 1) {
  String s = String(v, dec);
  s.replace(".", ",");
  return s;
}

static String ago(long t) {
  if (!t) return "";
  long d = nowPi() - t;
  if (d < 90) return "agora";
  if (d < 3600) return "há " + String(d / 60) + " min";
  if (d < 86400) return "há " + String(d / 3600) + " h";
  if (d < 172800) return "ontem";
  return "há " + String(d / 86400) + " dias";
}

static String hhmm(long t) {
  if (!t) return "";
  time_t tt = t;
  struct tm lt;
  localtime_r(&tt, &lt);
  char b[8];
  snprintf(b, sizeof b, "%02d:%02d", lt.tm_hour, lt.tm_min);
  return b;
}

static void card(int x, int y, int w, int h, const char* label = nullptr, uint32_t border = C_LINE) {
  cv->fillRoundRect(x + 3, y + 6, w, h, 18, 0x05070Du);          // sombra
  cv->fillRoundRect(x, y, w, h, 18, C_PANEL);
  cv->fillRoundRect(x + 2, y + 2, w - 4, 40, 16, mix(C_PANEL, 0xFFFFFFu, 0.025f));   // brilho no topo
  cv->fillRect(x + 2, y + 26, w - 4, 16, C_PANEL);
  cv->drawRoundRect(x, y, w, h, 18, border);
  if (label) text(label, x + 20, y + 16, F_S, C_DIM);
}

// ---- Botões tocáveis: cada desenho registra a área e o que fazer ----------

static std::vector<Button> buttons;

static void addButton(int x, int y, int w, int h, std::function<void()> fn) { buttons.push_back({x, y, w, h, fn}); }

static void drawButton(int x, int y, int w, int h, const String& label, uint32_t bg, uint32_t fg,
                       std::function<void()> fn, const lgfx::IFont* f = F_M, uint32_t border = 0) {
  cv->fillRoundRect(x, y, w, h, 14, bg);
  if (border) { cv->drawRoundRect(x, y, w, h, 14, border); cv->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 13, border); }
  text(label, x + w / 2, y + h / 2, f, fg, w - 16, middle_center);
  addButton(x, y, w, h, fn);
}

// ---------------------------------------------------------------------------
//  Capas (JPEG reduzido pelo Pi), guardadas já decodificadas na PSRAM
// ---------------------------------------------------------------------------

static std::vector<Thumb> thumbs;

static void processImages() {
  std::vector<ImgBytes> ready;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  ready.swap(imgReady);
  xSemaphoreGive(dataMutex);
  for (auto& r : ready) {
    if(r.path.startsWith("/api/camera/")) {
      cameraPending=false;
      if(r.path==cameraRequestedPath && tab==T_CAMERAS && !idleClock) {
        if(r.buf) {
          if(!cameraSprite) {
            cameraSprite=new LGFX_Sprite(&display); cameraSprite->setPsram(true); cameraSprite->setColorDepth(16);
            if(!cameraSprite->createSprite(992,558)) { delete cameraSprite; cameraSprite=nullptr; }
          }
          if(cameraSprite) {
            cameraSprite->fillSprite(C_PANEL2);
            if(cameraSprite->drawJpg(r.buf,r.len,0,0,992,558,0,0,0.0f,0.0f,middle_center)) { cameraImageAt=millis(); cameraMessage=""; }
            else cameraMessage="A captura recebida não pôde ser exibida.";
          }
        } else cameraMessage=cameraPreparing?"Preparando o quadro de câmeras...":"Sem nova captura. A última imagem foi mantida.";
        dirty=true;
      }
      free(r.buf); continue;
    }
    for (auto& t : thumbs) {
      if (t.path != r.path || t.spr) continue;
      if (!r.buf) { t.bad = true; continue; }
      auto* spr = new LGFX_Sprite(&display);
      spr->setPsram(true);
      spr->setColorDepth(16);
      if (spr->createSprite(t.w, t.h)) {
        spr->fillSprite(C_PANEL2);
        if (spr->drawJpg(r.buf, r.len, 0, 0, t.w, t.h, 0, 0, 0.0f, 0.0f, middle_center)) { t.spr = spr; dirty = true; }
        else { delete spr; t.bad = true; }
      } else delete spr;
    }
    free(r.buf);
  }
}

static void drawCover(const String& path, int x, int y, int w, int h, uint32_t accent) {
  if (path.length()) {
    Thumb* found = nullptr;
    for (auto& t : thumbs) if (t.path == path && t.w == w && t.h == h) { found = &t; break; }
    if (!found) {
      if (thumbs.size() > 40) { delete thumbs.front().spr; thumbs.erase(thumbs.begin()); }
      thumbs.push_back({path, w, h, nullptr, false});
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      imgWanted.push_back(path);
      xSemaphoreGive(dataMutex);
    } else if (found->spr) {
      found->spr->pushSprite(cv, x, y);
      return;
    }
  }
  cv->fillRoundRect(x, y, w, h, 12, C_PANEL2);
  cv->fillRoundRect(x, y + h - 6, w, 6, 3, accent);
}

// ---------------------------------------------------------------------------
//  Telas
// ---------------------------------------------------------------------------

static String toastMsg;
static uint32_t toastAt = 0;
static String confirmKey;            // botão que pediu "toque de novo para confirmar"
static uint32_t confirmAt = 0;

static void toast(const String& m) { toastMsg = m; toastAt = millis(); dirty = true; }

// ---- Peças de desenho do visual novo ------------------------------------------

#define F_NUM_L (&fonts::DejaVu72)   // números grandes (a DejaVu não tem acentos: só números)
#define F_NUM_M (&fonts::DejaVu40)

// Número grande com "°" desenhado (a fonte não tem o símbolo). Devolve a largura.
static int bigNum(const String& s, int x, int y, const lgfx::IFont* f, uint32_t color, bool degree = false,
                  textdatum_t datum = top_left) {
  cv->setFont(f);
  cv->setTextSize(1.0f);
  cv->setTextColor(color);
  cv->setTextDatum(datum);
  int w = cv->textWidth(s);
  cv->drawString(s, x, y);
  if (degree) {
    int r = f == F_NUM_L ? 8 : 5, dx = (datum == top_right ? x : x + w) + r + 3;
    cv->drawCircle(dx, y + r + 6, r, color);
    cv->drawCircle(dx, y + r + 6, r - 1, color);
    cv->drawCircle(dx, y + r + 6, r - 2, color);
    w += r * 2 + 6;
  }
  return w;
}

static void label(const String& s, int x, int y, uint32_t dot = C_ACCENT) {
  cv->fillCircle(x + 5, y + 11, 5, dot);
  text(s, x + 18, y, F_S, C_DIM);
}

// Ícone de clima desenhado (a fonte não tem emojis)
static void weatherIcon(const String& t, int cx, int cy, bool night, uint32_t bg = C_PANEL) {
  String s = t;
  s.toLowerCase();
  bool storm = s.indexOf("trovoada") >= 0, rain = storm || s.indexOf("chuva") >= 0 || s.indexOf("garoa") >= 0 ||
                                                   s.indexOf("pancada") >= 0;
  bool cloud = rain || s.indexOf("nublado") >= 0 || s.indexOf("neblina") >= 0;
  bool partly = s.indexOf("parcial") >= 0 || s.indexOf("quase") >= 0;
  if (!cloud || partly) {   // sol ou lua
    int sx = partly ? cx - 14 : cx, sy = partly ? cy - 12 : cy;
    if (night) {
      cv->fillCircle(sx, sy, 22, 0xF2F4FFu);
      cv->fillCircle(sx + 10, sy - 8, 20, bg);
    } else {
      for (int a = 0; a < 360; a += 45) {
        float r = a * 0.0174533f;
        cv->drawWideLine(sx + cos(r) * 28, sy + sin(r) * 28, sx + cos(r) * 38, sy + sin(r) * 38, 3, 0xFFD54Au);
      }
      cv->fillCircle(sx, sy, 20, 0xFFD54Au);
    }
  }
  if (cloud || partly) {
    uint32_t cc = rain ? 0xAEB8CCu : 0xE6EAF2u;
    int ox = partly ? cx + 10 : cx, oy = partly ? cy + 8 : cy;
    cv->fillCircle(ox - 16, oy + 4, 15, cc);
    cv->fillCircle(ox + 2, oy - 6, 20, cc);
    cv->fillCircle(ox + 20, oy + 4, 14, cc);
    cv->fillRoundRect(ox - 31, oy + 4, 66, 18, 9, cc);
  }
  if (rain)
    for (int i = 0; i < 4; i++) cv->drawWideLine(cx - 20 + i * 13, cy + 30, cx - 26 + i * 13, cy + 42, 2.5f, 0x7FB8FFu);
  if (storm) cv->fillTriangle(cx + 2, cy + 22, cx - 8, cy + 42, cx + 6, cy + 40, 0xFFD54Au);
}

// Barra de brilho que funciona como controle: tocar na posição escolhe o valor
static int tapX = 0, tapY = 0;   // onde foi o último toque (para os controles deslizantes)

static void brightSlider(int x, int y, int w, int val, uint32_t col, std::function<void(int)> set) {
  cv->fillRoundRect(x, y + 14, w, 14, 7, C_PANEL2);
  int fw = max(14, w * val / 100);
  cv->fillRoundRect(x, y + 14, fw, 14, 7, col);
  cv->fillCircle(x + fw, y + 21, 15, 0xFFFFFFu);
  cv->fillCircle(x + fw, y + 21, 7, col);
  addButton(x - 10, y - 10, w + 20, 62, [set, x, w]() { set(constrain((tapX - x) * 100 / max(1, w), 5, 100)); });
}

static void toggle(int x, int y, bool on, std::function<void()> fn) {
  cv->fillRoundRect(x, y, 96, 48, 24, on ? C_OK : C_PANEL2);
  cv->fillCircle(on ? x + 72 : x + 24, y + 24, 19, 0xFFFFFFu);
  addButton(x - 12, y - 12, 120, 72, fn);
}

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

// ---- Montagem do quadro ------------------------------------------------------

static bool apMode = false;
static String ipText;

static int historySensor = 0, historyDay = 14;
static bool historyEnergy = false;
static int energyDevice = 0, energyDay = 14;
static String historyDate(const String& date) { return date.length() >= 10 ? date.substring(8,10)+"/"+date.substring(5,7) : date; }

static void drawHistorySwitch() {
  const int bw = 150, x = W - PAD - bw * 2 - 8, y = TOP_H + 14;
  drawButton(x, y, bw, 46, "Temperaturas", historyEnergy ? C_PANEL2 : C_ACCENT, C_TEXT,
             []() { historyEnergy = false; dirty = true; }, F_S);
  drawButton(x + bw + 8, y, bw, 46, "Consumo", historyEnergy ? C_ACCENT : C_PANEL2, C_TEXT,
             []() { historyEnergy = true; dirty = true; }, F_S);
}

static void drawTemperatureHistory() {
  if (D.temperatureSensors.empty()) {
    text("Aguardando registros dos sensores da casa.",W/2,H/2,F_M,C_DIM,W-100,middle_center);
    return;
  }
  historySensor=constrain(historySensor,0,(int)D.temperatureSensors.size()-1);
  int count=D.temperatureSensors.size(), bw=(W-PAD*2-12*(count-1))/count;
  for (int i=0;i<count;i++) {
    drawButton(PAD+i*(bw+12),TOP_H+78,bw,48,D.temperatureSensors[i].name,
      i==historySensor ? C_ACCENT : C_PANEL2,C_TEXT,[i]() {historySensor=i;historyDay=14;dirty=true;},F_S);
  }
  const auto& sensor=D.temperatureSensors[historySensor];
  if (sensor.days.empty()) return;
  historyDay=constrain(historyDay,0,(int)sensor.days.size()-1);
  int cold=-1,hot=-1;
  float low=100,high=-100;
  for (size_t i=0;i<sensor.days.size();i++) if (sensor.days[i].hasData) {
    const auto& day=sensor.days[i];
    if (cold<0 || day.lo<sensor.days[cold].lo) cold=i;
    if (hot<0 || day.hi>sensor.days[hot].hi) hot=i;
    low=min(low,day.lo);high=max(high,day.hi);
  }
  card(PAD,TOP_H+146,(W-PAD*2-16)/2,75);
  card(W/2+8,TOP_H+146,(W-PAD*2-16)/2,75);
  text(cold<0 ? "Menor: sem registro" : "Menor: "+num(sensor.days[cold].lo)+" °C",PAD+18,TOP_H+156,F_M,0x68BAFFu);
  if (cold>=0) text(historyDate(sensor.days[cold].date)+" às "+sensor.days[cold].minTime,PAD+18,TOP_H+193,F_S,C_DIM);
  text(hot<0 ? "Maior: sem registro" : "Maior: "+num(sensor.days[hot].hi)+" °C",W/2+26,TOP_H+156,F_M,0xFF8B72u);
  if (hot>=0) text(historyDate(sensor.days[hot].date)+" às "+sensor.days[hot].maxTime,W/2+26,TOP_H+193,F_S,C_DIM);
  if (cold<0) {low=10;high=40;} else {low=floorf(low)-1;high=ceilf(high)+1;}
  int px=90,py=TOP_H+254,pw=W-px-60,ph=240;
  float dx=pw/14.0f;
  auto ypos=[low,high,py,ph](float value) {return py+ph-(int)((value-low)/(high-low)*ph);};
  for (int i=0;i<5;i++) {
    float value=low+(high-low)*i/4;
    int yy=ypos(value);
    cv->drawFastHLine(px,yy,pw,C_LINE);
    text(num(value)+"°",px-12,yy,F_S,C_DIM,68,middle_right);
  }
  for (int series=0;series<2;series++) {
    bool previous=false;int lastX=0,lastY=0;
    uint32_t color=series ? 0xFF8B72u : 0x68BAFFu;
    for (size_t i=0;i<sensor.days.size() && i<15;i++) {
      const auto& day=sensor.days[i];
      if (!day.hasData) {previous=false;continue;}
      int xx=px+(int)(i*dx),yy=ypos(series ? day.hi : day.lo);
      if (previous) {cv->drawLine(lastX,lastY,xx,yy,color);cv->drawLine(lastX,lastY+1,xx,yy+1,color);}
      cv->fillCircle(xx,yy,4,color);
      lastX=xx;lastY=yy;previous=true;
    }
  }
  for (size_t i=0;i<sensor.days.size() && i<15;i++) {
    int xx=px+(int)(i*dx);
    text(historyDate(sensor.days[i].date),xx,py+ph+18,F_S,i==historyDay ? C_TEXT : C_DIM,76,top_center);
    addButton(xx-(int)dx/2,py-10,(int)dx,ph+58,[i]() {historyDay=i;dirty=true;});
  }
  const auto& day=sensor.days[historyDay];
  card(PAD,H-133,W-PAD*2,109);
  text(historyDate(day.date),PAD+20,H-116,F_M,C_TEXT);
  if (day.hasData) {
    text("Mínima: "+num(day.lo)+" °C · "+day.minTime,PAD+230,H-108,F_M,0x68BAFFu,440);
    text("Máxima: "+num(day.hi)+" °C · "+day.maxTime,W/2+60,H-108,F_M,0xFF8B72u,500);
  } else text("Sem registro neste dia.",PAD+230,H-108,F_M,C_DIM);
  text("Toque no gráfico para escolher o dia · Horários de São Paulo",PAD+20,H-65,F_S,C_DIM,W-PAD*2-40);
}

static void drawEnergyHistory() {
  if (D.energyDevices.empty()) {
    text("Aguardando as leituras das tomadas.",W/2,H/2,F_M,C_DIM,W-100,middle_center);
    return;
  }
  energyDevice=constrain(energyDevice,0,(int)D.energyDevices.size()-1);
  int count=D.energyDevices.size(), bw=(W-PAD*2-12*(count-1))/count;
  for (int i=0;i<count;i++) {
    drawButton(PAD+i*(bw+12),TOP_H+78,bw,48,D.energyDevices[i].name,
      i==energyDevice ? C_ACCENT : C_PANEL2,C_TEXT,[i]() {energyDevice=i;energyDay=14;dirty=true;},F_S);
  }
  const auto& device=D.energyDevices[energyDevice];
  if (device.days.empty()) return;
  energyDay=constrain(energyDay,0,(int)device.days.size()-1);
  float high=0.001f;
  for (const auto& day : device.days) high=max(high,day.kwh);
  card(PAD,TOP_H+146,(W-PAD*2-16)/2,75);
  card(W/2+8,TOP_H+146,(W-PAD*2-16)/2,75);
  text(device.todayHasData ? "Hoje: "+num(device.today,2)+" kWh" : "Hoje: sem registro",PAD+18,TOP_H+156,F_M,0xFFBE46u);
  text(!device.todayHasData ? "Aguardando leituras" : D.tarifa>0 ? "R$ "+num(device.today*D.tarifa,2) : "Sem tarifa configurada",PAD+18,TOP_H+193,F_S,C_DIM);
  text(device.hasData ? "15 dias: "+num(device.total,2)+" kWh" : "15 dias: sem registro",W/2+26,TOP_H+156,F_M,C_TEXT);
  text(!device.hasData ? "Aguardando leituras" : D.tarifa>0 ? "R$ "+num(device.total*D.tarifa,2) : "Sem tarifa configurada",W/2+26,TOP_H+193,F_S,C_DIM);
  int px=90,py=TOP_H+254,pw=W-px-60,ph=240;
  float dx=pw/14.0f;
  auto ypos=[high,py,ph](float value) {return py+ph-(int)(value/high*ph);};
  for (int i=0;i<5;i++) {
    float value=high*i/4;
    int yy=ypos(value);
    cv->drawFastHLine(px,yy,pw,C_LINE);
    text(num(value,2),px-12,yy,F_S,C_DIM,68,middle_right);
  }
  for (size_t i=0;i<device.days.size() && i<15;i++) {
    const auto& day=device.days[i];
    int xx=px+(int)(i*dx),bar=(int)(day.kwh/high*ph);
    if (day.hasData && bar>0) cv->fillRoundRect(xx-17,py+ph-bar,34,bar,5,i==energyDay ? 0xFFD98Au : 0xFFBE46u);
    if (!day.hasData) text("—",xx,py+ph-16,F_S,C_DIM,34,middle_center);
    text(historyDate(day.date),xx,py+ph+18,F_S,i==energyDay ? C_TEXT : C_DIM,76,top_center);
    addButton(xx-(int)dx/2,py-10,(int)dx,ph+58,[i]() {energyDay=i;dirty=true;});
  }
  const auto& day=device.days[energyDay];
  card(PAD,H-133,W-PAD*2,109);
  text(historyDate(day.date),PAD+20,H-116,F_M,C_TEXT);
  text(day.hasData ? num(day.kwh,2)+" kWh" : "Sem registro neste dia",PAD+230,H-108,F_M,0xFFBE46u,440);
  if (day.hasData) text(D.tarifa>0 ? "R$ "+num(day.kwh*D.tarifa,2) : "Sem tarifa configurada",W/2+60,H-108,F_M,C_DIM,500);
  text(D.energyHasData ? "Estimativa registrada das tomadas: "+num(D.energyTotal,2)+" kWh · Toque para escolher o dia" : "Sem registros das tomadas no período",PAD+20,H-65,F_S,C_DIM,W-PAD*2-40);
}

static void drawHistory() {
  if (!cfgS.ui26) text("Histórico",PAD,TOP_H+20,F_L,C_TEXT);   // 2.6: título no cabeçalho
  drawHistorySwitch();
  if (historyEnergy) drawEnergyHistory();
  else drawTemperatureHistory();
}

static void drawPCMonitors() {
  if (!cfgS.ui26) text("Telas do PC",PAD,TOP_H+22,F_L,C_TEXT);   // 2.6: título no cabeçalho
  drawButton(W-PAD-220,TOP_H+16,220,48,"Ver sensores",C_PANEL2,C_TEXT,[](){pcScreensView=false;dirty=true;},F_S);
  bool online=D.pcOnline && D.monitorReady && netOk && millis()-D.gotAt<15000 && !commandBusy;
  int width=(W-PAD*2-32)/3;
  for (size_t i=0;i<D.monitorPresets.size() && i<7;i++) {
    const auto& preset=D.monitorPresets[i];
    bool ready=online && preset.canApply;
    String id=preset.id;
    drawButton(PAD+(i%3)*(width+16),TOP_H+88+(i/3)*92,width,76,
      preset.name+(preset.active ? " · atual" : ""),
      preset.active ? C_ACCENT : C_PANEL2,ready ? C_TEXT : C_FAINT,
      [id,ready](){if(ready)sendCommand("/api/pc/monitors","{\"action\":\"apply\",\"preset_id\":"+jsonStr(id)+"}");},F_M);
  }
  if(D.monitorPresets.empty()) text("Aguardando o aplicativo Windows atualizado.",PAD,TOP_H+140,F_M,C_DIM,W-PAD*2);
  text(D.monitorMessage,PAD,H-246,F_M,C_TEXT,W-PAD*2);
  bool preview=D.monitorState=="preview";
  if(preview) {
    long left=max(0L,(long)ceilf(D.monitorRemaining-(millis()-D.gotAt)/1000.0f));
    text("A imagem ficou boa? "+String(left)+" s para confirmar.",PAD,H-185,F_M,C_TEXT,W-PAD*2);
    int half=(W-PAD*2-16)/2;
    for(int i=0;i<2;i++) {
      String action=i ? "revert" : "confirm",id=D.monitorChange;
      bool ready=online && (i || left>0);
      drawButton(PAD+i*(half+16),H-128,half,64,i ? "Voltar à anterior" : "Manter",
        i ? C_PANEL2 : C_ACCENT,ready ? C_TEXT : C_FAINT,[action,id,ready](){
          if(ready)sendCommand("/api/pc/monitors","{\"action\":"+jsonStr(action)+",\"change_id\":"+jsonStr(id)+"}");
        },F_M);
    }
  } else text("Sem confirmar em 30 s, o Windows volta à configuração anterior.",PAD,H-130,F_S,C_DIM,W-PAD*2);
}
static void drawPC() { if(pcScreensView)drawPCMonitors();else drawPCMetrics(); }

#include "PanelScreens.h"
#include "PanelHomeV2.h"

// Acesso ao microSD para a biblioteca 2.6 (somente leitura, antes do Wi-Fi).
struct G26File {
  File f;
  bool open(const String& p) { f = SD_MMC.open(p, FILE_READ); return (bool)f && !f.isDirectory(); }
  size_t size() { return f.size(); }
  size_t read(uint8_t* b, size_t n) { return f.read(b, n); }
  void close() { f.close(); }
};
static bool g26FsBegin() { return SD_MMC.begin("/sdcard", false); }
static void g26FsEnd() { SD_MMC.end(); }
static uint8_t* g26AllocMem(size_t n) { return (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
static void g26FreeMem(uint8_t* p) { heap_caps_free(p); }
static size_t g26FreeMemBytes() { return heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM); }
#include "PanelHome26.h"
#include "PanelScenes26.h"
#include "PanelAssetUpdateIo.h"

// Páginas internas existentes (2.5), compartilhadas pelas duas interfaces.
static void drawLegacyPage() {
  if (tab == T_CASA) drawCasa();
  else if (tab == T_LUZES) drawLuzes();
  else if (tab == T_PC) drawPC();
  else if (tab == T_CONSOLES) drawConsoles();
  else if (tab == T_SHUTDOWN) drawShutdown();
  else if (tab == T_HISTORY) drawHistory();
  else if (tab == T_PANEL) drawPanelControl();
  else if (tab == T_CAMERAS) drawCameras();
  else if (tab == T_TV) drawTV();
  else if (tab == T_LEDS) drawLeds();
}

static void drawToast() {
  if (!toastMsg.length() || millis() - toastAt >= 4000) return;
  int tw = min(760, max(360, g26Width(F26_M22, toastMsg) + 60)), tx = (W - tw) / 2, ty = H - 92;
  g26Round(tx, ty, tw, 60, 12, 0x17191Au, 245);
  g26Stroke(tx, ty, tw, 60, 12, 2, cfgS.ui26 ? G6_LIME : 0x76B7FFu);
  g26Text(toastMsg, W / 2, ty + 30, F26_M22, C_TEXT, tw - 40, middle_center);
}

static void setUi26(bool on) {
  cfgS.ui26 = on; saveSettings(); confirmKey = ""; dirty = true;
  toast(on ? "Interface 2.6 ativada" : "Interface 2.5 ativada");
}

// Interface 2.5 preservada como retorno (Configurações -> Voltar à interface 2.5).
static void render25() {
  if(idleClock) { drawIdleClock(); if (!apMode) paneloffline::drawBadge25(offlineTracker, millis()); present(); dirty=false; return; }
  if (tab != T_HOME && tab != T_JOGOS) scenePicker = false;
  if(g2FullScreen(tab))cv->fillScreen(G2_BG);
  else for (int y = 0; y < H; y += 4) cv->fillRect(0, y, W, 4, mix(0x111A36u, 0x070A14u, (float)y / H));
  drawTopV2();
  if (apMode) {
    text("Configure o painel pelo celular", W / 2, 220, F_L, C_TEXT, 0, top_center);
    text("1. Conecte o celular na rede Wi-Fi  GameHub-Painel", W / 2, 320, F_M, C_DIM, 0, top_center);
    text("2. Abra  http://192.168.4.1  e preencha a rede e o endereço do Pi", W / 2, 370, F_M, C_DIM, 0, top_center);
  } else if (!D.ok && tab != T_PANEL) {
    // Nunca conectou: tela de erro, mas Configurações (menu) continua
    // alcançável para OTA/brilho sem depender do Pi.
    text(netErr, W / 2, H / 2, F_M, C_DIM, W - 100, middle_center);
  } else if (!D.ok) {
    drawLegacyPage();   // Configurações sem Pi: OTA pela tela e relógio
    drawButton(W - PAD - 300, TOP_H + 14, 300, 52, "Usar interface 2.6", C_ACCENT, C_TEXT,
               [](){ setUi26(true); }, F_S);
  } else {
    if (tab == T_HOME || tab == T_JOGOS) drawSceneLayout(); // Jogos não é mais acessível.
    else if (tab == T_CASA_MENU) drawCasaMenuV2();
    else if (tab == T_EQUIP_MENU) drawEquipMenuV2();
    else drawLegacyPage();
    if (tab == T_PANEL) drawButton(W - PAD - 300, TOP_H + 14, 300, 52, "Usar interface 2.6", C_ACCENT, C_TEXT,
                                   [](){ setUi26(true); }, F_S);
  }
  if (!apMode) paneloffline::drawBadge25(offlineTracker, millis());
  drawToast();
  if (!apMode) drawFeedbackOverlay();   // selo pendente por cima, sem mudar a página
  present();
  dirty = false;
}

static void render() {
  panelfeedback::clearPress(pressMark);   // quadro completo apaga o destaque do toque
  buttons.clear();
  if (tab != T_LUZES) { partyDetails = false; lightDetailId = ""; }
  g26Use(frameMap);
  sceneTitleOverride = "";
  if (tab != T_HOME && tab != T_JOGOS) scenePicker = false;
  if (!cfgS.ui26) { render25(); return; }
  if (idleClock) { drawIdleClock26(); if (!apMode) paneloffline::drawBadge26(offlineTracker, millis()); present(); dirty = false; return; }
  cv->fillScreen(G6_BG);
  const bool full = tab == T_HOME || tab == T_JOGOS || tab == T_CASA_MENU || tab == T_EQUIP_MENU;
  if (apMode) {
    g26Text("Configure o painel pelo celular", 670, 260, F26_B46, G6_TEXT, 1100, middle_center);
    g26Text("1. Conecte o celular na rede Wi-Fi  GameHub-Painel", 670, 360, F26_R28, G6_DIM, 1100, middle_center);
    g26Text("2. Abra  http://192.168.4.1  e preencha a rede e o endereço do Pi", 670, 410, F26_R28, G6_DIM, 1100, middle_center);
  } else if (!D.ok && tab == T_PANEL && pageReady) {
    // Nunca conectou, mas Configurações abre mesmo assim: OTA pela tela,
    // relógio e retorno à 2.5 não dependem do Pi.
    pageCanvas.fillScreen(G6_BG);
    cv = &pageCanvas; W = PAGE_W; g26Use(pageMap);
    size_t first = buttons.size();
    drawLegacyPage();
    cv = &frame; W = SCREEN_W; g26Use(frameMap);
    pageCanvas.pushSprite(&frame, G6_PAGE_X, 0);
    for (size_t i = first; i < buttons.size(); i++) { buttons[i].x += G6_PAGE_X; buttons[i].ox = G6_PAGE_X; }
    g26Fill(G6_PAGE_X, 0, SCREEN_W - G6_PAGE_X, 76, G6_BG);
  } else if (!D.ok) {
    // Sem servidor o painel não desenha a página, mas a atualização OTA precisa
    // continuar alcançável: senão o painel fica sem saída quando o Pi cai.
    g26Text(netErr, 670, H / 2 - 60, F26_R28, G6_DIM, 1100, middle_center);
    if (panelOta.active()) {
      g26Text(panelOta.code(), 670, H / 2 + 10, F26_B46, G6_TEXT, 1100, middle_center);
      g26Text("http://" + WiFi.localIP().toString() + "/ota", 670, H / 2 + 70, F26_M18, G6_CYAN, 1100, middle_center);
      g26Text("Expira em " + String(panelOta.secondsLeft()) + " segundos", 670, H / 2 + 110, F26_M18, G6_DIM, 1100, middle_center);
    } else {
      g26Round(520, H / 2 + 20, 300, 64, 10, G6_SURF);
      g26Text("Ativar atualização OTA", 670, H / 2 + 52, F26_M18, G6_TEXT, 284, middle_center);
      addButton(520, H / 2 + 20, 300, 64, [](){
        if (commandBusy) toast("Aguarde a operação atual terminar.");
        else { panelOta.enable(); dirty = true; }
      });
    }
  } else if (full) {
    if (tab == T_CASA_MENU) drawCasaMenu26();
    else if (tab == T_EQUIP_MENU) drawEquipMenu26();
    else if (scenePicker) {
      sceneTitleOverride = "Cenas de exibição";
      drawScenePicker();
    } else {
      // Spatial e Ambient usam a Home 2.6 aprovada (sala ilustrada). As demais
      // cenas desenham a própria tela e mantêm menu lateral, cabeçalho e rodapé.
      String layout = sceneLayoutNow();
      if (layout == "spatial" || layout == "ambient") { sceneTitleOverride = ""; drawHome26(); }
      else { sceneTitleOverride = sceneTitleFor(layout); drawSceneLayout(); if (!customEdit.active) drawScenes26(); }
    }
  } else if (pageReady) {
    // Página antiga desenhada no sprite próprio e colada à direita do menu.
    pageCanvas.fillScreen(G6_BG);
    cv = &pageCanvas; W = PAGE_W; g26Use(pageMap);
    size_t first = buttons.size();
    drawLegacyPage();
    cv = &frame; W = SCREEN_W; g26Use(frameMap);
    pageCanvas.pushSprite(&frame, G6_PAGE_X, 0);
    for (size_t i = first; i < buttons.size(); i++) { buttons[i].x += G6_PAGE_X; buttons[i].ox = G6_PAGE_X; }
    g26Fill(G6_PAGE_X, 0, SCREEN_W - G6_PAGE_X, 76, G6_BG);
  } else {
    drawLegacyPage();   // sem memória para o sprite: largura total, ainda funcional
  }
  drawSidebar26();
  if (!apMode) drawHeader26();
  if (!apMode && tab == T_PANEL) {
    g26Fill(G6_PAGE_X + 1, 640, SCREEN_W - G6_PAGE_X - 1, 76, G6_BG);
    drawAssetStatus26(98, 646, 830);
    bool asking = confirmKey == "ui25" && millis() - confirmAt < 5000;
    g26Round(944, 656, 312, 44, 8, asking ? G6_YEL : G6_SURF);
    g26Text(asking ? "Toque de novo" : "Voltar à interface 2.5", 1100, 678, F26_M18, asking ? G6_BG : G6_TEXT, 296, middle_center);
    addButton(944, 656, 312, 44, [](){
      if (!confirmed("ui25")) return;
      setUi26(false);
    });
  }
  if (!apMode) paneloffline::drawBadge26(offlineTracker, millis());
  drawToast();
  if (!apMode) drawFeedbackOverlay();   // selo pendente por cima, sem mudar a página
  present();
  dirty = false;
}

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

// ---------------------------------------------------------------------------
//  Início e laço
// ---------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(200);
  bootResetReason = (int)esp_reset_reason();
  loadSettings();
  // Contador de boots: uma única gravação na NVS por inicialização
  // (desgaste desprezível; telemetria em si vive só na RAM).
  prefs.begin("painel", false);
  bootCount = prefs.getUInt("bootCount", 0) + 1;
  prefs.putUInt("bootCount", bootCount);
  prefs.end();
  if (cfgS.ssid.isEmpty() && importFromSD()) saveSettings();
  jd9365UseV2Panel() = cfgS.panelV2;
  auto bc = Board.config();
  Board.begin(bc);
  Board.startTouchTask();
  Serial.printf("\n=== GameHub Painel ===\n[TELA] painel %s, toque %s\n", cfgS.panelV2 ? "v2" : "v1",
                Board.touchReady() ? "ok" : "FALHOU");
  if (cfgS.flip) display.setRotation(3);
  panelbrightness::init(brightCtl, cfgS.bright, millis());
  display.setBrightness(cfgS.bright * 255 / 100);

  frame.setPsram(true);
  frame.setColorDepth(16);
  if (!frame.createSprite(H, W)) Serial.println("[TELA] sem memória para o quadro!");
  frame.setRotation(cfgS.flip ? 3 : 1);
  frameMap = g26Probe(frame, H, W);
  pageCanvas.setPsram(true);
  pageCanvas.setColorDepth(16);
  pageReady = pageCanvas.createSprite(PAGE_W, H);
  if (pageReady) pageMap = g26Probe(pageCanvas, PAGE_W, H);
  g26Use(frameMap);
  Serial.printf("[2.6] mapa do quadro=%d troca=%d, páginas=%s mapa=%d\n", frameMap.mode, (int)frameMap.swap,
                pageReady ? "ok" : "sem memória", pageMap.mode);
  // Arte nova baixada e validada numa sessão anterior é aplicada ao cartão
  // aqui, antes do Wi-Fi (o rádio ESP-Hosted usa o mesmo SDMMC); depois o
  // cartão é lido como sempre. Falha mantém a arte atual.
  assetUpdateBootApply();
  g26LoadAssets();
  Serial.printf("[2.6] %s (%u ms) · PSRAM livre %u KB\n", g26Sd.status.c_str(), (unsigned)g26Sd.loadMs,
                (unsigned)(ESP.getFreePsram() / 1024));

  dataMutex = xSemaphoreCreateMutex();
  startWifi();
  lastInteractionAt=millis();
  panelOta.setup(web,[](){return !commandBusy && !panelasset::busy(assetUpdate);},[](){dirty=true; if(panelOta.uploading)render();});
  web.on("/", handleRoot);
  web.on("/save", HTTP_POST, handleSave);
  web.on("/api/status", HTTP_GET, []() {
    web.send(200, "application/json", String("{\"build\":\"2026-12-07-guition-v2.6.21-tv\",\"ui\":\"") + (cfgS.ui26 ? "2.6" : "2.5") + "\",\"tabs\":" + String(T_COUNT) +
             ",\"primary_tabs\":5,\"home_tab\":" + String(T_HOME) +
             ",\"console_api\":" + String(D.consoleApi ? "true" : "false") +
             ",\"shutdown_api\":" + String(D.shutdownApi ? "true" : "false") +
             ",\"monitor_state\":" + jsonStr(D.monitorState) +
             ",\"monitor_left\":" + String(max(0L,(long)ceilf(D.monitorRemaining-(millis()-D.gotAt)/1000.0f))) +
             ",\"assets_ok\":" + String(g26Sd.ok ? "true" : "false") + ",\"assets_status\":" + jsonStr(g26Sd.status) +
             ",\"assets_ms\":" + String(g26Sd.loadMs) + ",\"room_compose_ms\":" + String(g26ComposeMs) +
             ",\"assets_update\":{\"state\":" + jsonStr(panelasset::stateName(assetUpdate.state)) +
             ",\"progress\":" + String(panelasset::progressPct(assetUpdate)) +
             ",\"message\":" + jsonStr(assetUpdate.message) + "}" +
             ",\"frame_map\":" + String(frameMap.mode) + ",\"page_map\":" + String(pageMap.mode) +
             ",\"psram_free\":" + String(ESP.getFreePsram()) + ",\"psram_block\":" + String(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)) +
             ",\"render_ms\":" + String(lastRenderMs) + ",\"skipped_renders\":" + String(health.framesSkipped) + ",\"present_ms\":" + String(lastPresentMs) + ",\"room_blit_ms\":" + String(g26BlitMs) +
             ",\"bright_current\":" + String(panelbrightness::currentPct(brightCtl)) +
             ",\"bright_target\":" + String(brightCtl.target) +
             ",\"bright_manual\":" + String(brightCtl.manual ? "true" : "false") +
             ",\"idle_clock\":" + String(idleClock?"true":"false") + ",\"idle_minutes\":15,\"ota_active\":" + String(panelOta.active()?"true":"false") +
             ",\"server\":" + jsonStr(cfgS.piIp) + ",\"server_primary\":" + jsonStr(cfgS.pi) + ",\"server_backup\":" + jsonStr(cfgS.pi2) +
             ",\"touch_ready\":" + String(Board.touchReady() ? "true" : "false") +
             ",\"touch_polls\":" + String(Board.touchPolls()) +
             ",\"touch_raw\":" + String(Board.touchRawReads()) +
             ",\"touch_edges\":" + String(Board.touchEdges()) +
             ",\"health\":" + healthJson() + "}");
  });
  web.on("/tela.bmp", handleScreenshot);
  web.on("/aba", []() {   // troca a aba pelo PC (para conferir o visual)
    idleClock=false; lastInteractionAt=millis();
    if(web.hasArg("relogio") && web.arg("relogio")=="1")showIdleClock();
    if (web.hasArg("telas")) pcScreensView = web.arg("telas").toInt() != 0;
    if (web.hasArg("cenas")) { scenePicker = web.arg("cenas").toInt() != 0; tab = T_HOME; }
    if (web.hasArg("consumo")) historyEnergy = web.arg("consumo").toInt() != 0;
    if (web.hasArg("dia")) historyDay = energyDay = constrain(web.arg("dia").toInt(), 0, 14);
    if(web.hasArg("n")){tab = (Tab)constrain(web.arg("n").toInt(), 0, T_COUNT - 1); if(tab==T_JOGOS)tab=T_HOME;confirmKey="";}
    render();
    web.send(200, "text/plain", "ok");
  });
  web.onNotFound([]() {   // portal: qualquer endereço leva à página de configuração
    web.sendHeader("Location", "http://192.168.4.1/");
    web.send(302, "text/plain", "");
  });
  web.begin();
  if (!apMode) resolvePi();
  // Prioridade 0: com sinal fraco a rede espera em laço sem travar o resto.
  // Roda também no modo configuração: ela só espera até o Wi-Fi de casa conectar.
  xTaskCreatePinnedToCore(commandTask, "commands", 12288, nullptr, 0, nullptr, 0);
  xTaskCreatePinnedToCore(netTask, "net", 12288, nullptr, 0, nullptr, 0);
  render();
}

void loop() {
  static bool touching = false;
  static int sx = 0, sy = 0;
  static uint32_t pressAt = 0;
  static uint32_t lastStatus = 0;
  static bool consumeTouch = false;

  Board.update();
  TouchEvent ev;
  while (Board.nextTouch(ev)) {
    if (ev.down) {
      panelhealth::noteTouchDown(health);
      touching=true; sx=ev.x; sy=ev.y; pressAt=ev.at; lastInteractionAt=millis();
      consumeTouch=idleClock;
      if(idleClock) {
        // Descanso: não acorda já no encostar. Toque simples acorda ao
        // soltar (consumido); toque longo sobre um cartão de atalho abre
        // Iluminação/Câmeras direto, só navegando. Ver PanelIdleAlert.h.
        panelidlealert::gestureDown(idleGesture, sx, sy, ev.at);
      }
      else if (!apMode) {
        // Confirmação imediata: borda no botão sob o dedo, sobre o quadro
        // atual, sem esperar o próximo render.
        for (auto& b : buttons)
          if (sx >= b.x && sx < b.x + b.w && sy >= b.y && sy < b.y + b.h) {
            panelfeedback::startPress(pressMark, {b.x, b.y, b.w, b.h}, millis());
            showFeedbackNow();
            break;
          }
      }
    } else {
      touching = false;
      lastInteractionAt=millis();
      // Toque fantasma do controlador no boot e toques muito curtos são ignorados.
      uint32_t held = ev.at - pressAt;
      if(consumeTouch) {
        consumeTouch=false; panelhealth::noteTouchIgnored(health);
        // Toque simples no descanso: acorda para o painel e é consumido.
        // Se o atalho já navegou, a soltura não faz mais nada.
        if (idleClock && panelidlealert::gestureUp(idleGesture)) {
          idleClock=false; confirmKey=""; dirty=true;
        } else {
          panelidlealert::gestureUp(idleGesture);
        }
      }
      else if (held >= 15 && held <= 4000 && millis() > 2500) {
        bool hitButton = false;
        for (auto& b : buttons)
          if (sx >= b.x && sx < b.x + b.w && sy >= b.y && sy < b.y + b.h) {
            hitButton = true;
            panelhealth::noteTouchHit(health);
            tapX = sx - b.ox; tapY = sy;
            lastPressedRect = {b.x, b.y, b.w, b.h}; lastPressedAt = millis();
            Tab before = tab;
            b.fn(); dirty = true;
            // Se o toque virou comando, o selo aparece já, enquanto o quadro
            // seguinte ainda é desenhado. Navegação não ganha selo.
            if (!apMode && tab == before && panelfeedback::pendingVisible(pendingMark, millis()) &&
                pendingTab == tab)
              showFeedbackNow();
            break;
          }
        if (!hitButton) panelhealth::noteTouchMiss(health);
      } else {
        panelhealth::noteTouchIgnored(health);   // fantasma do boot ou curto demais
      }
    }
  }
  if (idleClock && touching) {
    // Dedo ainda na tela do descanso: completa o toque longo do atalho.
    auto detail = Board.Touch.getDetail();
    panelidlealert::Shortcut shortcut =
        panelidlealert::gesturePoll(idleGesture, detail.x, detail.y, millis());
    if (shortcut != panelidlealert::Shortcut::None) {
      idleClock = false; confirmKey = "";
      g2Go(shortcut == panelidlealert::Shortcut::Lights ? T_LUZES : T_CAMERAS);
      dirty = true;
    }
  }
  if (!apMode && updateDoorIndicator()) dirty = true;
  if(!apMode && !idleClock && !touching && !panelOta.active() && !panelOta.uploading && !commandBusy &&
     (uint32_t)(millis()-lastInteractionAt)>=IDLE_CLOCK_MS) { idleClock=true; confirmKey=""; dirty=true; }
  if(panelOta.tick())dirty=true;

  String message;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  message = commandFeedback;
  commandFeedback = "";
  xSemaphoreGive(dataMutex);
  if (customSaveResult) {
    // Salvar widgets terminou (ok, conflito ou recusa): fecha a edição. Em
    // conflito a composição nova já vem na próxima leitura do Pi.
    customSaveResult = 0;
    panelcustom::cancel(customEdit);
    dirty = true;
  }
  if (message.length()) {
    // Retorno final encerra o selo; avisos durante a operação (job iniciado,
    // toque repetido barrado) mantêm, pois o comando continua em andamento.
    if (!commandBusy) panelfeedback::finishPending(pendingMark);
    toast(message);
  }
  // Selo pendente: encerra quando o estado seguinte do Pi chega depois do
  // fim do comando; sem confirmação, expira no timeout e volta ao normal.
  if (pendingMark.active) {
    if (panelfeedback::pendingExpired(pendingMark, millis())) {
      panelfeedback::finishPending(pendingMark);
      toast("Comando sem confirmação. Confira o aparelho antes de repetir.");
    } else if (!commandBusy && !pendingAwaitData) {
      pendingAwaitData = true; pendingDataVer = dataVer;
    } else if (pendingAwaitData && dataVer != pendingDataVer) {
      panelfeedback::finishPending(pendingMark);
      dirty = true;
    } else if (!apMode && !touching && !dirty && tab == pendingTab &&
               millis() - pendingDotsAt >= 500) {
      pendingDotsAt = millis();
      showFeedbackNow();   // só os pontinhos do "enviando…", sem redesenhar a página
    }
  }
  if (panelfeedback::pressExpired(pressMark, millis(), touching)) {
    panelfeedback::clearPress(pressMark);
    dirty = true;   // quadro completo limpa a borda que ficou na tela
  }
  static uint32_t lastConsoleTick = 0;
  // Início e Configurações só redesenham a cada segundo enquanto há comando em andamento;
  // fora disso os dados novos já pedem o quadro. Cada quadro bloqueia a leitura do toque.
  bool tickTab = tab == T_CONSOLES || tab == T_SHUTDOWN || tab == T_PC || tab == T_CAMERAS ||
                 ((tab == T_HOME || tab == T_PANEL) && (commandBusy || panelOta.active() || panelasset::busy(assetUpdate))) ||
                 (panelOta.active() && !D.ok);   // contagem regressiva do OTA na tela de erro
  if (tickTab && millis() - lastConsoleTick > 1000) {
    lastConsoleTick = millis(); dirty = true;
  }

  web.handleClient();
  if (apMode) dns.processNextRequest();

  // Comandos de diagnóstico pelo USB (não expor o código no HTTP).
  if(Serial.available()) {
    String command=Serial.readStringUntil('\n'); command.trim();
    if(command=="ota" && !commandBusy) {
      tab=T_PANEL; idleClock=false; lastInteractionAt=millis(); panelOta.enable();
      Serial.println("OTA_CODE="+panelOta.code()); dirty=true;
    } else if(command=="relogio")showIdleClock();
    else if(command.startsWith("toque ")) {
      int sp=command.indexOf(' ',6);
      if(sp>6) {
        TouchEvent d; d.x=(uint16_t)command.substring(6,sp).toInt(); d.y=(uint16_t)command.substring(sp+1).toInt();
        d.at=millis(); d.down=true;
        TouchEvent u=d; u.at=millis()+80; u.down=false;
        Serial.println(Board.pushTouch(d)&&Board.pushTouch(u)?"TOQUE_INJETADO":"FILA_CHEIA");
      }
    }
    else if(command.startsWith("aba ")) { idleClock=false; lastInteractionAt=millis(); tab=(Tab)constrain(command.substring(4).toInt(),0,T_COUNT-1); if(tab==T_JOGOS)tab=T_HOME; confirmKey="";dirty=true; }
    else if(command.startsWith("consumo ")) { historyEnergy=command.substring(8).toInt()!=0; dirty=true; }
    else if(command=="ui 25") setUi26(false);
    else if(command=="ui 26") setUi26(true);
    else if(command.startsWith("tela"))serialScreenshot(command.length()>5?constrain(command.substring(5).toInt(),1,4):4);
  }

  // Modo configuração: continua tentando a rede de casa; quando ela volta, reinicia normal.
  // Fora dele: 5 min sem rede reinicia a placa (a reconexão do rádio às vezes desiste).
  static uint32_t lastWifiCheck = 0, offlineSince = 0;
  if (cfgS.ssid.length() && millis() - lastWifiCheck > 20000) {
    lastWifiCheck = millis();
    if (WiFi.status() == WL_CONNECTED) {
      offlineSince = 0;
      if (apMode) {   // conectou: fecha a rede de configuração sem reiniciar (reiniciar perdia a conexão)
        Serial.printf("[WIFI] rede de casa conectada (%d dBm), saindo do modo configuração\n", WiFi.RSSI());
        dns.stop();
        WiFi.softAPdisconnect(true);
        apMode = false;
        ipText = WiFi.localIP().toString();
        MDNS.begin("gamehub-painel");
        MDNS.addService("http", "tcp", 80);
        resolvePi();
        fetchNow = true;
        dirty = true;
      }
    } else {
      if (!offlineSince) offlineSince = millis();
      Serial.println("[WIFI] sem rede, tentando de novo");
      wifiConnect();
      if (!apMode && millis() - offlineSince > 300000) { delay(200); ESP.restart(); }
    }
  }

  static uint32_t seenVer = 0;
  if (dataVer != seenVer) {
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    // Redesenho parcial: resposta igual à anterior (só relógio/carimbos
    // mudaram) não pede quadro novo; os botões da tela continuam valendo.
    // D é atualizado mesmo assim, para frescor e hora do Pi não envelhecerem.
    bool changed = !D.ok || incoming.signature != D.signature;
    D = incoming;
    seenVer = dataVer;
    paneloffline::noteSuccess(offlineTracker, D.gotAt);   // reconectou: selo some já
    xSemaphoreGive(dataMutex);
    // Sem NTP ainda: acerta o relógio pela hora do Pi
    if (time(nullptr) < 1700000000 && D.piTime) { timeval tv = {D.piTime, 0}; settimeofday(&tv, nullptr); }
    if (changed) dirty = true;
    else panelhealth::noteFrameSkipped(health);
  }
  // Modo offline gracioso: declara só com falha repetida/Wi-Fi caído por
  // 10 s; o selo pede quadro ao aparecer/sumir/trocar de causa e depois só
  // quando o minuto do "há X min" vira (junto do quadro do relógio).
  if (!apMode) {
    if (paneloffline::observe(offlineTracker, millis(),
                              WiFi.status() == WL_CONNECTED, netFailCount))
      dirty = true;
    static int lastBadgeMinute = -1;
    int badgeMinute = offlineTracker.offline
                          ? paneloffline::offlineMinutes(offlineTracker, millis()) : -1;
    if (badgeMinute != lastBadgeMinute) { lastBadgeMinute = badgeMinute; dirty = true; }
  }
  processImages();
  // Relógio HH:MM e "há X min" só mudam no minuto: um quadro por minuto
  // (antes o descanso redesenhava a tela inteira a cada segundo).
  static long lastMinuteBucket = -1;
  if (panelMinuteChanged(nowPi(), lastMinuteBucket)) dirty = true;
  if (toastMsg.length() && millis() - toastAt > 4000) { toastMsg = ""; dirty = true; }
  if (confirmKey.length() && millis() - confirmAt > 5000) { confirmKey = ""; dirty = true; }
  // Telemetria: Wi-Fi a cada volta (custo mínimo), memória a cada 5 s e
  // amostra do anel a cada 30 s. Nada disso grava em flash.
  panelhealth::observeWifi(health, millis(), WiFi.status() == WL_CONNECTED);
  static uint32_t lastMemorySample = 0;
  if (millis() - lastMemorySample > 5000) {
    lastMemorySample = millis();
    panelhealth::noteMemory(health, ESP.getFreeHeap(),
                            heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                            ESP.getFreePsram(),
                            heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    panelhealth::noteSample(health, millis(), ESP.getFreeHeap(), ESP.getFreePsram(),
                            WiFi.status() == WL_CONNECTED, (uint32_t)netFailCount);
  }
  if (millis() - lastStatus > 30000) {
    lastStatus = millis();
    Serial.printf("[STATUS] wifi=%d ip=%s sinal=%d dBm pi=%s ok=%d PSRAM livre %u KB\n", (int)WiFi.status(),
                  WiFi.localIP().toString().c_str(), WiFi.RSSI(), cfgS.piIp.c_str(), (int)netOk,
                  ESP.getFreePsram() / 1024);
  }
  if (g26RestartRequested) { render(); delay(400); ESP.restart(); }
  updateBrightness();
  if (dirty && !touching) {
    uint32_t t0 = millis(); render(); lastRenderMs = millis() - t0;
    panelhealth::noteFrameDrawn(health, lastRenderMs);
  }
  delay(5);
}
