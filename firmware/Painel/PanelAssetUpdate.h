// GameHub Guition — atualização da arte 2.6 do microSD pela rede, em duas fases.
//
// Restrição do hardware: o cartão só pode ser montado no início, antes do
// Wi-Fi, porque o rádio ESP-Hosted usa o mesmo controlador SDMMC. Por isso
// NADA escreve no cartão com o Wi-Fi ativo:
//   fase rede  — baixa o pacote do Pi, valida manifesto/caminhos/tamanhos/
//                SHA-256 e guarda os bytes validados na área de espera
//                (partição "ffat", hoje sem uso: 9,88 MiB no esquema
//                app3M_fat9M_16MB; o pacote tem ~2,46 MB);
//   fase boot  — na inicialização seguinte, antes do Wi-Fi, aplica o pacote
//                ao cartão em pasta temporária, confere os hashes de volta e
//                só então troca as pastas, mantendo a arte anterior como
//                retorno. Qualquer falha mantém a arte atual.
//
// Este header é a lógica pura (sem Arduino): lista fechada de arquivos,
// validações, máquina de estados e o formato do container de espera.
// Quem faz rede/flash/cartão é PanelAssetUpdateIo.h. Testes de host em
// firmware/tests/test_panel_asset_update.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace panelasset {

// ---- Lista fechada (a mesma de PanelAssets26.h; o manifesto não inventa) --
struct Expected {
  const char* path;
  const char* format;
  int width;
  int height;
};
static constexpr int ASSET_COUNT = 6;
static constexpr Expected EXPECTED[ASSET_COUNT] = {
    {"room/room_base.rgb565", "RGB565_LE", 777, 452},
    {"room/room_pc_light.a8", "A8", 777, 452},
    {"room/room_console_light.a8", "A8", 777, 452},
    {"room/room_ceiling_light.a8", "A8", 777, 452},
    {"room/room_tv_glow.a8", "A8", 777, 452},
    {"room/room_monitor_glow.a8", "A8", 777, 452},
};
static constexpr uint32_t MANIFEST_MAX = 32768;

static constexpr uint32_t expectedSize(int id) {
  return (uint32_t)EXPECTED[id].width * (uint32_t)EXPECTED[id].height *
         (EXPECTED[id].format[0] == 'A' ? 1u : 2u);   // A8=1 byte, RGB565=2
}
static constexpr uint32_t packageBytes() {
  uint32_t total = 0;
  for (int i = 0; i < ASSET_COUNT; i++) total += expectedSize(i);
  return total;   // 2.458.428 bytes com as dimensões atuais
}

