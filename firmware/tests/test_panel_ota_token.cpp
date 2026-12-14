// Testes de host da OTA por token (PanelOtaToken.h): comparação em tempo
// constante (comportamento), recuo por falhas, MD5/tamanho declarados e
// cabeçalho da imagem. Valores fictícios; nenhum token real.
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include "PanelOtaToken.h"

using namespace panelotatoken;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}

int main() {
  // Token: só o exato confere; vazio esperado = indisponível, nunca confere.
  check("token exato confere", tokenMatches("token-ficticio-123", "token-ficticio-123"));
  check("token errado nao confere", !tokenMatches("token-ficticio-123", "token-ficticio-124"));
  check("token mais curto nao confere", !tokenMatches("token-ficticio-123", "token-ficticio-12"));
  check("token mais longo nao confere", !tokenMatches("token-ficticio-123", "token-ficticio-1234"));
  check("token dado vazio nao confere", !tokenMatches("token-ficticio-123", ""));
  check("token dado nulo nao confere", !tokenMatches("token-ficticio-123", nullptr));
  check("esperado vazio nunca confere", !tokenMatches("", "") && !tokenMatches("", "x"));
  check("esperado nulo nunca confere", !tokenMatches(nullptr, "x"));
  check("diferenca no primeiro byte", !tokenMatches("abc", "xbc"));
  check("diferenca no ultimo byte", !tokenMatches("abc", "abx"));

  // Recuo: 2 falhas livres, 3ª bloqueia 30 s, dobra até o teto de 15 min.
  RateLimit r;
  uint32_t now = 100000;
  check("sem falhas nao bloqueia", !blocked(r, now));
  noteFailure(r, now); noteFailure(r, now);
  check("2 falhas ainda nao bloqueiam", !blocked(r, now));
  noteFailure(r, now);
  check("3a falha bloqueia 30 s", blocked(r, now) && blockedSecondsLeft(r, now) == 30);
  check("bloqueio vence no prazo", !blocked(r, now + 30000));
  check("segundos restantes arredondam p/ cima", blockedSecondsLeft(r, now + 29500) == 1);
  noteFailure(r, now);
  check("4a falha bloqueia 60 s", blockedSecondsLeft(r, now) == 60);
  check("recuo dobra", lockoutMs(5) == 120000 && lockoutMs(6) == 240000);
  check("recuo tem teto de 15 min", lockoutMs(8) == 900000 && lockoutMs(50) == 900000);
  noteSuccess(r);
  check("sucesso zera falhas e bloqueio", r.failures == 0 && !blocked(r, now));
  // Virada do millis(): bloqueio atravessa o overflow sem travar nem liberar cedo.
  RateLimit wrap;
  uint32_t nearWrap = 0xFFFFFFF0u;
  noteFailure(wrap, nearWrap); noteFailure(wrap, nearWrap); noteFailure(wrap, nearWrap);
  check("bloqueio atravessa a virada do millis",
        blocked(wrap, nearWrap + 1000) && !blocked(wrap, nearWrap + 30000));

  // MD5 declarado: 32 hex, nada além disso.
  check("md5 valido minusculo", validMd5Hex("0123456789abcdef0123456789abcdef"));
  check("md5 valido maiusculo", validMd5Hex("0123456789ABCDEF0123456789ABCDEF"));
  check("md5 curto recusado", !validMd5Hex("0123456789abcdef"));
  check("md5 longo recusado", !validMd5Hex("0123456789abcdef0123456789abcdef0"));
  check("md5 nao-hex recusado", !validMd5Hex("0123456789abcdef0123456789abcdeg"));
  check("md5 vazio/nulo recusado", !validMd5Hex("") && !validMd5Hex(nullptr));

  // Tamanho declarado: dígitos puros dentro da partição (3 MiB simulados).
  const size_t part = 3 * 1024 * 1024;
  check("tamanho valido", parseDeclaredSize("2600000", part) == 2600000);
  check("tamanho no limite da particao", parseDeclaredSize("3145728", part) == part);
  check("tamanho acima da particao recusado", parseDeclaredSize("3145729", part) == 0);
  check("tamanho minimo", parseDeclaredSize("1024", part) == 1024);
  check("tamanho abaixo do minimo recusado", parseDeclaredSize("1023", part) == 0);
  check("tamanho zero recusado", parseDeclaredSize("0", part) == 0);
  check("tamanho com letra recusado", parseDeclaredSize("2600kb", part) == 0);
  check("tamanho com sinal recusado", parseDeclaredSize("-2600", part) == 0);
  check("tamanho com espaco recusado", parseDeclaredSize(" 2600", part) == 0);
  check("tamanho vazio/nulo recusado", parseDeclaredSize("", part) == 0 &&
        parseDeclaredSize(nullptr, part) == 0);
  check("tamanho gigante nao estoura", parseDeclaredSize("99999999999999999999", part) == 0);
  check("particao zero recusa tudo", parseDeclaredSize("2048", 0) == 0);

  // Cabeçalho da imagem: magic 0xE9 e chip ESP32-P4 (0x0012 LE em 12-13).
  uint8_t img[24] = {};
  img[0] = 0xE9; img[12] = 0x12; img[13] = 0x00;
  check("imagem ESP32-P4 confere", imageHeaderOk(img, sizeof(img)));
  check("buffer curto nao confere", !imageHeaderOk(img, 13) && !imageHeaderOk(nullptr, 24));
  img[0] = 0x00;
  check("magic errado recusado", !imageHeaderOk(img, sizeof(img)));
  img[0] = 0xE9; img[12] = 0x00; img[13] = 0x00;  // ESP32 clássico
  check("chip errado recusado", !imageHeaderOk(img, sizeof(img)));
  img[12] = 0x12; img[13] = 0x01;
  check("chip invertido recusado", !imageHeaderOk(img, sizeof(img)));

  std::printf("%s (%d falhas)\n", failures ? "FALHOU" : "OK", failures);
  return failures ? 1 : 0;
}
