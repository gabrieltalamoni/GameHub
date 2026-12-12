// GameHub Guition — modo offline gracioso (Pi ou Wi-Fi fora do ar).
//
// O painel já guarda a última resposta válida do Pi (PanelData D nunca é
// limpo depois da primeira leitura): sem Pi, as páginas continuam desenhando
// esse cache, o relógio anda pela hora do Pi + relógio da placa (ou NTP) e o
// clima vale enquanto o carimbo dele tiver menos de 1 h. O que faltava era
// dizer isso na tela, sem piscar numa falha isolada:
//
//   - Uma busca que falha não declara offline: só a partir de
//     FAILS_TO_OFFLINE falhas seguidas de /api/panel (a busca roda a cada
//     5 s, então são ~10-20 s de silêncio) o selo aparece. Com o canal de
//     eventos saudável, /api/panel só é buscado na reserva de 45 s: idade
//     do painel, sozinha, não é offline. Servidor vivo (painel OU eventos
//     responderam há pouco) e dado atual (painel recente OU eventos
//     provando "sem mudança") são conceitos separados.
//   - Wi-Fi caído precisa durar WIFI_OFFLINE_MS seguidos: reconexão rápida
//     do rádio não vira aviso.
//   - O tempo do selo conta desde a última resposta válida do Pi (ou, se o
//     painel nunca conectou desde que ligou, desde a primeira falha).
//   - Reconectou (resposta válida), o selo some na hora e os dados frescos
//     assumem; comando só volta a ser aceito com leitura fresca, como antes.
//
// Causa: o código sabe distinguir — Wi-Fi desconectado é "Sem Wi-Fi"; Wi-Fi
// de pé e /api/panel sem responder é "Sem conexão com o Pi".
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_offline.cpp. Quem chama alimenta o Tracker na
// tarefa da tela: noteSuccess() a cada resposta nova e observe() a cada
// volta do laço com o estado do Wi-Fi e as falhas seguidas da tarefa de rede.
#pragma once
#include <cstdint>
#include <cstdio>

