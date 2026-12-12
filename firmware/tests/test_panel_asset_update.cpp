// Testes de host da atualização da arte 2.6 em duas fases (validações,
// máquina de estados e container de espera). Sem rede, flash ou cartão.
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include "PanelAssetUpdate.h"

using namespace panelasset;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}

static const char* SHA = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

static void fillValid(Entry e[ASSET_COUNT]) {
  for (int i = 0; i < ASSET_COUNT; i++)
    e[i] = {EXPECTED[i].path, EXPECTED[i].format, EXPECTED[i].width,
            EXPECTED[i].height, expectedSize(i), SHA};
}

int main() {
  // Tamanhos reais do pacote e do container (cabem na ffat de 9,88 MiB).
  check("pacote tem 2458428 bytes", packageBytes() == 2458428u);
  check("base rgb565 tem o dobro da mascara a8", expectedSize(0) == 2 * expectedSize(1));
  check("container cabe na particao ffat", containerBytes() < 9u * 1024u * 1024u);
  check("offsets alinhados ao setor",
        assetOffset(0) == ASSETS_OFFSET && assetOffset(1) % SECTOR == 0 &&
            assetOffset(5) > assetOffset(4));

  // Caminhos seguros.
  check("caminho da lista e seguro", safePath(EXPECTED[0].path));
  check("traversal rejeitado", !safePath("../segredo.rgb565"));
  check("absoluto rejeitado", !safePath("/gamehub/assets/2.6/manifest.json"));
  check("maiuscula rejeitada", !safePath("Room/room_base.rgb565"));
  check("barra dupla rejeitada", !safePath("room//room_base.rgb565"));
  check("vazio rejeitado", !safePath(""));

  // SHA-256 bem formado.
  check("sha valido", validSha256(SHA));
  check("sha curto rejeitado", !validSha256("abc"));
  check("sha maiusculo rejeitado",
        !validSha256("0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef"));

  // Manifesto completo e exato, em qualquer ordem.
  {
    Entry e[ASSET_COUNT];
    fillValid(e);
    Entry shuffled[ASSET_COUNT] = {e[3], e[0], e[5], e[1], e[4], e[2]};
    int order[ASSET_COUNT];
    check("manifesto valido em outra ordem",
          validateManifest(1, "2.6", shuffled, ASSET_COUNT, order) == Reject::None &&
              order[0] == 1 && order[3] == 0 && order[2] == 5);
  }
  {
    Entry e[ASSET_COUNT];
    fillValid(e);
    int order[ASSET_COUNT];
    check("schema errado rejeitado",
          validateManifest(2, "2.6", e, ASSET_COUNT, order) == Reject::Schema);
    check("target errado rejeitado",
          validateManifest(1, "2.5", e, ASSET_COUNT, order) == Reject::Schema);
    check("pacote incompleto rejeitado",
          validateManifest(1, "2.6", e, ASSET_COUNT - 1, order) == Reject::MissingAsset);
    e[2].path = "room/extra.a8";
    check("arquivo fora da lista rejeitado",
          validateManifest(1, "2.6", e, ASSET_COUNT, order) == Reject::UnknownAsset);
    fillValid(e);
    e[1] = e[0];
    check("duplicata rejeitada",
          validateManifest(1, "2.6", e, ASSET_COUNT, order) == Reject::Duplicate);
    fillValid(e);
    e[0].path = "../room_base.rgb565";
    check("caminho inseguro rejeitado",
          validateManifest(1, "2.6", e, ASSET_COUNT, order) == Reject::UnsafePath);
    fillValid(e);
    e[4].size -= 1;
    check("tamanho diferente rejeitado",
          validateManifest(1, "2.6", e, ASSET_COUNT, order) == Reject::Format);
    fillValid(e);
    e[4].width = 776;
    check("dimensao diferente rejeitada",
          validateManifest(1, "2.6", e, ASSET_COUNT, order) == Reject::Format);
    fillValid(e);
    e[4].format = "RGB565_LE";
    check("formato diferente rejeitado",
          validateManifest(1, "2.6", e, ASSET_COUNT, order) == Reject::Format);
    fillValid(e);
    e[4].sha256 = "xyz";
    check("sha malformado rejeitado",
          validateManifest(1, "2.6", e, ASSET_COUNT, order) == Reject::BadSha);
  }

  // Máquina de estados: caminho feliz baixar → validar → esperar → aplicar.
  {
    Machine m;
    check("comeca idle", m.state == State::Idle && !busy(m));
    check("nao aplica sem esperar boot", !beginApply(m));
    check("download comeca pelo painel", beginDownload(m) && busy(m));
    check("segundo disparo barrado", !beginDownload(m));
    noteDownloaded(m, packageBytes() / 2);
    check("progresso pela metade", progressPct(m) == 50);
    check("nao valida incompleto", !beginValidate(m));
    noteDownloaded(m, packageBytes());
    check("valida completo", beginValidate(m));
    check("espera boot apos validar", markWaitingBoot(m) && !busy(m));
    check("nao baixa por cima do pendente", !beginDownload(m));
    check("nao dispensa pendente", (dismiss(m), m.state == State::WaitingBoot));
    check("aplica no boot", beginApply(m) && busy(m));
    noteApplied(m, packageBytes());
    check("aplicado completo", markApplied(m) && progressPct(m) == 100);
    dismiss(m);
    check("dispensa volta ao idle", m.state == State::Idle && m.message[0] == 0);
  }
  // Falha em qualquer fase mantém a arte atual e permite tentar de novo.
  {
    Machine m;
    beginDownload(m);
    fail(m, "Pi não respondeu. Arte atual mantida.");
    check("falha registra motivo", m.state == State::Failed &&
                                       std::strstr(m.message, "Arte atual mantida"));
    check("pode tentar de novo apos falha", beginDownload(m));
    fail(m, "");
    check("falha sem motivo tem texto padrao", m.message[0] != 0);
  }

  // Cabeçalho do container: selado valida; qualquer adulteração invalida.
  {
    Header h;
    sealHeader(h, 1234, SHA);
    check("cabecalho selado valida", headerValid(h));
    Header copy = h;
    copy.manifestBytes = 1235;
    check("tamanho adulterado invalida", !headerValid(copy));
    copy = h;
    copy.magic[0] = 'X';
    check("magic errado invalida", !headerValid(copy));
    copy = h;
    copy.totalBytes -= 1;
    copy.crc = crc32((const uint8_t*)&copy, offsetof(Header, crc));
    check("total diferente do pacote invalida mesmo com crc certo", !headerValid(copy));
    Header erased;
    std::memset(&erased, 0xFF, sizeof(erased));   // flash apagada
    check("area apagada nao tem pacote pendente", !headerValid(erased));
    sealHeader(h, MANIFEST_MAX + 1, SHA);
    check("manifesto grande demais invalida", !headerValid(h));
  }

  std::printf(failures ? "FALHAS: %d\n" : "TODOS PASSARAM\n", failures);
  return failures ? 1 : 0;
}
