#pragma once
// GameHub Guition — configuração da placa: estrutura Settings (cfgS), leitura
// e gravação na NVS e importação do Wi-Fi do microSD na primeira vez.
// Extraído do Painel.ino sem mudança de comportamento (item 11): é incluído
// no mesmo ponto em que o código vivia, depois dos includes do topo
// (board_hal, Model, PanelOta, Preferences). As chaves da NVS e os padrões
// são os mesmos de antes; segredos continuam só na NVS, fora do Git.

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
  int    idleStyle = 0;            // descanso 2.6: 0 Grade, 1 Noite, 2 Fusão, 3 Persona
  int    uiStyle = 0;              // visual 2.6: 0 atual, 1 Persona (padrao atual)
  bool   personaNight = false;     // vermelho Persona contido a noite
  int    personaColor = 0;         // cor Persona: 0 vermelho (padrao), 1 neutro grafite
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
  cfgS.idleStyle = prefs.getInt("idleStyle", 0);
  cfgS.uiStyle = prefs.getInt("uiStyle", 0);
  cfgS.personaNight = prefs.getBool("personaNight", false);
  cfgS.personaColor = prefs.getInt("personaColor", 0);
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
  prefs.putInt("idleStyle", cfgS.idleStyle);
  prefs.putInt("uiStyle", cfgS.uiStyle);
  prefs.putBool("personaNight", cfgS.personaNight);
  prefs.putInt("personaColor", cfgS.personaColor);
  prefs.end();
}
