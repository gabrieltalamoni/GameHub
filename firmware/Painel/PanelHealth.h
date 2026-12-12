// GameHub Guition — telemetria de saúde do painel (diagnóstico local).
//
// Contadores e agregados leves em RAM para diagnosticar lentidão sem
// depender de relato do dono: quadros desenhados/pulados, render médio e
// máximo numa janela móvel, toques com/sem botão, quedas e reconexões de
// Wi-Fi com tempo offline acumulado, mínimos de heap/PSRAM observados e um
// anel de amostras recentes (uma a cada 30 s, ~30 min) exposto no
// /api/status da placa.
//
// Nada aqui grava em flash/NVS: o histórico vive na RAM e zera no boot
// (o contador de boots, gravado uma vez por inicialização, fica no
// Painel.ino). Nenhum dado sensível entra: sem SSID, senha, token ou MAC.
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_health.cpp. Quem chama alimenta o Tracker na
// tarefa da tela; as buscas ao Pi são contadas à parte (variáveis voláteis
// da tarefa de rede) e só lidas na hora de publicar.
#pragma once
#include <cstdint>
#include <cstdio>

namespace panelhealth {

// Janela móvel do render: últimos 32 quadros desenhados.
static constexpr int RENDER_WINDOW = 32;
// Anel de amostras recentes: uma a cada 30 s, 60 amostras (~30 min).
static constexpr int SAMPLE_RING = 60;
static constexpr uint32_t SAMPLE_EVERY_MS = 30000;

struct Sample {
  uint32_t uptimeS = 0;     // segundos desde o boot (sem virada de millis)
  uint32_t renderAvgMs = 0; // render médio da janela no momento da amostra
  uint32_t heapFree = 0;
  uint32_t psramFree = 0;
  bool wifiConnected = false;
  uint32_t panelFails = 0;  // falhas seguidas de /api/panel
};

struct Tracker {
  // Uptime acumulado sem virada: observe() soma os deltas de millis().
  bool started = false;
  uint32_t lastObserveAt = 0;
  uint64_t uptimeMs = 0;

  // Quadros e render.
  uint32_t framesDrawn = 0;
  uint32_t framesSkipped = 0;
  uint32_t renderWindow[RENDER_WINDOW] = {};
  int renderWindowCount = 0;
  int renderWindowNext = 0;
  uint64_t renderWindowSum = 0;
  uint32_t renderMaxEverMs = 0;
  uint32_t presentCount = 0;
  uint64_t presentSumMs = 0;
  uint32_t presentMaxMs = 0;

  // Toques: recebidos (down), que acertaram botão, válidos sem botão e
  // ignorados (fantasma/curto/consumido pelo descanso).
  uint32_t touches = 0;
  uint32_t touchesHit = 0;
  uint32_t touchesMiss = 0;
  uint32_t touchesIgnored = 0;

  // Wi-Fi: quedas depois da primeira conexão, reconexões e tempo offline.
  bool wifiSeen = false;
  bool wifiConnected = false;
  bool wifiEverConnected = false;
  uint32_t wifiDrops = 0;
  uint32_t wifiReconnects = 0;
  uint64_t wifiOfflineMs = 0;    // acumulado já encerrado
  uint32_t wifiOfflineSince = 0; // início da queda atual (millis)

  // Memória: mínimos observados (0 = ainda sem amostra).
  uint32_t heapFreeMin = 0;
  uint32_t heapBlockMin = 0;
  uint32_t psramFreeMin = 0;
  uint32_t psramBlockMin = 0;

