// GameHub Painel - estruturas de dados (separadas para o pré-processador do Arduino)
#pragma once
#include <Arduino.h>
#include <functional>
#include <vector>

#include "board_hal.h"   // LGFX_Sprite (e a ordem certa FS -> M5GFX)

struct Temp   { String name; bool online; float temp, min, max; int hum; long minAt, maxAt; String id; };
struct Door   { String name; bool online, open, gate; long since, lastOpen; };
struct Plug   { String name; bool online, on; float w, kwh; };
struct Event  { long t; String icon, text; bool open; };
struct Day    { String date, text; float max, min; int rain; };
struct Tuya   { String id, name; bool on, light; String code; };   // code: botão do interruptor (switch_2...)
struct Game   { String pf, name, title, sub, img; long last; int min; };
struct Color  { String key; int r, g, b; };
// Luz do setup publicada pelo Pi (lights.list): a grade 4x2 desenha a partir
// desta lista, sem conhecer o modelo de cada luz. caps diz o que o detalhe
// pode mostrar; bri -1 = sem brilho publicado.
struct LightItem {
  String id, kind, name;
  bool configured = true, ok = false, on = false, busy = false;
  int bri = -1, r = 0, g = 0, b = 0;
  bool canPower = true, canBri = false, canColor = false, canEffects = false;
  // Último estado conhecido publicado como cache (stale/cache do Pi, ou
  // retido na placa): mostra marcado "cache" e, se recente, ainda comanda.
  bool stale = false;
  int staleAgeS = -1;   // idade do cache em s (-1 = Pi não declarou)
  int fails = 0;        // falhas seguidas declaradas pelo Pi
  int pendingPhase = 0; // só na cópia de exibição: 1 enviando, 2 aguardando
};
struct RKey   { String id, name; };
struct Remote { String hub, id, name; bool online; std::vector<RKey> keys; };
struct Console {
  String id, name, power, err;
  bool ready = false, canWake = false, canSleep = false, busy = false;
  long at = 0;
};
struct ShutdownRow { String name, mode, state, message; };
struct ShutdownGroup { String id, name, devices; bool canStart, canOn; };
struct TemperatureDay { String date, minTime, maxTime; bool hasData; float lo, hi; };
struct TemperatureSensor { String id, name; std::vector<TemperatureDay> days; };

// Minigráficos da Home: série intradiária real vinda de /api/panel (home_charts).
// Ponto sem amostra fica com has=false; nada é interpolado no firmware.
struct ChartPoint { long t = 0; float v = NAN; bool has = false; };
struct ChartSeries { long from = 0, to = 0; int step = 1800; std::vector<ChartPoint> points; };
struct TempChart { String id; ChartSeries series; };
struct HomeCharts {
  bool ok = false;
  uint32_t at = 0;
  std::vector<TempChart> temps;
  ChartSeries energy;
  bool energyComplete = false;
};
struct MonitorPreset { String id, name; bool canApply = false, active = false; };
// Cena de exibição vinda de /api/panel (display_scenes). Só apresentação:
// escolher cena não aciona luz, TV, PC nem console.
struct SceneWidget { String id, kind; int col = 0, row = 0, w = 4, h = 2; };
struct SceneItem { String id, name, layout; bool enabled = false; int brightness = -1;  // -1: Pi antigo, sem brilho publicado
                   std::vector<SceneWidget> widgets; };  // só o Personalizado publica composição
// Futebol (bloco compacto "football" do /api/panel, somente leitura).
// Gols/minuto -1 = não publicado; a tela nunca inventa placar. Listas já
// vêm limitadas do parse (PanelParse.h). present=false = Pi antigo, sem o
// bloco: a página mostra "sem leitura" em vez de quebrar.
struct FootballMatch {
  String league, home, away, status;
  int homeGoals = -1, awayGoals = -1, minute = -1;
  long start = 0;          // epoch do início (próximos); 0 = não publicado
  bool favorite = false;   // só nos próximos, como o Pi publica
};
struct FootballStandingRow { int pos = 0; String team; int points = 0, played = 0; };
struct FootballData {
  bool present = false, ok = false;
  long at = 0;             // epoch da coleta no Pi
  int ageS = -1;           // idade declarada/derivada em s (-1 = desconhecida)
  String source;
  std::vector<FootballMatch> live, next, recent;
  String standingsLeague;
  std::vector<FootballStandingRow> standings;
  String notification;     // aviso recente publicado pelo Pi ("" = nenhum)
  long notificationAt = 0;
};
// Fase 1 (blocos energy_estimate/adaptive_lights do /api/panel, somente
// leitura). present=false = Pi antigo sem o bloco: a tela mostra
// "sem leitura" em vez de inventar número. Estimado é sempre rotulado
// como estimado, separado do medido das tomadas.
struct Phase1Data {
  bool energyPresent = false;
  float wattsNow = 0, todayKwh = 0, monthKwh = 0, sessionKwh = 0;
  bool adaptivePresent = false, adaptiveEnabled = false;
  bool adaptiveObserveOnly = true, adaptiveNight = false, adaptivePaused = false;
  int adaptiveBri = -1, adaptiveTempK = 0;
};
struct EnergyDay { String date; float kwh; bool hasData = false; };
struct EnergyDevice { String id, name; bool online = false, present = false, hasData = false, todayHasData = false; float today = 0, total = 0; std::vector<EnergyDay> days; };

