// GameHub Guition — eventos do Pi por long-polling e token de comando.
//
// Escolha: long-polling em vez de SSE. No ESP32 uma conexão SSE infinita é
// frágil (meia-aberta difícil de detectar, parse de ping/evento, socket
// preso durante OTA); o pedido GET /api/events/wait?since=N&timeout=10 é
// curto, limitado e reconecta naturalmente. Ao saber que a versão mudou, a
// placa busca /api/panel na hora (fetchNow); a consulta periódica vira
// reserva de 45 s. Se o canal falhar (Pi antigo sem o endpoint, rede fora),
// a reserva volta aos 5 s de hoje — nunca pior que o comportamento atual.
//
// Frescor para comandar: a resposta "sem mudança" do long-polling prova que
// o cache é o estado atual do Pi, então ela renova o carimbo de frescor
// (aliveAt) usado no lugar da idade do /api/panel. O timeout de 10 s fica
// abaixo do limiar de 15 s do modo offline, sem janela de bloqueio. Mudança
// anunciada NÃO renova: primeiro busca o estado novo, depois comanda.
//
// Prioridade: a espera aborta se OTA ou comando começar; a fila de comandos
// e a OTA nunca esperam o canal de eventos. Falha de rede espera com
// recuo crescente (1 s → 30 s). Portões/fechaduras seguem somente leitura:
// isto só dispara leitura de /api/panel.
//
// Token: comando POST leva X-GameHub-Token só quando há token provisionado
// (PanelSecrets.h, fora do Git — ver PanelSecrets.example.h). Sem token, o
// firmware se comporta como hoje.
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_events.cpp simula relógio e respostas do Pi.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace panelevents {

static constexpr int WAIT_TIMEOUT_S = 10;          // espera pedida ao Pi
static constexpr uint32_t RESERVE_MS = 45000;      // reserva com canal são
static constexpr uint32_t FALLBACK_MS = 5000;      // reserva sem canal (hoje)
static constexpr uint32_t MONITOR_FAST_MS = 1000;  // confirmação de monitores
static constexpr uint32_t BACKOFF_MIN_MS = 1000;
static constexpr uint32_t BACKOFF_MAX_MS = 30000;
static constexpr uint32_t ABORT_RETRY_MS = 1000;   // após abortar p/ comando/OTA
static constexpr const char* TOKEN_HEADER = "X-GameHub-Token";
// Identificação da placa nas consultas ao Pi: o servidor aprende o IP da
// Guition para a OTA pelo navegador (guition_ota.py). Não é credencial.
static constexpr const char* PANEL_HEADER = "X-GameHub-Panel";
static constexpr const char* PANEL_ID = "guition";

inline bool shouldSendToken(const char* token) { return token && token[0] != '\0'; }

enum class Outcome { Changed, Timeout, Failed, Aborted };

struct Tracker {
  long seen = -1;          // última versão conhecida do estado do Pi
  int failures = 0;        // falhas seguidas do canal
  bool healthy = false;    // última espera respondeu (Changed/Timeout)
  uint32_t nextTryAt = 0;  // recuo: não tentar antes disto
  uint32_t aliveAt = 0;    // última prova de que o cache é o estado atual
  uint32_t lastOkAt = 0;   // última resposta válida (mudança ou timeout)
};

inline uint32_t backoffMs(int failures) {
  if (failures <= 1) return BACKOFF_MIN_MS;
  uint32_t ms = BACKOFF_MIN_MS << (failures - 1 > 5 ? 5 : failures - 1);
  return ms > BACKOFF_MAX_MS ? BACKOFF_MAX_MS : ms;
}

// Só espera com Wi-Fi de pé, sem OTA e sem comando em andamento, e fora do
// recuo. Comparação com sinal: segura na virada do millis().
inline bool shouldWait(const Tracker& t, uint32_t now, bool wifiConnected,
                       bool otaUploading, bool commandBusy) {
  return wifiConnected && !otaUploading && !commandBusy &&
         (int32_t)(now - t.nextTryAt) >= 0;
}

// Registra o desfecho de uma espera; devolve true se deve buscar /api/panel já.
inline bool onResult(Tracker& t, Outcome outcome, long version, uint32_t now) {
  switch (outcome) {
    case Outcome::Changed:
      t.healthy = true;
      t.lastOkAt = now;   // servidor vivo, mesmo com dado novo a buscar
      t.failures = 0;
      if (version > t.seen) { t.seen = version; return true; }
      t.aliveAt = now;   // anúncio repetido: cache continua sendo o atual
      return false;
    case Outcome::Timeout:
      t.healthy = true;
      t.lastOkAt = now;
      t.failures = 0;
      if (version > t.seen) { t.seen = version; return true; }  // defensivo
      t.aliveAt = now;
      return false;
    case Outcome::Failed:
      t.healthy = false;
      t.failures++;
      t.nextTryAt = now + backoffMs(t.failures);
      return false;
    case Outcome::Aborted:
      // Comando/OTA venceu a espera: tenta de novo logo, sem contar falha
      // nem derrubar a saúde do canal (a busca do comando renova o frescor).
      t.nextTryAt = now + ABORT_RETRY_MS;
      return false;
  }
  return false;
}

// Intervalo da consulta periódica de reserva.
inline uint32_t reserveMs(bool channelHealthy, bool monitorFast) {
  if (monitorFast) return MONITOR_FAST_MS;
  return channelHealthy ? RESERVE_MS : FALLBACK_MS;
}

// Extrai version/changed do JSON de /api/events/wait (resposta pequena e de
// formato conhecido; qualquer desvio é falha e entra no recuo).
inline bool parseWait(const char* body, long& version, bool& changed) {
  if (!body) return false;
  const char* v = std::strstr(body, "\"version\"");
  const char* c = std::strstr(body, "\"changed\"");
  if (!v || !c) return false;
  v = std::strchr(v, ':');
  c = std::strchr(c, ':');
  if (!v || !c) return false;
  char* end = nullptr;
  version = std::strtol(v + 1, &end, 10);
  if (end == v + 1) return false;
  while (*++c == ' ') {}
  if (std::strncmp(c, "true", 4) == 0) changed = true;
  else if (std::strncmp(c, "false", 5) == 0) changed = false;
  else return false;
  return true;
}

}  // namespace panelevents
