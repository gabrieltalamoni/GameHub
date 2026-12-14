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
//
// Mapa (item 11 — modularização sem mudança de comportamento): os blocos
// grandes vivem em headers incluídos no ponto em que o código estava, como
// já era o padrão do projeto (PanelHome26.h, PanelAssetUpdateIo.h etc.):
//   PanelSettings.h  configuração/NVS e importação do microSD
//   PanelParse.h     leitura do /api/panel (parsePanel)
//   PanelNet.h       fila de comandos, HTTP e tarefas de rede
//   PanelPages.h     páginas internas (Casa, Luzes, PC, Consoles, TV...)
//   PanelWeb.h       Wi-Fi e servidor HTTP da placa
// Neste arquivo ficam aparência/helpers, globais de dados, quadro/toque,
// capas, peças de desenho, montagem do quadro (render 2.5/2.6), setup/loop.
// Os headers puros de regra (PanelBrightness.h, PanelOffline.h etc.) não
// dependem de Arduino e têm testes de host em firmware/tests/.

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
#include "PanelEvents.h"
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
#include <algorithm>
#include <functional>
#include <vector>

#include "PanelSettings.h"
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
// Canal de eventos (eventsTask em PanelNet.h): saúde p/ a reserva periódica,
// carimbo da última prova de que o cache é o estado atual (aliveAt) e da
// última resposta válida qualquer (lastOkAt = servidor vivo).
static volatile bool eventsHealthy = false;
static volatile uint32_t eventsAliveAt = 0;
static volatile uint32_t eventsLastOkAt = 0;
// Servidor vivo ≠ dado atual: com eventos saudáveis o /api/panel só vem na
// reserva de 45 s, então idade do painel sozinha nunca declara offline.
static bool serverAliveNow() {
  return paneloffline::serverAlive(D.gotAt, eventsLastOkAt, millis());
}
static bool dataCurrentNow() {
  return D.ok && paneloffline::dataCurrent(D.gotAt, eventsAliveAt, millis());
}
static bool dataCacheNow() { return D.ok && serverAliveNow() && !dataCurrentNow(); }
static String netErr = "Conectando ao Raspberry Pi...";
// Indicador de portão/janela: resume D.doors (somente leitura) com a
// anti-oscilação de PanelIdleAlert.h. Dado fresco exige Pi respondendo E
// home_status recente; senão congela como cache.
#include "PanelLightState.h"
#include "PanelParse.h"
#include "PanelNet.h"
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

static bool personaPage = false;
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
  if (personaPage && f == F_L) {
    g26Text(s, x, y, F26_P34, color, maxW, datum);
    return;
  }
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
  if (personaPage) {
    g26Fill(x, y, w, h, 0x2B3444u);
    g26Fill(x + 2, y + 2, w - 4, h - 4, 0x141922u);
    g26Fill(x, y, 6, h, border == C_LINE ? 0xD90429u : border);
    if (label) g26Text(label, x + 20, y + 14, F26_P25, C_TEXT, w - 40);
    return;
  }
  cv->fillRoundRect(x + 3, y + 6, w, h, 18, 0x05070Du);          // sombra
  cv->fillRoundRect(x, y, w, h, 18, C_PANEL);
  cv->fillRoundRect(x + 2, y + 2, w - 4, 40, 16, mix(C_PANEL, 0xFFFFFFu, 0.025f));   // brilho no topo
  cv->fillRect(x + 2, y + 26, w - 4, 16, C_PANEL);
  cv->drawRoundRect(x, y, w, h, 18, border);
  if (label) text(label, x + 20, y + 16, F_S, C_DIM);
}

// ---- Botões tocáveis: cada desenho registra a área e o que fazer ----------

static std::vector<Button> buttons;

static void addButton(int x, int y, int w, int h, std::function<void()> fn, int skew = 0) { buttons.push_back({x, y, w, h, fn, 0, skew}); }

