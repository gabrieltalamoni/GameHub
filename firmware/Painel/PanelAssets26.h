#pragma once
// GameHub Guition 2.6 — biblioteca gráfica no microSD com cache na PSRAM.
// Lê /gamehub/assets/2.6/manifest.json UMA vez (no início ou por pedido na
// tela Configurações), valida caminho, formato, dimensões, tamanho e SHA-256 e
// guarda os bytes na PSRAM. Nada é lido do cartão durante o desenho ou comandos.
// Cartão ausente/corrompido: a sala vetorial interna é usada e todo o resto
// continua igual. Nunca grava nem formata o cartão.
// SPDX-License-Identifier: GPL-3.0-or-later

#include <ArduinoJson.h>

// ---- SHA-256 portátil (o mesmo código roda no host de testes) -------------
struct G26Sha {
  uint32_t h[8]; uint64_t len; uint8_t buf[64]; uint32_t used;
};
static const uint32_t g26ShaK[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static inline uint32_t g26Ror(uint32_t v, int n) { return (v >> n) | (v << (32 - n)); }
static void g26ShaBlock(G26Sha& s, const uint8_t* p) {
  uint32_t w[64];
  for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i*4] << 24 | (uint32_t)p[i*4+1] << 16 | (uint32_t)p[i*4+2] << 8 | p[i*4+3];
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = g26Ror(w[i-15], 7) ^ g26Ror(w[i-15], 18) ^ (w[i-15] >> 3);
    uint32_t s1 = g26Ror(w[i-2], 17) ^ g26Ror(w[i-2], 19) ^ (w[i-2] >> 10);
    w[i] = w[i-16] + s0 + w[i-7] + s1;
  }
  uint32_t a=s.h[0],b=s.h[1],c=s.h[2],d=s.h[3],e=s.h[4],f=s.h[5],g=s.h[6],h=s.h[7];
  for (int i = 0; i < 64; i++) {
    uint32_t t1 = h + (g26Ror(e,6) ^ g26Ror(e,11) ^ g26Ror(e,25)) + ((e & f) ^ (~e & g)) + g26ShaK[i] + w[i];
    uint32_t t2 = (g26Ror(a,2) ^ g26Ror(a,13) ^ g26Ror(a,22)) + ((a & b) ^ (a & c) ^ (b & c));
    h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
  }
  s.h[0]+=a; s.h[1]+=b; s.h[2]+=c; s.h[3]+=d; s.h[4]+=e; s.h[5]+=f; s.h[6]+=g; s.h[7]+=h;
}
static void g26ShaInit(G26Sha& s) {
  const uint32_t init[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
  for (int i = 0; i < 8; i++) s.h[i] = init[i];
  s.len = 0; s.used = 0;
}
static void g26ShaUpdate(G26Sha& s, const uint8_t* p, size_t n) {
  s.len += n;
  while (n) {
    size_t take = min((size_t)(64 - s.used), n);
    memcpy(s.buf + s.used, p, take);
    s.used += take; p += take; n -= take;
    if (s.used == 64) { g26ShaBlock(s, s.buf); s.used = 0; }
  }
}
static String g26ShaHex(G26Sha& s) {
  uint64_t bits = s.len * 8;
  uint8_t pad = 0x80; g26ShaUpdate(s, &pad, 1);
  uint8_t zero = 0; while (s.used != 56) g26ShaUpdate(s, &zero, 1);
  uint8_t lenb[8]; for (int i = 0; i < 8; i++) lenb[i] = (uint8_t)(bits >> (56 - 8 * i));
  g26ShaUpdate(s, lenb, 8);
  static const char* hex = "0123456789abcdef";
  String out;
  for (int i = 0; i < 8; i++) for (int j = 3; j >= 0; j--) { uint8_t b = s.h[i] >> (j * 8); out += hex[b >> 4]; out += hex[b & 15]; }
  return out;
}

// ---- Recursos esperados (lista fechada: o manifesto não pode inventar outros) --
enum G26AssetId { RA_BASE, RA_PC, RA_CONSOLE, RA_CEILING, RA_TV, RA_MONITOR, RA_COUNT };
struct G26Asset { const char* path; const char* format; int w, h; uint8_t* data; };
static G26Asset g26Assets[RA_COUNT] = {
  {"room/room_base.rgb565", "RGB565_LE", 777, 452, nullptr},
  {"room/room_pc_light.a8", "A8", 777, 452, nullptr},
  {"room/room_console_light.a8", "A8", 777, 452, nullptr},
  {"room/room_ceiling_light.a8", "A8", 777, 452, nullptr},
  {"room/room_tv_glow.a8", "A8", 777, 452, nullptr},
  {"room/room_monitor_glow.a8", "A8", 777, 452, nullptr},
};
static constexpr int G26_ROOM_W = 777, G26_ROOM_H = 452;
static constexpr const char* G26_ASSET_ROOT = "/gamehub/assets/2.6/";
static constexpr size_t G26_MANIFEST_MAX = 32768;
static constexpr size_t G26_PSRAM_RESERVE = 6u * 1024u * 1024u;   // câmeras, capas e folga

struct G26SdState {
  bool tried = false, ok = false;
  String status = "Recursos não carregados";
  uint32_t loadMs = 0;
  size_t bytes = 0;
  int loaded = 0, misses = 0;
};
static G26SdState g26Sd;
static uint16_t* g26Room = nullptr;       // sala composta com as luzes atuais (RGB565 nativo)
static uint32_t g26RoomSig = 0;
static uint32_t g26ComposeMs = 0;
// Cópia da sala já na ordem e na troca de bytes do quadro: o envio vira memcpy por linha.
static uint16_t* g26RoomN = nullptr;
static uint32_t g26RoomNSig = 0;
static int g26RoomNKey = 0;
static uint32_t g26BlitMs = 0;
static bool g26RestartRequested = false;   // reler o cartão = reiniciar (antes do Wi-Fi)

static size_t g26Bpp(const char* format) { return strcmp(format, "A8") == 0 ? 1 : 2; }

// Caminho relativo seguro: minúsculas, dígitos, "_", "-", "." e "/"; sem "..".
static bool g26SafePath(const String& p) {
  if (!p.length() || p.length() > 96 || p[0] == '/' || p.indexOf("..") >= 0 || p.indexOf("//") >= 0) return false;
  for (size_t i = 0; i < p.length(); i++) {
    char c = p[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '/')) return false;
  }
  return true;
}