struct PanelData {
  bool homeFresh = false, motionOnline = false, tvPowerKnown = false;
  bool ok = false;
  uint32_t signature = 0;   // assinatura dos dados visíveis (PanelDirty.h)
  long piTime = 0;
  uint32_t gotAt = 0;
  bool cameraConfigured = false; std::vector<int> cameraChannels;
  long wAt = 0;
  bool wOk = false; String city, wText; float wTemp = 0; std::vector<Day> days;
  std::vector<Temp> temps; std::vector<Door> doors; std::vector<Plug> plugs;
  bool hasMotion = false; String motionName; long lastSeen = 0; std::vector<long> motionToday;
  std::vector<Event> events;
  bool cobOk = false, cobOn = false; int cobBri = 0;
  bool ceilingConfigured = false, ceilingOk = false, ceilingOn = false; int ceilingBri = 0;
  bool wsOk = false, wsOn = false; int wsBri = 0; int wsR = 0, wsG = 0, wsB = 0;
  bool partyConfigured = false, partyOk = false, partyOn = false, partyBusy = false, partyAnim = false;
  int partyBri = 0, partyR = 0, partyG = 0, partyB = 0;
  int partyControlsVersion = 0, partySpeed = -1, partyRear = -1, partySound = -1, partyAuracast = -1, partyVerified = -1;
  int partyDetected = 0, partyPowerTotal = 0, partyPowerOk = 0, partyPowerMissing = 0;
  String partyPattern, partyErr;
  std::vector<Color> colors;
  std::vector<LightItem> lights;   // grade de luzes (lights.list do Pi)
  std::vector<Tuya> tuya;
  bool pcOnline = false, pcWaking = false; String pcName;
  bool pcMetricsFresh = false; long pcMetricsAt = 0; String cpuName, gpuName;
  float cpuLoad = NAN, cpuTemp = NAN, gpuLoad = NAN, gpuTemp = NAN, ramLoad = NAN;
  float ramUsed = NAN, ramTotal = NAN, gpuHotspot = NAN, gpuFan = NAN, gpuPower = NAN;
  bool pcRgbOn = false; String pcRgbColor; int pcRgbBri = 0;
  float tarifa = 0;
  // TV do quarto (Google TV)
  bool tvConfigured = false, tvPaired = false, tvConnected = false, tvOn = false, tvMuted = false;
  String tvApp, tvModel, tvErr, tvActiveInput; // opcional: entrada efetivamente observada
  int tvVol = 0, tvVolMax = 0;
  std::vector<String> tvInputs, tvApps;
  std::vector<Remote> remotes;   // LEDs do Controle Universal (IR/RF)
  bool consoleApi = false;
  std::vector<Console> consoles;
  bool shutdownApi = false, shutdownCanStart = false, shutdownCanCancel = false, shutdownDone = false, shutdownOk = true;
  String shutdownJob, shutdownMessage;
  std::vector<ShutdownRow> shutdownRows;
  std::vector<ShutdownGroup> shutdownGroups;
  std::vector<TemperatureSensor> temperatureSensors;
  HomeCharts charts;
  std::vector<EnergyDevice> energyDevices;
  std::vector<MonitorPreset> monitorPresets;
  bool scenesOk = false;
  uint32_t scenesRev = 0;
  String sceneCurrent, sceneDefault, sceneMode;
  String sceneEvent, sceneSource;  // evento confirmado no Pi e origem da cena
  std::vector<SceneItem> scenes;
  bool monitorReady = false, piRebootReady = false, piRebootPending = false;
  String monitorChange, monitorState, monitorMessage, piToken, piError;
  long monitorExpires = 0;
  float monitorRemaining = 0;
  float energyTotal = 0, energyToday = 0, energyCost = 0;
  bool energyHasData = false, energyTodayHasData = false;
  std::vector<Game> playing, recent;
  FootballData football;
  Phase1Data phase1;
};

struct Cmd { String path, body; uint32_t queuedAt; uint32_t seq = 0; String lightId; };

struct ImgBytes { String path; uint8_t* buf; size_t len; };

struct Button { int x, y, w, h; std::function<void()> fn; int ox = 0; int skew = 0; };   // ox: página antiga; skew: diagonal Persona do bloco

struct Thumb { String path; int w, h; LGFX_Sprite* spr; bool bad; };

enum Tab { T_CASA, T_LUZES, T_LEDS, T_PC, T_TV, T_JOGOS, T_CONSOLES, T_SHUTDOWN, T_HISTORY, T_PANEL, T_CAMERAS, T_HOME, T_CASA_MENU, T_EQUIP_MENU, T_COUNT };

