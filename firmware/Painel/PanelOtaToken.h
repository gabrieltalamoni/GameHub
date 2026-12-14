// GameHub Guition — OTA pelo navegador só com token (decisão do dono,
// 13/12/2026): lógica pura do endpoint POST /ota/token, sem Arduino, para
// ser testável no host (firmware/tests/test_panel_ota_token.cpp).
//
// Contrato (pi/gamehub/guition_ota.py): o Pi repassa o .bin cru com
// X-GameHub-Token, X-Firmware-MD5 e X-Firmware-Size. Sem confirmação na
// tela neste caminho; a janela com código temporário continua como
// alternativa. O token compilado vem de PanelSecrets.h (fora do Git);
// token vazio = endpoint indisponível. Nada aqui imprime nem guarda o
// token além da comparação.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace panelotatoken {

static constexpr size_t MIN_FIRMWARE_BYTES = 1024;
static constexpr uint8_t ESP_IMAGE_MAGIC = 0xE9;
static constexpr uint16_t CHIP_ID_ESP32P4 = 0x0012;  // esp_app_format.h
// Cabeçalho da imagem ESP: magic no byte 0, chip_id (LE) nos bytes 12-13.
static constexpr size_t IMAGE_HEADER_MIN = 14;

// Comparação em tempo constante: percorre sempre o maior comprimento e
// acumula diferenças, sem sair no primeiro byte divergente. Comprimentos
// diferentes também divergem (sem vazar onde). Token esperado vazio nunca
// confere — é o estado "endpoint indisponível".
inline bool tokenMatches(const char* expected, const char* given) {
  if (!expected || !expected[0] || !given) return false;
  size_t eLen = std::strlen(expected), gLen = std::strlen(given);
  size_t n = eLen > gLen ? eLen : gLen;
  unsigned diff = (unsigned)(eLen ^ gLen);
  for (size_t i = 0; i < n; i++) {
    unsigned char e = i < eLen ? (unsigned char)expected[i] : 0;
    unsigned char g = i < gLen ? (unsigned char)given[i] : 0;
    diff |= (unsigned)(e ^ g);
  }
  return diff == 0;
}

// Recuo por falhas de autenticação: as 2 primeiras só contam; da 3ª em
// diante bloqueia 30 s, dobrando até 15 min. Sucesso zera. Comparações
// com sinal seguram na virada do millis().
struct RateLimit {
  int failures = 0;
  uint32_t blockedUntil = 0;
};

inline uint32_t lockoutMs(int failures) {
  if (failures < 3) return 0;
  int shift = failures - 3;
  if (shift > 5) shift = 5;               // 30 s << 5 = 960 s, teto abaixo
  uint32_t ms = 30000UL << shift;
  return ms > 900000UL ? 900000UL : ms;   // teto de 15 min
}
inline bool blocked(const RateLimit& r, uint32_t now) {
  return (int32_t)(now - r.blockedUntil) < 0;
}
inline uint32_t blockedSecondsLeft(const RateLimit& r, uint32_t now) {
  if (!blocked(r, now)) return 0;
  return (r.blockedUntil - now + 999) / 1000;
}
inline void noteFailure(RateLimit& r, uint32_t now) {
  if (r.failures < 1000) r.failures++;
  uint32_t ms = lockoutMs(r.failures);
  if (ms) r.blockedUntil = now + ms;
}
inline void noteSuccess(RateLimit& r) { r.failures = 0; r.blockedUntil = 0; }

// MD5 declarado: exatamente 32 hexadecimais (maiúsculas ou minúsculas).
inline bool validMd5Hex(const char* md5) {
  if (!md5 || std::strlen(md5) != 32) return false;
  for (int i = 0; i < 32; i++) {
    char c = md5[i];
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F');
    if (!ok) return false;
  }
  return true;
}

// Tamanho declarado: só dígitos, sem sinal/espaço, dentro de
// [MIN_FIRMWARE_BYTES, partitionBytes]. Devolve 0 se inválido.
inline size_t parseDeclaredSize(const char* text, size_t partitionBytes) {
  if (!text || !text[0]) return 0;
  uint64_t value = 0;
  for (const char* p = text; *p; p++) {
    if (*p < '0' || *p > '9') return 0;
    value = value * 10 + (uint64_t)(*p - '0');
    if (value > (uint64_t)partitionBytes) return 0;  // não cabe: recusa cedo
  }
  if (value < MIN_FIRMWARE_BYTES) return 0;
  return (size_t)value;
}

// Primeiros bytes da imagem: magic ESP e chip ESP32-P4. Buffer curto
// (primeiro bloco incompleto) não confere.
inline bool imageHeaderOk(const uint8_t* buf, size_t len) {
  if (!buf || len < IMAGE_HEADER_MIN) return false;
  uint16_t chip = (uint16_t)(buf[12] | (buf[13] << 8));
  return buf[0] == ESP_IMAGE_MAGIC && chip == CHIP_ID_ESP32P4;
}

}  // namespace panelotatoken
