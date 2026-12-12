// Testes de host da telemetria de saúde (janela móvel, contadores, anel de
// amostras, Wi-Fi, memória mínima, uptime e overflow de millis).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include "PanelHealth.h"

using namespace panelhealth;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}

int main() {
  Tracker t;
  check("comeca zerado", t.framesDrawn == 0 && renderAvgMs(t) == 0 &&
        renderMaxWindowMs(t) == 0 && uptimeSeconds(t) == 0);

  // Render: média e máximo da janela, máximo de sempre.
  noteFrameDrawn(t, 100);
  noteFrameDrawn(t, 200);
  noteFrameDrawn(t, 300);
  check("quadros contados", t.framesDrawn == 3);
  check("media da janela", renderAvgMs(t) == 200);
  check("maximo da janela", renderMaxWindowMs(t) == 300);
  check("maximo de sempre", t.renderMaxEverMs == 300);
  noteFrameSkipped(t);
  noteFrameSkipped(t);
  check("quadros pulados contados", t.framesSkipped == 2);

  // Janela móvel: depois de encher, o quadro velho sai da média e do máximo
  // da janela, mas o máximo de sempre fica.
  Tracker w;
  noteFrameDrawn(w, 900);  // pico antigo
  for (int i = 0; i < RENDER_WINDOW; i++) noteFrameDrawn(w, 100);
  check("janela cheia descarta o velho da media", renderAvgMs(w) == 100);
  check("janela cheia descarta o velho do maximo", renderMaxWindowMs(w) == 100);
  check("maximo de sempre preserva o pico", w.renderMaxEverMs == 900);
  check("contador de quadros nao satura na janela",
        w.framesDrawn == (uint32_t)RENDER_WINDOW + 1);

  // Present (envio à tela): média e máximo.
  notePresent(t, 10);
  notePresent(t, 30);
  check("present medio e maximo", presentAvgMs(t) == 20 && t.presentMaxMs == 30);

  // Toques.
  noteTouchDown(t); noteTouchHit(t);
  noteTouchDown(t); noteTouchMiss(t);
  noteTouchDown(t); noteTouchIgnored(t);
  check("toques contados por desfecho",
        t.touches == 3 && t.touchesHit == 1 && t.touchesMiss == 1 &&
        t.touchesIgnored == 1);

  // Uptime com virada de millis(): deltas somam sem voltar no tempo.
  Tracker u;
  observe(u, 0xFFFFF000u);
  observe(u, 0xFFFFF000u + 60000u);   // cruza a virada
  observe(u, 0xFFFFF000u + 120000u);
  check("uptime atravessa a virada de millis", uptimeSeconds(u) == 120);

  // Wi-Fi: espera inicial não é queda nem reconexão; queda depois de
  // conectar conta, e o tempo offline acumula entre quedas.
  Tracker n;
  observeWifi(n, 1000, false);            // boot ainda sem rede
  check("espera inicial nao e queda", n.wifiDrops == 0 && n.wifiReconnects == 0);
  check("offline inicial conta no total", wifiOfflineTotalMs(n, 11000) == 10000);
  check("offline atual durante a espera", wifiOfflineNowMs(n, 11000) == 10000);
  observeWifi(n, 21000, true);            // primeira conexão
  check("primeira conexao nao e reconexao", n.wifiReconnects == 0);
  check("offline inicial acumulado", wifiOfflineTotalMs(n, 21000) == 20000);
  check("conectado zera o offline atual", wifiOfflineNowMs(n, 21000) == 0);
  observeWifi(n, 31000, false);           // queda de verdade
  observeWifi(n, 36000, false);           // continua caído, sem contar de novo
  check("queda conta uma vez", n.wifiDrops == 1);
  observeWifi(n, 46000, true);            // reconectou após 15 s
  check("reconexao contada", n.wifiReconnects == 1);
  check("offline acumula as duas esperas", wifiOfflineTotalMs(n, 46000) == 35000);
  observeWifi(n, 56000, false);
  check("segunda queda soma ao total em andamento",
        n.wifiDrops == 2 && wifiOfflineTotalMs(n, 66000) == 45000);

  // Wi-Fi com virada de millis() durante a queda.
  Tracker nw;
  observeWifi(nw, 0xFFFFF000u, true);
  observeWifi(nw, 0xFFFFF000u + 5000u, false);
  observeWifi(nw, 0xFFFFF000u + 20000u, true);
  check("queda atravessa a virada de millis",
        nw.wifiDrops == 1 && nw.wifiReconnects == 1 &&
        wifiOfflineTotalMs(nw, 0xFFFFF000u + 20000u) == 15000);

  // Memória: mínimos observados, zero ignorado (sem amostra).
  Tracker m;
  noteMemory(m, 0, 0, 0, 0);
  check("memoria sem amostra fica zero", m.heapFreeMin == 0 && m.psramFreeMin == 0);
  noteMemory(m, 100000, 50000, 8000000, 4000000);
  noteMemory(m, 120000, 40000, 9000000, 3000000);
  noteMemory(m, 90000, 60000, 7000000, 5000000);
  check("minimos de heap e psram",
        m.heapFreeMin == 90000 && m.heapBlockMin == 40000 &&
        m.psramFreeMin == 7000000 && m.psramBlockMin == 3000000);

  // Anel de amostras: respeita o intervalo, gira sem crescer e mantém a
  // ordem da mais antiga para a mais nova.
  Tracker s;
  observe(s, 0);
  noteFrameDrawn(s, 150);
  check("primeira amostra guarda", noteSample(s, 0, 1000, 2000, true, 0));
  check("amostra cedo demais nao guarda", !noteSample(s, 10000, 1000, 2000, true, 0));
  check("amostra no intervalo guarda", noteSample(s, SAMPLE_EVERY_MS, 900, 1900, false, 3));
  check("amostra guarda render medio e falhas",
        sampleAt(s, 0).renderAvgMs == 150 && sampleAt(s, 1).panelFails == 3 &&
        !sampleAt(s, 1).wifiConnected && sampleAt(s, 1).uptimeS == 30);
  for (int i = 2; i < SAMPLE_RING + 5; i++)
    noteSample(s, (uint32_t)i * SAMPLE_EVERY_MS, 1000 + i, 2000, true, 0);
  check("anel nao passa do tamanho", s.sampleCount == SAMPLE_RING);
  check("anel mantem a ordem apos girar",
        sampleAt(s, 0).heapFree == 1005 &&
        sampleAt(s, SAMPLE_RING - 1).heapFree == 1000 + SAMPLE_RING + 4);

  // Motivo do boot e formatação do uptime.
  check("motivo poweron", std::strcmp(resetReasonName(1), "poweron") == 0);
  check("motivo brownout", std::strcmp(resetReasonName(9), "brownout") == 0);
  check("motivo desconhecido", std::strcmp(resetReasonName(99), "unknown") == 0);
  char buf[32];
  formatUptime(45, buf, sizeof(buf));
  check("uptime em segundos", std::strcmp(buf, "45 s") == 0);
  formatUptime(12 * 60, buf, sizeof(buf));
  check("uptime em minutos", std::strcmp(buf, "12 min") == 0);
  formatUptime(3 * 3600 + 12 * 60, buf, sizeof(buf));
  check("uptime em horas e minutos", std::strcmp(buf, "3 h 12 min") == 0);
  formatUptime(2 * 86400 + 3 * 3600, buf, sizeof(buf));
  check("uptime em dias e horas", std::strcmp(buf, "2 d 3 h") == 0);

  std::printf("FALHAS: %d\n", failures);
  return failures ? 1 : 0;
}
