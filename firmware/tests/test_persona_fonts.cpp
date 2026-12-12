// Testes de host do atlas Persona (Noto condensada itálica, A4).
// Presença/largura dos glifos-chave, dígitos tabulares e cabimento dos
// rótulos da lateral/cenas nos alvos atuais, sem tocar em hardware.
#include <cstdio>
#include <cstring>
#include "assets/GH26PersonaFonts.h"
using namespace gh26font;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}
static const Glyph* find(const Font& f, uint32_t cp) {
  for (int i = 0; i < f.count; i++)
    if (f.glyphs[i].codepoint == cp) return &f.glyphs[i];
  return nullptr;
}
// Largura em px (avanço/64) + tracking entre caracteres, como g26Width.
static int width(const Font& f, const char* utf8, int spacing = 0) {
  long total64 = 0;
  int n = 0;
  const unsigned char* p = (const unsigned char*)utf8;
  while (*p) {
    uint32_t cp = *p;
    int extra = cp < 0x80 ? 0 : (cp & 0xE0) == 0xC0 ? 1 : (cp & 0xF0) == 0xE0 ? 2 : 3;
    if (extra) cp &= 0x3F >> extra;
    for (int i = 0; i < extra; i++) cp = (cp << 6) | (p[1 + i] & 0x3F);
    p += extra + 1;
    const Glyph* g = find(f, cp);
    if (!g) return -1;
    total64 += g->advance64;
    n++;
  }
  return (int)(total64 / 64) + (n > 1 ? (n - 1) * spacing : 0);
}
int main() {
  const Font* cuts[3] = {&p25, &p34, &p52};
  check("tres cortes 25/34/52", p25.px == 25 && p34.px == 34 && p52.px == 52);
  bool counts = true, sorted = true, bounds = true;
  const size_t blobs[3] = {sizeof(p25_a4), sizeof(p34_a4), sizeof(p52_a4)};
  for (int c = 0; c < 3; c++) {
    counts &= cuts[c]->count == 197;
    for (int i = 0; i < cuts[c]->count; i++) {
      const Glyph& g = cuts[c]->glyphs[i];
      if (i && g.codepoint <= cuts[c]->glyphs[i - 1].codepoint) sorted = false;
      if (g.offset + (size_t)((g.w * g.h + 1) / 2) > blobs[c]) bounds = false;
    }
  }
  check("197 glifos por corte (ASCII + Latin-1 + extras, sem setas)", counts);
  check("codepoints ordenados para a busca binaria", sorted);
  check("bitmaps dentro do blob A4", bounds);

  const char* key = "ÃÕÇÁÉÍÓÚÂÊÔÀÜãõçáéíóúâêôàü°·%−+…•–—€:0123456789";
  bool present = true;
  for (int c = 0; c < 3; c++) present &= width(*cuts[c], key) > 0;
  check("acentos PT e ° · % − + … presentes nos tres cortes", present);
  check("setas ausentes na Noto (firmware mostra ·)",
        !find(p25, 0x2192) && !find(p34, 0x2190) && !find(p52, 0x2191));

  bool tabular = true, sign = true;
  for (int c = 0; c < 3; c++) {
    uint16_t adv = find(*cuts[c], '0')->advance64;
    for (char d = '0'; d <= '9'; d++) tabular &= find(*cuts[c], d)->advance64 == adv;
    sign &= find(*cuts[c], 0x2212)->advance64 == find(*cuts[c], '+')->advance64;
  }
  check("digitos com avanco fixo (relogio/porcentagem nao dancam)", tabular);
  check("menos U+2212 alinhado com o +", sign);
  check("relogio 00:00 = 11:11 = 23:59 em largura",
        width(p52, "00:00") == width(p52, "11:11") &&
        width(p52, "11:11") == width(p52, "23:59"));

  // Lateral: alvo 216x54, texto com limite de 184 px (x+18), tracking 1.
  const char* nav[12] = {"INÍCIO", "CASA", "LUZES", "LEDs", "PC", "TV", "JOGOS",
                         "CONSOLES", "CÂMERAS", "HISTÓRICO", "DESLIGAR", "CONFIGURAÇÕES"};
  bool navFit = true;
  for (auto* s : nav) navFit &= width(p25, s, 1) > 0 && width(p25, s, 1) <= 184;
  check("12 nomes da lateral cabem em 184 px com tracking 1", navFit);
  std::printf("       CONFIGURAÇÕES=%d px, HISTÓRICO=%d px (limite 184)\n",
              width(p25, "CONFIGURAÇÕES", 1), width(p25, "HISTÓRICO", 1));
  check("cena TELAS DO PC cabe no bloco de 175 px (limite 151)",
        width(p25, "TELAS DO PC", 1) <= 151);
  check("relogio p52 cabe no limite atual de 180 px", width(p52, "23:59") <= 180);
  check("intensidade 100% p52 cabe no limite atual de 220 px",
        width(p52, "100%") <= 220);
  std::printf("       relogio=%d px, 100%%=%d px\n", width(p52, "23:59"), width(p52, "100%"));
  std::printf(failures ? "FALHAS: %d\n" : "TODOS PASSARAM\n", failures);
  return failures ? 1 : 0;
}