static void g26FreeAssets() {
  for (auto& a : g26Assets) if (a.data) { g26FreeMem(a.data); a.data = nullptr; }
  if (g26Room) { g26FreeMem((uint8_t*)g26Room); g26Room = nullptr; }
  if (g26RoomN) { g26FreeMem((uint8_t*)g26RoomN); g26RoomN = nullptr; }
  g26RoomSig = 0; g26RoomNSig = 0;
}

// Lê um arquivo inteiro para a PSRAM conferindo tamanho exato e SHA-256.
static uint8_t* g26ReadVerified(const String& path, size_t size, const String& sha, String& err) {
  G26File f;
  if (!f.open(path)) { err = "ausente"; return nullptr; }
  if (f.size() != size) { f.close(); err = "tamanho diferente"; return nullptr; }
  if (g26FreeMemBytes() < size + G26_PSRAM_RESERVE) { f.close(); err = "PSRAM insuficiente"; return nullptr; }
  uint8_t* data = g26AllocMem(size);
  if (!data) { f.close(); err = "sem memória"; return nullptr; }
  G26Sha s; g26ShaInit(s);
  size_t got = 0;
  while (got < size) {
    size_t n = f.read(data + got, min((size_t)32768, size - got));
    if (!n) break;
    g26ShaUpdate(s, data + got, n);
    got += n;
  }
  f.close();
  if (got != size) { g26FreeMem(data); err = "leitura incompleta"; return nullptr; }
  if (g26ShaHex(s) != sha) { g26FreeMem(data); err = "SHA-256 diferente"; return nullptr; }
  return data;
}