namespace paneloffline {

// Falhas seguidas de /api/panel para declarar offline (falha isolada, não).
static constexpr int FAILS_TO_OFFLINE = 2;
// Wi-Fi precisa ficar caído esse tempo seguido para declarar offline.
static constexpr uint32_t WIFI_OFFLINE_MS = 10000;
// Leitura considerada fresca para comandar (mesmo limiar do restante).
static constexpr uint32_t FRESH_MS = 15000;

enum class Cause { None, Wifi, Pi };

struct Tracker {
  bool everOnline = false;   // já recebeu uma resposta válida desde o boot
  bool offline = false;      // selo visível
  Cause cause = Cause::None;
  uint32_t lastOkAt = 0;     // millis() da última resposta válida
  uint32_t firstFailAt = 0;  // millis() do início da sequência de falhas
  bool failing = false;      // há uma sequência de falhas em andamento
};

inline bool recent(uint32_t at, uint32_t now, uint32_t windowMs = FRESH_MS) {
  return at != 0 && (uint32_t)(now - at) <= windowMs;
}

// Servidor vivo: qualquer canal respondeu há pouco. eventsOkAt é a última
// resposta válida do long-polling, tenha ela anunciado mudança ou não.
inline bool serverAlive(uint32_t panelAt, uint32_t eventsOkAt, uint32_t now) {
  return recent(panelAt, now) || recent(eventsOkAt, now);
}

// Dado atual: painel recente, ou eventos provando que nada mudou desde a
// última leitura (eventsProofAt só anda na resposta "sem mudança"). Se o
// servidor está vivo mas isto é falso, a tela mostra cache discreto, não
// "offline".
inline bool dataCurrent(uint32_t panelAt, uint32_t eventsProofAt, uint32_t now) {
  return recent(panelAt, now) || recent(eventsProofAt, now);
}

// Resposta válida do Pi: volta ao normal imediatamente.
inline void noteSuccess(Tracker& t, uint32_t now) {
  t.everOnline = true;
  t.offline = false;
  t.cause = Cause::None;
  t.lastOkAt = now;
  t.firstFailAt = 0;
  t.failing = false;
}

// Observação do laço principal. wifiConnected = Wi-Fi associado;
// consecutiveFails = falhas seguidas de /api/panel na tarefa de rede
// (zerado a cada sucesso). Devolve true se o estado do selo mudou
// (apareceu, sumiu ou trocou de causa), para pedir um quadro novo.
inline bool observe(Tracker& t, uint32_t now, bool wifiConnected, int consecutiveFails,
                    bool serverAliveNow = false, uint32_t lastServerOkAt = 0) {
  bool beforeOffline = t.offline;
  Cause beforeCause = t.cause;
  if (wifiConnected && serverAliveNow) {
    // Painel ou eventos responderam há pouco: servidor vivo. Isso limpa um
    // offline anterior e impede declarar offline só porque a reserva de
    // /api/panel é de 45 s com o canal de eventos saudável.
    t.everOnline = true;
    t.offline = false;
    t.cause = Cause::None;
    if (lastServerOkAt) t.lastOkAt = lastServerOkAt;
    t.firstFailAt = 0;
    t.failing = false;
  } else if (!wifiConnected) {
    if (!t.failing) { t.failing = true; t.firstFailAt = now; }
    if ((uint32_t)(now - t.firstFailAt) >= WIFI_OFFLINE_MS) {
      t.offline = true;
      t.cause = Cause::Wifi;
    }
  } else if (consecutiveFails >= FAILS_TO_OFFLINE) {
    if (!t.failing) { t.failing = true; t.firstFailAt = now; }
    t.offline = true;
    t.cause = Cause::Pi;
  } else if (consecutiveFails > 0) {
    // Falha isolada: registra o início, mas não declara offline.
    if (!t.failing) { t.failing = true; t.firstFailAt = now; }
    if (t.offline && t.cause == Cause::Wifi) t.cause = Cause::Pi;  // Wi-Fi voltou, Pi ainda não
  } else {
    // Sem falhas e com Wi-Fi: ou está online, ou a resposta válida está a
    // caminho (noteSuccess limpa). Não declara nada novo aqui.
    if (!t.offline) { t.failing = false; t.firstFailAt = 0; }
    else if (t.cause == Cause::Wifi) t.cause = Cause::Pi;
  }
  return t.offline != beforeOffline || t.cause != beforeCause;
}

// Desde quando contar o "há X min": última resposta válida; se nunca houve,
// o início da sequência de falhas.
inline uint32_t sinceAt(const Tracker& t) {
  return t.everOnline ? t.lastOkAt : t.firstFailAt;
}

inline uint32_t offlineMs(const Tracker& t, uint32_t now) {
  if (!t.offline) return 0;
  uint32_t since = sinceAt(t);
  return since ? (uint32_t)(now - since) : 0;
}

inline int offlineMinutes(const Tracker& t, uint32_t now) {
  return (int)(offlineMs(t, now) / 60000u);
}

// Texto do selo. Sem offline, devolve string vazia.
inline void label(const Tracker& t, uint32_t now, char* out, size_t outSize) {
  if (!out || !outSize) return;
  out[0] = '\0';
  if (!t.offline) return;
  const char* what = t.cause == Cause::Wifi ? "Sem Wi-Fi" : "Sem conexão com o Pi";
  int minutes = offlineMinutes(t, now);
  if (minutes < 1)
    std::snprintf(out, outSize, "%s há menos de 1 min · dados em cache", what);
  else if (minutes < 60)
    std::snprintf(out, outSize, "%s há %d min · dados em cache", what, minutes);
  else if (minutes % 60 == 0)
    std::snprintf(out, outSize, "%s há %d h · dados em cache", what, minutes / 60);
  else
    std::snprintf(out, outSize, "%s há %d h %d min · dados em cache", what,
                  minutes / 60, minutes % 60);
}

// Comando de dispositivo só com leitura fresca: offline declarado, Wi-Fi
// caído ou dado velho barram (estado desconhecido não comanda nada).
inline bool commandsAllowed(const Tracker& t, bool wifiConnected, bool netOk,
                            uint32_t gotAt, uint32_t now) {
  return !t.offline && wifiConnected && netOk && gotAt != 0 &&
         (uint32_t)(now - gotAt) <= FRESH_MS;
}

// Variante com os conceitos separados: comanda só com dado atual e
// servidor vivo; netOk (última busca de /api/panel) não barra quando os
// eventos provam que o estado exibido continua sendo o do Pi.
inline bool commandsAllowed(const Tracker& t, bool wifiConnected,
                            bool serverAliveNow, bool dataCurrentNow) {
  return !t.offline && wifiConnected && serverAliveNow && dataCurrentNow;
}

}  // namespace paneloffline