  // Anel de amostras recentes.
  Sample samples[SAMPLE_RING];
  int sampleCount = 0;
  int sampleNext = 0;
  uint32_t lastSampleAt = 0;
  bool sampled = false;
};

// Chamar a cada volta do laço (custo: uma subtração e uma soma). Mantém o
// uptime correto mesmo depois da virada de millis() (~49 dias).
inline void observe(Tracker& t, uint32_t now) {
  if (!t.started) {
    t.started = true;
    t.lastObserveAt = now;
    return;
  }
  t.uptimeMs += (uint32_t)(now - t.lastObserveAt);
  t.lastObserveAt = now;
}

inline uint32_t uptimeSeconds(const Tracker& t) {
  return (uint32_t)(t.uptimeMs / 1000u);
}

inline void noteFrameDrawn(Tracker& t, uint32_t renderMs) {
  t.framesDrawn++;
  if (t.renderWindowCount == RENDER_WINDOW)
    t.renderWindowSum -= t.renderWindow[t.renderWindowNext];
  else
    t.renderWindowCount++;
  t.renderWindow[t.renderWindowNext] = renderMs;
  t.renderWindowSum += renderMs;
  t.renderWindowNext = (t.renderWindowNext + 1) % RENDER_WINDOW;
  if (renderMs > t.renderMaxEverMs) t.renderMaxEverMs = renderMs;
}

inline void noteFrameSkipped(Tracker& t) { t.framesSkipped++; }

inline uint32_t renderAvgMs(const Tracker& t) {
  return t.renderWindowCount
             ? (uint32_t)(t.renderWindowSum / (uint64_t)t.renderWindowCount)
             : 0;
}

inline uint32_t renderMaxWindowMs(const Tracker& t) {
  uint32_t m = 0;
  for (int i = 0; i < t.renderWindowCount; i++)
    if (t.renderWindow[i] > m) m = t.renderWindow[i];
  return m;
}

inline void notePresent(Tracker& t, uint32_t presentMs) {
  t.presentCount++;
  t.presentSumMs += presentMs;
  if (presentMs > t.presentMaxMs) t.presentMaxMs = presentMs;
}

inline uint32_t presentAvgMs(const Tracker& t) {
  return t.presentCount ? (uint32_t)(t.presentSumMs / t.presentCount) : 0;
}

inline void noteTouchDown(Tracker& t) { t.touches++; }
inline void noteTouchHit(Tracker& t) { t.touchesHit++; }
inline void noteTouchMiss(Tracker& t) { t.touchesMiss++; }
inline void noteTouchIgnored(Tracker& t) { t.touchesIgnored++; }

// Estado do Wi-Fi a cada volta do laço (ou a cada conferência). A primeira
// conexão não conta como reconexão; queda só conta depois de já ter
// conectado uma vez. O tempo offline conta desde a primeira observação
// desconectada, inclusive a espera inicial do boot.
inline void observeWifi(Tracker& t, uint32_t now, bool connected) {
  observe(t, now);
  if (!t.wifiSeen) {
    t.wifiSeen = true;
    t.wifiConnected = connected;
    if (connected) t.wifiEverConnected = true;
    else t.wifiOfflineSince = now;
    return;
  }
  if (connected == t.wifiConnected) return;
  t.wifiConnected = connected;
  if (!connected) {
    if (t.wifiEverConnected) t.wifiDrops++;
    t.wifiOfflineSince = now;
  } else {
    t.wifiOfflineMs += (uint32_t)(now - t.wifiOfflineSince);
    if (t.wifiEverConnected) t.wifiReconnects++;
    t.wifiEverConnected = true;
  }
}

// Tempo offline total até agora, incluindo a queda em andamento.
inline uint64_t wifiOfflineTotalMs(const Tracker& t, uint32_t now) {
  uint64_t total = t.wifiOfflineMs;
  if (t.wifiSeen && !t.wifiConnected)
    total += (uint32_t)(now - t.wifiOfflineSince);
  return total;
}

inline uint32_t wifiOfflineNowMs(const Tracker& t, uint32_t now) {
  return (t.wifiSeen && !t.wifiConnected)
             ? (uint32_t)(now - t.wifiOfflineSince)
             : 0;
}

static inline void noteMin(uint32_t& slot, uint32_t value) {
  if (value && (!slot || value < slot)) slot = value;
}

// Amostra de memória (chamar a cada poucos segundos, não a cada quadro).
inline void noteMemory(Tracker& t, uint32_t heapFree, uint32_t heapBlock,
                       uint32_t psramFree, uint32_t psramBlock) {
  noteMin(t.heapFreeMin, heapFree);
  noteMin(t.heapBlockMin, heapBlock);
  noteMin(t.psramFreeMin, psramFree);
  noteMin(t.psramBlockMin, psramBlock);
}

// Guarda uma amostra no anel se já passaram SAMPLE_EVERY_MS da anterior.
// Devolve true quando guardou.
inline bool noteSample(Tracker& t, uint32_t now, uint32_t heapFree,
                       uint32_t psramFree, bool wifiConnected,
                       uint32_t panelConsecutiveFails) {
  observe(t, now);
  if (t.sampled && (uint32_t)(now - t.lastSampleAt) < SAMPLE_EVERY_MS)
    return false;
  t.sampled = true;
  t.lastSampleAt = now;
  Sample& s = t.samples[t.sampleNext];
  s.uptimeS = uptimeSeconds(t);
  s.renderAvgMs = renderAvgMs(t);
  s.heapFree = heapFree;
  s.psramFree = psramFree;
  s.wifiConnected = wifiConnected;
  s.panelFails = panelConsecutiveFails;
  t.sampleNext = (t.sampleNext + 1) % SAMPLE_RING;
  if (t.sampleCount < SAMPLE_RING) t.sampleCount++;
  return true;
}

// Amostra i da mais antiga (0) para a mais nova, já com a virada do anel.
inline const Sample& sampleAt(const Tracker& t, int i) {
  int start = (t.sampleNext - t.sampleCount + SAMPLE_RING) % SAMPLE_RING;
  return t.samples[(start + i) % SAMPLE_RING];
}

// Nome curto do motivo do último boot (esp_reset_reason() do ESP-IDF).
inline const char* resetReasonName(int reason) {
  switch (reason) {
    case 1: return "poweron";
    case 2: return "external";
    case 3: return "software";
    case 4: return "panic";
    case 5: return "int_wdt";
    case 6: return "task_wdt";
    case 7: return "wdt";
    case 8: return "deepsleep";
    case 9: return "brownout";
    case 10: return "sdio";
    default: return "unknown";
  }
}

// "2 d 3 h", "3 h 12 min", "12 min", "45 s" — para a tela de diagnóstico.
inline void formatUptime(uint32_t seconds, char* out, size_t outSize) {
  if (!out || !outSize) return;
  uint32_t d = seconds / 86400u, h = (seconds % 86400u) / 3600u;
  uint32_t m = (seconds % 3600u) / 60u, s = seconds % 60u;
  if (d) std::snprintf(out, outSize, "%u d %u h", (unsigned)d, (unsigned)h);
  else if (h) std::snprintf(out, outSize, "%u h %u min", (unsigned)h, (unsigned)m);
  else if (m) std::snprintf(out, outSize, "%u min", (unsigned)m);
  else std::snprintf(out, outSize, "%u s", (unsigned)s);
}

}  // namespace panelhealth
