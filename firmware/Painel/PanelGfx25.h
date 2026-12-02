#pragma once
// GameHub Guition 2.5 — composição de máscaras alfa (A8/A4) no sprite atual.
// Blend por canal em RGB565, sem tocar no driver, na rotação ou no formato do
// painel. Cada linha é montada num buffer pequeno e enviada com pushImage,
// evitando alocação no loop e escrita pixel a pixel na DSI.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "assets/GH25Icons.h"
#include "assets/GH25Fonts.h"

static uint16_t gh25Row[520];

// O buffer do sprite guarda RGB565 em ordem de bytes do painel e readPixel
// desfaz a troca. pushImage com _swapBytes desligado grava o valor nativo nesse
// buffer e a cor sai errada (0x1904 aparece como 0x0419). Liga a troca apenas
// durante o envio e restaura o valor anterior.
static inline void gh25Push(int x, int y, int n, const uint16_t* src) {
  if (n <= 0) return;
  const bool prev = cv->getSwapBytes();
  cv->setSwapBytes(true);
  cv->pushImage(x, y, n, 1, src);
  cv->setSwapBytes(prev);
}

static inline uint16_t gh25Blend565(uint16_t bg, uint16_t fg, uint8_t a) {
  if (a == 0) return bg;
  if (a == 255) return fg;
  unsigned r0 = (bg >> 11) & 31, g0 = (bg >> 5) & 63, b0 = bg & 31;
  unsigned r1 = (fg >> 11) & 31, g1 = (fg >> 5) & 63, b1 = fg & 31;
  unsigned inv = 255u - a;
  unsigned r = (r0 * inv + r1 * a + 127u) / 255u;
  unsigned g = (g0 * inv + g1 * a + 127u) / 255u;
  unsigned b = (b0 * inv + b1 * a + 127u) / 255u;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// Máscara A8: cobertura pura, cor de identidade fixa, fundo informado.
static void gh25Alpha(const gh25::AlphaImage& img, int cx, int cy, uint16_t fg, uint16_t bg) {
  int x0 = cx - img.w / 2, y0 = cy - img.h / 2;
  if (img.w == 0 || img.w > (int)sizeof(gh25Row) / 2) return;
  for (int row = 0; row < img.h; row++) {
    int y = y0 + row;
    if (y < 0 || y >= H) continue;
    const uint8_t* src = img.alpha + (size_t)row * img.w;
    for (int col = 0; col < img.w; col++) gh25Row[col] = gh25Blend565(bg, fg, src[col]);
    int x = x0 < 0 ? 0 : x0;
    int n = img.w - (x - x0);
    if (x + n > W) n = W - x;
    gh25Push(x, y, n, gh25Row + (x - x0));
  }
}

// Máscara colorida: RGB565 próprio do recurso, alfa sobre o fundo do cartão.
static void gh25Color(const gh25::ColorImage& img, int cx, int cy, uint16_t bg) {
  int x0 = cx - img.w / 2, y0 = cy - img.h / 2;
  if (img.w == 0 || img.w > (int)sizeof(gh25Row) / 2) return;
  for (int row = 0; row < img.h; row++) {
    int y = y0 + row;
    if (y < 0 || y >= H) continue;
    const uint16_t* rgb = img.rgb + (size_t)row * img.w;
    const uint8_t* alpha = img.alpha + (size_t)row * img.w;
    for (int col = 0; col < img.w; col++) gh25Row[col] = gh25Blend565(bg, rgb[col], alpha[col]);
    int x = x0 < 0 ? 0 : x0;
    int n = img.w - (x - x0);
    if (x + n > W) n = W - x;
    gh25Push(x, y, n, gh25Row + (x - x0));
  }
}

// UTF-8: devolve o próximo codepoint e avança o ponteiro.
static uint32_t gh25Next(const char*& p) {
  unsigned char c = (unsigned char)*p;
  if (c < 0x80) { p++; return c; }
  int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
  if (!extra) { p++; return 0xFFFD; }
  uint32_t v = c & (0x3F >> extra);
  for (int i = 0; i < extra; i++) {
    unsigned char n = (unsigned char)p[1 + i];
    if ((n & 0xC0) != 0x80) { p++; return 0xFFFD; }
    v = (v << 6) | (n & 0x3F);
  }
  p += extra + 1;
  return v;
}

static const gh25font::Glyph* gh25Find(const gh25font::Font& f, uint32_t cp) {
  int lo = 0, hi = (int)f.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    uint32_t v = pgm_read_dword(&f.glyphs[mid].codepoint);
    if (v == cp) return &f.glyphs[mid];
    if (v < cp) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}

static int gh25TextWidth(const gh25font::Font& f, const String& s) {
  int total64 = 0;
  const char* p = s.c_str();
  while (*p) {
    uint32_t cp = gh25Next(p);
    const gh25font::Glyph* g = gh25Find(f, cp);
    if (g) total64 += pgm_read_word(&g->advance64);
  }
  return total64 / 64;
}

// Texto com cobertura A4. baselineY é a linha de base; bg é a cor já composta
// do cartão, usada no blend das bordas. limit recorta com reticências.
static int gh25Text(const gh25font::Font& f, const String& s, int x, int baselineY,
                    uint16_t fg, uint16_t bg, int limit = 0) {
  String shown = s;
  if (limit > 0 && gh25TextWidth(f, shown) > limit) {
    while (shown.length() && gh25TextWidth(f, shown + "...") > limit) shown.remove(shown.length() - 1);
    shown += "...";
  }
  int width = gh25TextWidth(f, shown);
  if (width <= 0) return 0;
  int drawW = limit > 0 && width > limit ? limit : width;
  if (drawW > (int)sizeof(gh25Row) / 2) drawW = sizeof(gh25Row) / 2;
  int top = baselineY - f.ascent;
  int height = f.ascent + f.descent;
  for (int row = 0; row < height; row++) {
    int y = top + row;
    if (y < 0 || y >= H) continue;
    for (int i = 0; i < drawW; i++) gh25Row[i] = bg;
    int pen64 = 0;
    const char* p = shown.c_str();
    while (*p) {
      uint32_t cp = gh25Next(p);
      const gh25font::Glyph* g = gh25Find(f, cp);
      if (!g) continue;
      int gw = pgm_read_byte(&g->w), gh = pgm_read_byte(&g->h);
      int gx = pen64 / 64 + (int16_t)pgm_read_word(&g->x);
      int gy = (int16_t)pgm_read_word(&g->y) + f.ascent;
      uint32_t offset = pgm_read_dword(&g->offset);
      if (row >= gy && row < gy + gh && gw > 0) {
        int srcRow = row - gy;
        for (int col = 0; col < gw; col++) {
          int dx = gx + col;
          if (dx < 0 || dx >= drawW) continue;
          size_t index = (size_t)srcRow * gw + col;
          uint8_t byte = pgm_read_byte(&f.a4[offset + index / 2]);
          uint8_t cov = (index % 2 == 0 ? byte >> 4 : byte & 15) * 17;
          if (cov) gh25Row[dx] = gh25Blend565(gh25Row[dx], fg, cov);
        }
      }
      pen64 += pgm_read_word(&g->advance64);
    }
    int px = x < 0 ? 0 : x;
    int n = drawW - (px - x);
    if (px + n > W) n = W - px;
    gh25Push(px, y, n, gh25Row + (px - x));
  }
  return width;
}

// Atalho alinhado por caixa, para rótulos centrados e à direita.
static int gh25TextAligned(const gh25font::Font& f, const String& s, int x, int baselineY,
                           uint16_t fg, uint16_t bg, textdatum_t datum, int limit = 0) {
  int width = gh25TextWidth(f, s);
  if (limit > 0 && width > limit) width = limit;
  if (datum == middle_center || datum == top_center || datum == bottom_center) x -= width / 2;
  else if (datum == middle_right || datum == top_right || datum == bottom_right) x -= width;
  return gh25Text(f, s, x, baselineY, fg, bg, limit);
}