// Caminho relativo seguro: minúsculas, dígitos, "_", "-", "." e "/"; sem "..".
static inline bool safePath(const char* p) {
  if (!p) return false;
  size_t n = strlen(p);
  if (!n || n > 96 || p[0] == '/') return false;
  for (size_t i = 0; i < n; i++) {
    char c = p[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
              c == '-' || c == '.' || c == '/';
    if (!ok) return false;
    if (c == '.' && i + 1 < n && p[i + 1] == '.') return false;
    if (c == '/' && i + 1 < n && p[i + 1] == '/') return false;
  }
  return true;
}

static inline bool validSha256(const char* s) {
  if (!s || strlen(s) != 64) return false;
  for (int i = 0; i < 64; i++) {
    char c = s[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

// Uma entrada do manifesto já lida do JSON por quem chama.
struct Entry {
  const char* path = nullptr;
  const char* format = nullptr;
  int width = 0;
  int height = 0;
  uint32_t size = 0;
  const char* sha256 = nullptr;
};

enum class Reject {
  None,
  Schema,        // schema_version/target errados ou manifesto ilegível
  UnsafePath,    // caminho fora do padrão seguro
  Duplicate,     // caminho repetido
  UnknownAsset,  // arquivo fora da lista fechada
  MissingAsset,  // falta um dos 6 arquivos
  Format,        // formato/dimensões/tamanho diferentes do esperado
  BadSha,        // sha256 malformado
};

// Valida o manifesto inteiro. Diferente do carregador do cartão (que aceita
// camada ausente), a atualização exige o pacote completo e exato: trocar a
// arte por um pacote parcial nunca é o que o dono pediu. Em sucesso, order[]
// recebe, para cada id esperado, o índice da entrada correspondente.
static inline Reject validateManifest(int schemaVersion, const char* target,
                                      const Entry* entries, int count,
                                      int order[ASSET_COUNT]) {
  if (schemaVersion != 1 || !target || strcmp(target, "2.6") != 0 || !entries)
    return Reject::Schema;
  for (int i = 0; i < ASSET_COUNT; i++) order[i] = -1;
  for (int i = 0; i < count; i++) {
    const Entry& e = entries[i];
    if (!safePath(e.path)) return Reject::UnsafePath;
    for (int j = 0; j < i; j++)
      if (strcmp(entries[j].path, e.path) == 0) return Reject::Duplicate;
    int id = -1;
    for (int k = 0; k < ASSET_COUNT; k++)
      if (strcmp(e.path, EXPECTED[k].path) == 0) id = k;
    if (id < 0) return Reject::UnknownAsset;
    if (!e.format || strcmp(e.format, EXPECTED[id].format) != 0 ||
        e.width != EXPECTED[id].width || e.height != EXPECTED[id].height ||
        e.size != expectedSize(id))
      return Reject::Format;
    if (!validSha256(e.sha256)) return Reject::BadSha;
    order[id] = i;
  }
  for (int i = 0; i < ASSET_COUNT; i++)
    if (order[i] < 0) return Reject::MissingAsset;
  return Reject::None;
}

static inline const char* rejectText(Reject r) {
  switch (r) {
    case Reject::None: return "ok";
    case Reject::Schema: return "manifesto incompatível";
    case Reject::UnsafePath: return "caminho inválido no manifesto";
    case Reject::Duplicate: return "recurso duplicado no manifesto";
    case Reject::UnknownAsset: return "arquivo fora da lista esperada";
    case Reject::MissingAsset: return "pacote incompleto";
    case Reject::Format: return "formato ou tamanho diferente do esperado";
    case Reject::BadSha: return "SHA-256 malformado no manifesto";
  }
  return "manifesto rejeitado";
}

// ---- Máquina de estados ----------------------------------------------------
// idle → downloading → validating → waiting_boot → applying → applied
// qualquer falha → failed (arte atual intacta); applied/failed → idle ao
// dispensar. waiting_boot sobrevive ao reinício pelo cabeçalho do container.
enum class State {
  Idle,
  Downloading,
  Validating,
  WaitingBoot,
  Applying,
  Applied,
  Failed,
};

struct Machine {
  State state = State::Idle;
  uint32_t doneBytes = 0;    // baixados (fase rede) ou aplicados (fase boot)
  uint32_t totalBytes = 0;
  char message[96] = "";     // pt-BR, sem segredo; vai para tela e status
};

static inline void setMessage(Machine& m, const char* text) {
  if (!text) text = "";
  size_t n = strlen(text);
  if (n >= sizeof(m.message)) n = sizeof(m.message) - 1;
  memcpy(m.message, text, n);
  m.message[n] = 0;
}

static inline bool busy(const Machine& m) {
  return m.state == State::Downloading || m.state == State::Validating ||
         m.state == State::Applying;
}
static inline int progressPct(const Machine& m) {
  if (!m.totalBytes) return 0;
  uint32_t pct = (uint32_t)(((uint64_t)m.doneBytes * 100) / m.totalBytes);
  return pct > 100 ? 100 : (int)pct;
}

// Disparo só pelo painel, com confirmação; nunca com outra fase em curso.
static inline bool beginDownload(Machine& m) {
  if (busy(m) || m.state == State::WaitingBoot) return false;
  m.state = State::Downloading;
  m.doneBytes = 0;
  m.totalBytes = packageBytes();
  setMessage(m, "Baixando a arte nova do Pi…");
  return true;
}
static inline void noteDownloaded(Machine& m, uint32_t bytes) {
  if (m.state != State::Downloading) return;
  m.doneBytes = bytes > m.totalBytes ? m.totalBytes : bytes;
}
static inline bool beginValidate(Machine& m) {
  if (m.state != State::Downloading || m.doneBytes != m.totalBytes) return false;
  m.state = State::Validating;
  setMessage(m, "Conferindo os arquivos baixados…");
  return true;
}
// Só entra em espera depois de validar tudo e gravar o cabeçalho por último:
// queda de energia antes disso deixa a área sem pacote pendente.
static inline bool markWaitingBoot(Machine& m) {
  if (m.state != State::Validating) return false;
  m.state = State::WaitingBoot;
  setMessage(m, "Arte nova pronta. Reinicie o painel para aplicar.");
  return true;
}
static inline bool beginApply(Machine& m) {
  if (m.state != State::WaitingBoot) return false;
  m.state = State::Applying;
  m.doneBytes = 0;
  m.totalBytes = packageBytes();
  setMessage(m, "Aplicando a arte nova no cartão…");
  return true;
}
static inline void noteApplied(Machine& m, uint32_t bytes) {
  if (m.state != State::Applying) return;
  m.doneBytes = bytes > m.totalBytes ? m.totalBytes : bytes;
}
static inline bool markApplied(Machine& m) {
  if (m.state != State::Applying || m.doneBytes != m.totalBytes) return false;
  m.state = State::Applied;
  setMessage(m, "Arte nova aplicada. A anterior ficou guardada no cartão.");
  return true;
}
static inline void fail(Machine& m, const char* why) {
  m.state = State::Failed;
  setMessage(m, why && why[0] ? why : "Atualização da arte falhou. Arte atual mantida.");
}
static inline void dismiss(Machine& m) {
  if (busy(m) || m.state == State::WaitingBoot) return;
  m.state = State::Idle;
  m.doneBytes = m.totalBytes = 0;
  setMessage(m, "");
}
static inline const char* stateName(State s) {
  switch (s) {
    case State::Idle: return "idle";
    case State::Downloading: return "downloading";
    case State::Validating: return "validating";
    case State::WaitingBoot: return "waiting_boot";
    case State::Applying: return "applying";
    case State::Applied: return "applied";
    case State::Failed: return "failed";
  }
  return "idle";
}

// ---- Container na área de espera (partição ffat, escrita crua) -------------
// Layout fixo, alinhado ao setor de 4 KiB da flash:
//   [0]            cabeçalho (1 setor; gravado POR ÚLTIMO, já validado)
//   [4096]         manifesto JSON (até 32 KiB)
//   [4096+32768]   arquivos na ordem da lista fechada, cada um alinhado
// Sem cabeçalho válido (magic + CRC) não há pacote pendente: é assim que
// download interrompido e área limpa se apresentam no boot.
static constexpr uint32_t SECTOR = 4096;
static constexpr uint32_t HEADER_OFFSET = 0;
static constexpr uint32_t MANIFEST_OFFSET = SECTOR;
static constexpr uint32_t ASSETS_OFFSET = SECTOR + MANIFEST_MAX;

static constexpr uint32_t alignSector(uint32_t n) {
  return (n + SECTOR - 1) / SECTOR * SECTOR;
}
static constexpr uint32_t assetOffset(int id) {
  uint32_t off = ASSETS_OFFSET;
  for (int i = 0; i < id; i++) off += alignSector(expectedSize(i));
  return off;
}
static constexpr uint32_t containerBytes() {
  return assetOffset(ASSET_COUNT - 1) + alignSector(expectedSize(ASSET_COUNT - 1));
}

struct Header {
  char magic[8];            // "GHART26\0"
  uint32_t version;         // 1
  uint32_t manifestBytes;   // tamanho real do manifesto guardado
  uint32_t totalBytes;      // soma dos arquivos (packageBytes)
  char manifestSha[65];     // SHA-256 do manifesto, hex minúsculo
  uint32_t crc;             // CRC-32 de todos os campos anteriores
};

static inline uint32_t crc32(const uint8_t* data, size_t n) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; i++) {
    crc ^= data[i];
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1));
  }
  return crc ^ 0xFFFFFFFFu;
}

static inline void sealHeader(Header& h, uint32_t manifestBytes, const char* manifestSha) {
  memset(&h, 0, sizeof(h));
  memcpy(h.magic, "GHART26", 8);
  h.version = 1;
  h.manifestBytes = manifestBytes;
  h.totalBytes = packageBytes();
  if (manifestSha) {
    size_t n = strlen(manifestSha);
    if (n > 64) n = 64;
    memcpy(h.manifestSha, manifestSha, n);
  }
  h.crc = crc32((const uint8_t*)&h, offsetof(Header, crc));
}

// Cabeçalho íntegro e coerente com o pacote esperado desta versão.
static inline bool headerValid(const Header& h) {
  if (memcmp(h.magic, "GHART26", 8) != 0 || h.version != 1) return false;
  if (!h.manifestBytes || h.manifestBytes > MANIFEST_MAX) return false;
  if (h.totalBytes != packageBytes()) return false;
  if (!validSha256(h.manifestSha)) return false;
  return h.crc == crc32((const uint8_t*)&h, offsetof(Header, crc));
}

}  // namespace panelasset