static void drawButton(int x, int y, int w, int h, const String& label, uint32_t bg, uint32_t fg,
                       std::function<void()> fn, const lgfx::IFont* f = F_M, uint32_t border = 0) {
  if (personaPage) {
    uint32_t fill = bg == C_ACCENT ? 0xD90429u : bg == C_PANEL2 ? 0x222B39u : bg;
    for (int row = 0; row < h; ++row) {
      int offset = row * 8 / h;
      g26Fill(x + offset, y + row, w - 8, 1, border ? border : fill);
      if (border && row >= 2 && row < h - 2) g26Fill(x + offset + 2, y + row, w - 12, 1, fill);
    }
    g26Text(label, x + w / 2, y + h / 2, f == F_S ? F26_R20 : F26_P25, fg, w - 22, middle_center);
    addButton(x, y, w, h, fn);
    return;
  }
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

#include "PanelPages.h"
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
  bool online=D.pcOnline && D.monitorReady && dataCurrentNow() && !commandBusy;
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
#include "PanelPersona.h"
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

static void drawLegacyScaledPersona() {
  if (!pageReady) { drawLegacyPage(); return; }
  pageCanvas.fillScreen(persona::BG);
  cv = &pageCanvas; W = PAGE_W; g26Use(pageMap);
  size_t first = buttons.size();
  personaPage = true;
  drawLegacyPage();
  personaPage = false;
  cv = &frame; W = SCREEN_W; g26Use(frameMap);
  const float scale = 936.0f / PAGE_W;
  pageCanvas.setPivot(PAGE_W / 2, H / 2);
  pageCanvas.pushRotateZoom(&frame, 768, 84 + H * scale / 2, 0, scale, scale);
  for (size_t i = first; i < buttons.size(); i++) {
    buttons[i].x = 300 + (int)(buttons[i].x * scale);
    buttons[i].y = 84 + (int)(buttons[i].y * scale);
    buttons[i].w = max(24, (int)(buttons[i].w * scale));
    buttons[i].h = max(24, (int)(buttons[i].h * scale));
    buttons[i].ox = 300;
  }
}
static void syncPersona() {
  persona::uiStyle = cfgS.uiStyle;
  persona::night = cfgS.personaNight;
  persona::color = cfgS.personaColor;
  panelfeedback::setNeutralFeedback(persona::active() && persona::neutral());
  persona::idleStyle = cfgS.idleStyle;
  persona::persist = []() {
    cfgS.uiStyle = persona::uiStyle;
    cfgS.personaNight = persona::night;
    cfgS.personaColor = persona::color;
    cfgS.idleStyle = persona::idleStyle;
    saveSettings();
  };
  persona::previewIdle = []() { showIdleClock(); };
  persona::backTo25 = []() {
    if (!confirmed("ui25")) return;
    setUi26(false);
  };
  persona::drawLegacyScaled = []() { drawLegacyScaledPersona(); };
}

static void render() {
  panelfeedback::clearPress(pressMark);   // quadro completo apaga o destaque do toque
  buttons.clear();
  if (tab != T_LUZES) { partyDetails = false; lightDetailId = ""; }
  g26Use(frameMap);
  sceneTitleOverride = "";
  if (tab != T_HOME && tab != T_JOGOS) scenePicker = false;
  if (!cfgS.ui26) { render25(); return; }
  syncPersona();
  if (idleClock) {
    if (panelidle::normalize(cfgS.idleStyle) == panelidle::Style::Persona) persona::idle();
    else drawIdleClock26(panelidle::normalize(cfgS.idleStyle));
    if (!apMode) paneloffline::drawBadge26(offlineTracker, millis());
    present(); dirty = false; return;
  }
  if (!apMode && persona::active()) {
    persona::render();
    if (!apMode) paneloffline::drawBadge26(offlineTracker, millis());
    drawToast();
    if (!apMode) drawFeedbackOverlay();
    present(); dirty = false; return;
  }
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
    // Seletor do descanso 2.6 em blocos grandes, sobre o botão antigo de
    // relógio da página legada (removido da lista para não sombrear o toque).
    buttons.erase(std::remove_if(buttons.begin(), buttons.end(),
                                 [](const Button& b) { return b.y >= 716; }),
                  buttons.end());
    g26Fill(G6_PAGE_X + 1, 716, SCREEN_W - G6_PAGE_X - 1, 84, G6_BG);
    drawIdleStyleSelector26(98, 724, 1158, panelidle::normalize(cfgS.idleStyle),
        [](panelidle::Style style) {
          cfgS.idleStyle = (int)style; saveSettings(); dirty = true;
          toast(String("Descanso: ") + panelidle::label(style));
        },
        []() { showIdleClock(); });
    bool asking = confirmKey == "ui25" && millis() - confirmAt < 5000;
    g26Round(944, 656, 150, 44, 8, G6_SURF);
    g26Text("Estilo Persona", 1019, 678, F26_M18, G6_TEXT, 140, middle_center);
    addButton(944, 656, 150, 44, [](){
      cfgS.uiStyle = 1; saveSettings(); dirty = true; toast("Estilo Persona");
    });
    g26Round(1106, 656, 150, 44, 8, asking ? G6_YEL : G6_SURF);
    g26Text(asking ? "Toque de novo" : "Voltar à 2.5", 1181, 678, F26_M18, asking ? G6_BG : G6_TEXT, 140, middle_center);
    addButton(1106, 656, 150, 44, [](){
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

#include "PanelWeb.h"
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
  // Comando de luz otimista: rede pela fila de comandos, aviso por toast.
  lightDispatch = [](const String& body, const String& id, uint32_t seq) {
    return sendLightQueued(body, id, seq);
  };
  lightNotify = [](const String& message) { toast(message); };
  startWifi();
  lastInteractionAt=millis();
  // Token compilado (PanelSecrets.h, fora do Git) também protege a OTA
  // pelo navegador; vazio deixa o endpoint indisponível, sem quebrar o
  // caminho do código da tela.
  panelOta.setup(web,[](){return !commandBusy && !panelasset::busy(assetUpdate);},
                 [](){dirty=true; if(panelOta.uploading)render();},
                 GAMEHUB_COMMAND_TOKEN);
  web.on("/", handleRoot);
  web.on("/save", HTTP_POST, handleSave);
  web.on("/api/status", HTTP_GET, []() {
    web.send(200, "application/json", String("{\"build\":\"2026-12-12-guition-v2.7.0-persona\",\"firmware\":\"2.7.0\",\"style\":\"") + (persona::active() ? "persona" : "classic") + String("\",\"ui\":\"") + (persona::active() ? "2.7" : cfgS.ui26 ? "2.6" : "2.5") + "\",\"tabs\":" + String(T_COUNT) +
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
  // Eventos por long-polling: prioridade igual, mas aborta a espera se
  // comando/OTA começar — nunca segura a fila nem a atualização.
  xTaskCreatePinnedToCore(eventsTask, "events", 8192, nullptr, 0, nullptr, 0);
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
      if(idleClock && !cfgS.ui26) {
        // Descanso 2.5: toque longo sobre um cartão de atalho abre
        // Iluminação/Câmeras direto. Na 2.6 não há atalhos: qualquer
        // toque acorda ao soltar, consumido.
        panelidlealert::gestureDown(idleGesture, sx, sy, ev.at);
      }
      else if (!apMode) {
        // Confirmação imediata: borda no botão sob o dedo, sobre o quadro
        // atual, sem esperar o próximo render.
        for (auto& b : buttons)
          if (sx >= b.x && sx < b.x + b.w && sy >= b.y && sy < b.y + b.h) {
            panelfeedback::startPress(pressMark, {b.x, b.y, b.w, b.h, b.skew}, millis());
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
        if (idleClock && (cfgS.ui26 || panelidlealert::gestureUp(idleGesture))) {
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
            lastPressedRect = {b.x, b.y, b.w, b.h, b.skew}; lastPressedAt = millis();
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
  if (idleClock && touching && !cfgS.ui26) {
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
  // Luzes otimistas: resultados da rede, despacho após a coalescência,
  // timeouts com reversão e troca do selo enviando -> aguardando.
  {
    std::vector<LightResult> results;
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    results.swap(lightResults);
    xSemaphoreGive(dataMutex);
    if (lightTick(millis(), results)) dirty = true;
    std::vector<uint32_t> done;
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    done.swap(genericDone);
    xSemaphoreGive(dataMutex);
    for (uint32_t seq : done)
      if (seq == pendingMarkSeq && panelfeedback::finishPending(pendingMark))
        dirty = true;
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
    // Cache retido/confirmação de luz aceita pelo estado seguinte.
    if (lightObserve(D.lights, millis())) dirty = true;
    if (changed) dirty = true;
    else panelhealth::noteFrameSkipped(health);
  }
  // Modo offline gracioso: declara só com falha repetida/Wi-Fi caído por
  // 10 s; o selo pede quadro ao aparecer/sumir/trocar de causa e depois só
  // quando o minuto do "há X min" vira (junto do quadro do relógio).
  if (!apMode) {
    uint32_t lastServerOkAt = D.gotAt > eventsLastOkAt ? D.gotAt : eventsLastOkAt;
    if (paneloffline::observe(offlineTracker, millis(),
                              WiFi.status() == WL_CONNECTED, netFailCount,
                              serverAliveNow(), lastServerOkAt))
      dirty = true;
    // Transição vivo/atual pede um quadro (indicador e selos mudam); fora
    // disso, nada de redesenhar por idade: com eventos a cada ~10 s o
    // estado fica estável entre as reservas de 45 s do /api/panel.
    static int lastAliveState = -1;
    int aliveState = (serverAliveNow() ? 2 : 0) + (dataCurrentNow() ? 1 : 0);
    if (aliveState != lastAliveState) { lastAliveState = aliveState; dirty = true; }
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
  if (cfgS.ui26 && persona::active()) {
    static int lastIntensityAlpha = -1, lastIntensityKey = -2, lastIntensityPct = -1;
    int alpha = panelpersona::intensityAlpha(persona::intensity, millis());
    if (alpha != lastIntensityAlpha || persona::intensity.key != lastIntensityKey ||
        persona::intensity.percent != lastIntensityPct) {
      lastIntensityAlpha = alpha;
      lastIntensityKey = persona::intensity.key;
      lastIntensityPct = persona::intensity.percent;
      if (alpha > 0 || lastIntensityAlpha == 0) dirty = true;
    }
  }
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