// Carrega (ou recarrega) a biblioteca. Bloqueia por algumas centenas de ms:
// chamar só no início ou por pedido explícito, nunca dentro do desenho.
static bool g26LoadAssets() {
  uint32_t t0 = millis();
  g26FreeAssets();
  g26Sd = G26SdState();
  g26Sd.tried = true;
  if (!g26FsBegin()) { g26Sd.status = "Sem cartão microSD · sala interna"; return false; }
  String manifestPath = String(G26_ASSET_ROOT) + "manifest.json";
  String text;
  {
    G26File f;
    if (!f.open(manifestPath)) { g26FsEnd(); g26Sd.status = "Sem recursos 2.6 no cartão · sala interna"; return false; }
    size_t n = f.size();
    if (n == 0 || n > G26_MANIFEST_MAX) { f.close(); g26FsEnd(); g26Sd.status = "Manifesto inválido · sala interna"; return false; }
    std::vector<uint8_t> raw(n + 1, 0);
    size_t got = f.read(raw.data(), n);
    f.close();
    if (got != n || memchr(raw.data(), 0, n)) { g26FsEnd(); g26Sd.status = "Manifesto incompleto · sala interna"; return false; }
    text = String((const char*)raw.data());
  }
  JsonDocument doc;
  if (deserializeJson(doc, text.c_str()) || doc["schema_version"].as<int>() != 1 ||
      String(doc["firmware_target"] | "") != "2.6" || !doc["assets"].is<JsonArray>()) {
    g26FsEnd(); g26Sd.status = "Manifesto incompatível · sala interna"; return false;
  }
  JsonArray list = doc["assets"].as<JsonArray>();
  // Rejeita caminhos inseguros ou repetidos em todo o manifesto.
  std::vector<String> seen;
  for (JsonObject e : list) {
    String p = e["path"] | "";
    if (!g26SafePath(p)) { g26FsEnd(); g26Sd.status = "Caminho inválido no manifesto · sala interna"; return false; }
    String lower = p; lower.toLowerCase();
    for (auto& s : seen) if (s == lower) { g26FsEnd(); g26Sd.status = "Recurso duplicado no manifesto · sala interna"; return false; }
    seen.push_back(lower);
  }
  for (int id = 0; id < RA_COUNT; id++) {
    G26Asset& a = g26Assets[id];
    JsonObject entry;
    for (JsonObject e : list) if (String(e["path"] | "") == a.path) { entry = e; break; }
    if (entry.isNull()) { g26Sd.misses++; continue; }
    size_t expect = (size_t)a.w * a.h * g26Bpp(a.format);
    if (String(entry["format"] | "") != a.format || entry["width"].as<int>() != a.w ||
        entry["height"].as<int>() != a.h || entry["size_bytes"].as<size_t>() != expect) {
      g26Sd.misses++; if (id == RA_BASE) break; continue;
    }
    String sha = entry["sha256"] | "";
    String err;
    a.data = g26ReadVerified(String(G26_ASSET_ROOT) + a.path, expect, sha, err);
    if (!a.data) { g26Sd.misses++; g26Sd.status = String(a.path) + ": " + err; if (id == RA_BASE) break; continue; }
    g26Sd.bytes += expect; g26Sd.loaded++;
  }
  g26FsEnd();
  if (!g26Assets[RA_BASE].data) {
    String why = g26Sd.status;
    g26FreeAssets();
    g26Sd.bytes = 0; g26Sd.loaded = 0;
    g26Sd.status = "Arte da sala rejeitada (" + why + ") · sala interna";
    g26Sd.loadMs = millis() - t0;
    return false;
  }
  g26Room = (uint16_t*)g26AllocMem((size_t)G26_ROOM_W * G26_ROOM_H * 2);
  if (!g26Room) { g26FreeAssets(); g26Sd.status = "Sem memória para compor a sala · sala interna"; return false; }
  g26RoomN = (uint16_t*)g26AllocMem((size_t)G26_ROOM_W * G26_ROOM_H * 2);   // opcional: sem ela usa pushImage
  g26Sd.ok = true;
  g26Sd.loadMs = millis() - t0;
  g26Sd.status = String("Arte 2.6 carregada · ") + g26Sd.loaded + " arquivos · " + String((unsigned)(g26Sd.bytes / 1024)) + " KiB";
  if (g26Sd.misses) g26Sd.status += " · " + String(g26Sd.misses) + " camada(s) ausente(s)";
  return true;
}

// ---- Composição das luzes -------------------------------------------------
struct G26Light { bool on; int bri; uint32_t color; };
// Intensidade real: luz apagada ou sem leitura soma zero (nunca brilho memorizado).
static uint32_t g26LightSig(const G26Light* l, int n) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < n; i++) {
    // Brilho em passos de 4% e cor em 4 bits por canal: oscilações pequenas (efeitos da
    // fita) não recompõem a sala a cada atualização.
    uint32_t c = l[i].color, q = ((c >> 20) & 15) << 8 | ((c >> 12) & 15) << 4 | ((c >> 4) & 15);
    uint32_t v = (l[i].on ? 1u : 0u) | ((uint32_t)(constrain(l[i].bri, 0, 100) / 4) << 1) | (q << 8);
    h = (h ^ v) * 16777619u;
  }
  return h | 1u;
}

// light[0..4] = PC (mesa), consoles, teto, TV, monitores. Só recompõe se mudou.
static void g26ComposeRoom(const G26Light* light) {
  if (!g26Sd.ok || !g26Room) return;
  uint32_t sig = g26LightSig(light, 5);
  if (sig == g26RoomSig) return;
  uint32_t t0 = millis();
  const uint8_t* masks[5] = {g26Assets[RA_PC].data, g26Assets[RA_CONSOLE].data, g26Assets[RA_CEILING].data,
                             g26Assets[RA_TV].data, g26Assets[RA_MONITOR].data};
  static uint8_t ex5[32], ex6[64];
  static bool exReady = false;
  if (!exReady) {
    for (int i = 0; i < 32; i++) ex5[i] = (uint8_t)(i * 255 / 31);
    for (int i = 0; i < 64; i++) ex6[i] = (uint8_t)(i * 255 / 63);
    exReady = true;
  }
  uint32_t kr[5], kg[5], kb[5];
  int active = 0;
  const uint8_t* am[5];
  for (int i = 0; i < 5; i++) {
    // No máximo ~60% de intensidade: a 100% a arte estourava e os detalhes sumiam.
    int k = light[i].on ? constrain(light[i].bri, 0, 100) * 150 / 100 : 0;
    if (k <= 0 || !masks[i]) continue;
    kr[active] = ((light[i].color >> 16) & 255) * (uint32_t)k;
    kg[active] = ((light[i].color >> 8) & 255) * (uint32_t)k;
    kb[active] = (light[i].color & 255) * (uint32_t)k;
    am[active++] = masks[i];
  }
  const uint8_t* base = g26Assets[RA_BASE].data;
  const size_t n = (size_t)G26_ROOM_W * G26_ROOM_H;
  for (size_t p = 0; p < n; p++) {
    uint16_t v = (uint16_t)(base[p * 2] | (base[p * 2 + 1] << 8));   // RGB565 little-endian
    uint32_t ar = 0, ag = 0, ab = 0;
    for (int j = 0; j < active; j++) {
      uint32_t m = am[j][p];
      if (!m) continue;
      ar += kr[j] * m; ag += kg[j] * m; ab += kb[j] * m;
    }
    if (!(ar | ag | ab)) { g26Room[p] = v; continue; }
    // cor * máscara * k / (255 * 255), por multiplicação e deslocamento
    // A luz clareia as superfícies (ganho até ~2×) e soma só um brilho leve: o contraste do
    // desenho fica preservado mesmo com tudo a 100%, sem o véu claro que estourava a sala.
    int r0 = ex5[(v >> 11) & 31], g0 = ex6[(v >> 5) & 63], b0 = ex5[v & 31];
    int lr = (int)((ar + (ar >> 8)) >> 16), lg = (int)((ag + (ag >> 8)) >> 16), lb = (int)((ab + (ab >> 8)) >> 16);
    lr = lr > 255 ? 255 : lr; lg = lg > 255 ? 255 : lg; lb = lb > 255 ? 255 : lb;
    int r = r0 + ((r0 * lr) >> 7) + (lr >> 3);
    int g = g0 + ((g0 * lg) >> 7) + (lg >> 3);
    int b = b0 + ((b0 * lb) >> 7) + (lb >> 3);
    r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; b = b > 255 ? 255 : b;
    g26Room[p] = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
  }
  g26RoomSig = sig;
  g26ComposeMs = millis() - t0;
}

// Envia a sala composta ao quadro (pushImage com a mesma troca de bytes da 2.5).
static void g26BlitRoom(int x, int y) {
  if (!g26Room) return;
  uint32_t t0 = millis();
  const G26Map& m = g26M;
  const int W = G26_ROOM_W, H = G26_ROOM_H;
  bool inside = x >= g26ClipX0 && y >= g26ClipY0 && x + W <= g26ClipX1 && y + H <= g26ClipY1;
  if (!g26RoomN || m.mode < 0 || !inside) {
    for (int row = 0; row < H; row++) gh25Push(x, y + row, W, g26Room + (size_t)row * W);
    g26BlitMs = millis() - t0;
    return;
  }
  const bool yc = g26YContig(m.mode);
  const int lines = yc ? W : H, len = yc ? H : W;
  auto lineStart = [&](int L, int t) { return yc ? g26IndexMode(m, m.mode, x + L, y + t) : g26IndexMode(m, m.mode, x + t, y + L); };
  const bool asc = lineStart(0, len - 1) > lineStart(0, 0);
  const int key = (m.mode + 1) | (m.swap ? 16 : 0) | (x << 5) ^ (y << 17) ^ (m.bw << 8);
  if (g26RoomNSig != g26RoomSig || g26RoomNKey != key) {
    // Reordena em blocos de 32×32 para não saltar pela PSRAM a cada pixel.
    for (int L0 = 0; L0 < lines; L0 += 32)
      for (int t0b = 0; t0b < len; t0b += 32)
        for (int L = L0; L < min(L0 + 32, lines); L++)
          for (int t = t0b; t < min(t0b + 32, len); t++) {
            uint16_t v = yc ? g26Room[(size_t)t * W + L] : g26Room[(size_t)L * W + t];
            g26RoomN[(size_t)L * len + (asc ? t : len - 1 - t)] = m.swap ? g26Swap(v) : v;
          }
    g26RoomNSig = g26RoomSig; g26RoomNKey = key;
  }
  for (int L = 0; L < lines; L++) {
    int i0 = lineStart(L, 0), i1 = lineStart(L, len - 1);
    memcpy(m.buf + min(i0, i1), g26RoomN + (size_t)L * len, (size_t)len * 2);
  }
  g26BlitMs = millis() - t0;
}
