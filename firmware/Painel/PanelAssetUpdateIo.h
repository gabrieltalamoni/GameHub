#pragma once
// GameHub Guition — E/S da atualização da arte 2.6 em duas fases.
//
// Fase rede (Wi-Fi ativo): baixa o pacote do Pi, valida tudo e guarda na
// área de espera — a partição "ffat" (9,88 MiB no esquema app3M_fat9M_16MB,
// sem uso pelo firmware), escrita crua no formato de PanelAssetUpdate.h.
// O cabeçalho é gravado por último, já com tudo conferido: queda de energia
// ou falha antes disso não deixa pacote pendente. O cartão NÃO é montado
// nesta fase (o rádio ESP-Hosted usa o mesmo controlador SDMMC).
//
// Fase boot (antes do Wi-Fi): aplica o pacote pendente ao cartão em pasta
// temporária (2.6.nova), confere os SHA-256 de volta e só então troca as
// pastas, mantendo a arte anterior em 2.6.anterior como retorno. Qualquer
// falha mantém a arte atual e registra o motivo (tela, /api/status e NVS).
//
// Disparo somente pelo painel (Configurações, dois toques). Nenhuma rota
// HTTP da placa dispara a atualização — mesmo padrão da janela OTA.
#include <esp_partition.h>

static const esp_partition_t* assetStagingPartition() {
  return esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                  ESP_PARTITION_SUBTYPE_DATA_FAT, "ffat");
}

static void assetUpdateSaveResult() {
  prefs.begin("painel", false);
  prefs.putString("artState", panelasset::stateName(assetUpdate.state));
  prefs.putString("artMsg", assetUpdate.message);
  prefs.end();
}

static bool assetUpdateFail(const String& why) {
  panelasset::fail(assetUpdate, why.c_str());
  assetUpdateSaveResult();
  feedback(why);
  dirty = true;
  return false;
}

// Lê o manifesto JSON (baixado ou da área de espera) e valida a lista fechada.
// Em sucesso, shas[id] guarda o SHA-256 esperado de cada arquivo.
static bool assetParseManifest(const String& text, String shas[panelasset::ASSET_COUNT],
                               String& err) {
  JsonDocument doc;
  if (deserializeJson(doc, text.c_str()) || !doc["assets"].is<JsonArray>()) {
    err = "Manifesto da arte ilegível. Arte atual mantida.";
    return false;
  }
  JsonArray list = doc["assets"].as<JsonArray>();
  if ((int)list.size() > 32) {
    err = "Manifesto da arte grande demais. Arte atual mantida.";
    return false;
  }
  // Strings vivas durante a validação (o JsonDocument guarda os textos).
  std::vector<String> paths, formats, hashes;
  std::vector<panelasset::Entry> entries;
  paths.reserve(list.size());
  formats.reserve(list.size());
  hashes.reserve(list.size());
  entries.reserve(list.size());
  for (JsonObject e : list) {
    paths.push_back(e["path"] | "");
    formats.push_back(e["format"] | "");
    hashes.push_back(e["sha256"] | "");
    entries.push_back({paths.back().c_str(), formats.back().c_str(),
                       e["width"].as<int>(), e["height"].as<int>(),
                       e["size_bytes"].as<uint32_t>(), hashes.back().c_str()});
  }
  int order[panelasset::ASSET_COUNT];
  panelasset::Reject reject = panelasset::validateManifest(
      doc["schema_version"].as<int>(), doc["firmware_target"] | "",
      entries.data(), (int)entries.size(), order);
  if (reject != panelasset::Reject::None) {
    err = String("Pacote de arte recusado: ") + panelasset::rejectText(reject) +
          ". Arte atual mantida.";
    return false;
  }
  for (int id = 0; id < panelasset::ASSET_COUNT; id++)
    shas[id] = hashes[order[id]];
  return true;
}

static String assetShaOf(const uint8_t* data, size_t n) {
  G26Sha s;
  g26ShaInit(s);
  g26ShaUpdate(s, data, n);
  return g26ShaHex(s);
}

// Confere um arquivo já gravado na área de espera, lendo de volta da flash.
static bool assetVerifyStaged(const esp_partition_t* part, int id, const String& sha) {
  static uint8_t buf[8192];
  G26Sha s;
  g26ShaInit(s);
  uint32_t size = panelasset::expectedSize(id), done = 0;
  while (done < size) {
    size_t take = min((size_t)sizeof(buf), (size_t)(size - done));
    if (esp_partition_read(part, panelasset::assetOffset(id) + done, buf, take) != ESP_OK)
      return false;
    g26ShaUpdate(s, buf, take);
    done += (uint32_t)take;
  }
  return g26ShaHex(s) == sha;
}

// ---- Fase rede: baixar, validar e guardar na área de espera ----------------
// Roda na tarefa de comandos (commandBusy ligado): a tela continua viva e o
// progresso aparece nas Configurações e no /api/status.
static bool assetUpdateDownload() {
  String manifestText;
  if (!httpGet("/api/panel-assets/2.6/manifest.json", manifestText) ||
      !manifestText.length() || manifestText.length() > panelasset::MANIFEST_MAX)
    return assetUpdateFail("Pacote de arte não encontrado no Pi. Arte atual mantida.");
  String shas[panelasset::ASSET_COUNT], err;
  if (!assetParseManifest(manifestText, shas, err)) return assetUpdateFail(err);

  const esp_partition_t* part = assetStagingPartition();
  if (!part || part->size < panelasset::containerBytes())
    return assetUpdateFail("Sem área de espera para a arte nova. Arte atual mantida.");
  if (esp_partition_erase_range(part, 0, panelasset::containerBytes()) != ESP_OK)
    return assetUpdateFail("Falha ao preparar a área de espera. Arte atual mantida.");
  if (esp_partition_write(part, panelasset::MANIFEST_OFFSET, manifestText.c_str(),
                          manifestText.length()) != ESP_OK)
    return assetUpdateFail("Falha ao guardar o manifesto. Arte atual mantida.");

  static uint8_t buf[8192];
  uint32_t downloaded = 0;
  for (int id = 0; id < panelasset::ASSET_COUNT; id++) {
    HTTPClient http;
    http.setTimeout(30000);
    http.setConnectTimeout(3000);
    if (!http.begin(piBase() + "/api/panel-assets/2.6/files/" + String(id)))
      return assetUpdateFail("Não foi possível contatar o Pi. Arte atual mantida.");
    http.addHeader(panelevents::PANEL_HEADER, panelevents::PANEL_ID);
    int code = http.GET();
    int total = http.getSize();
    uint32_t size = panelasset::expectedSize(id);
    if (code != 200 || total != (int)size) {
      http.end();
      return assetUpdateFail("Download da arte incompleto. Arte atual mantida.");
    }
    WiFiClient* stream = http.getStreamPtr();
    G26Sha sha;
    g26ShaInit(sha);
    uint32_t got = 0;
    uint32_t lastByteAt = millis();
    bool ok = true;
    while (got < size) {
      int avail = stream->available();
      if (avail > 0) {
        size_t take = min((size_t)avail, min(sizeof(buf), (size_t)(size - got)));
        size_t read = stream->readBytes(buf, take);
        if (!read) { ok = false; break; }
        if (esp_partition_write(part, panelasset::assetOffset(id) + got, buf, read) != ESP_OK) {
          ok = false;
          break;
        }
        g26ShaUpdate(sha, buf, read);
        got += (uint32_t)read;
        lastByteAt = millis();
        panelasset::noteDownloaded(assetUpdate, downloaded + got);
      } else if (millis() - lastByteAt > 15000) {
        ok = false;
        break;
      } else {
        delay(2);
      }
    }
    http.end();
    if (!ok || got != size)
      return assetUpdateFail("Download da arte interrompido. Arte atual mantida.");
    if (g26ShaHex(sha) != shas[id])
      return assetUpdateFail("Arquivo da arte com SHA-256 diferente. Arte atual mantida.");
    downloaded += size;
    panelasset::noteDownloaded(assetUpdate, downloaded);
  }

  if (!panelasset::beginValidate(assetUpdate))
    return assetUpdateFail("Download da arte incompleto. Arte atual mantida.");
  dirty = true;
  for (int id = 0; id < panelasset::ASSET_COUNT; id++)
    if (!assetVerifyStaged(part, id, shas[id]))
      return assetUpdateFail("Conferência da arte guardada falhou. Arte atual mantida.");

  // Cabeçalho por último: é ele que marca o pacote como pendente no boot.
  panelasset::Header header;
  panelasset::sealHeader(header, (uint32_t)manifestText.length(),
                         assetShaOf((const uint8_t*)manifestText.c_str(),
                                    manifestText.length()).c_str());
  if (esp_partition_write(part, panelasset::HEADER_OFFSET, &header, sizeof(header)) != ESP_OK)
    return assetUpdateFail("Falha ao fechar o pacote de arte. Arte atual mantida.");
  panelasset::Header back;
  if (esp_partition_read(part, panelasset::HEADER_OFFSET, &back, sizeof(back)) != ESP_OK ||
      !panelasset::headerValid(back))
    return assetUpdateFail("Conferência do pacote de arte falhou. Arte atual mantida.");

  panelasset::markWaitingBoot(assetUpdate);
  assetUpdateSaveResult();
  feedback("Arte nova pronta. Reinicie o painel para aplicar.");
  dirty = true;
  return true;
}

// Disparo pela tela (dois toques nas Configurações). Nunca por HTTP.
static void requestAssetUpdate() {
  if (commandBusy || panelOta.active() || panelOta.uploading) {
    toast("Aguarde a operação atual terminar.");
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    toast("Sem Wi-Fi. A arte não foi baixada.");
    return;
  }
  if (!panelasset::beginDownload(assetUpdate)) {
    toast(assetUpdate.state == panelasset::State::WaitingBoot
              ? "Já há arte nova esperando o reinício."
              : "Atualização da arte já em andamento.");
    return;
  }
  commandBusy = true;
  assetUpdateRequested = true;
  dirty = true;
}

static void restartForAssetApply() {
  if (assetUpdate.state != panelasset::State::WaitingBoot) return;
  if (commandBusy || panelOta.uploading) {
    toast("Aguarde a operação atual terminar.");
    return;
  }
  g26RestartRequested = true;   // o boot aplica antes do Wi-Fi
}

// ---- Fase boot: aplicar ao cartão antes do Wi-Fi ---------------------------
static bool assetRemoveTree(const String& path) {
  File dir = SD_MMC.open(path);
  if (!dir) return true;   // não existe: nada a remover
  if (!dir.isDirectory()) {
    dir.close();
    return SD_MMC.remove(path);
  }
  bool ok = true;
  File child = dir.openNextFile();
  while (child) {
    String childPath = path + "/" + child.name();
    bool isDir = child.isDirectory();
    child.close();
    ok = (isDir ? assetRemoveTree(childPath) : SD_MMC.remove(childPath)) && ok;
    child = dir.openNextFile();
  }
  dir.close();
  return SD_MMC.rmdir(path) && ok;
}

static bool assetWriteToCard(const esp_partition_t* part, int id, const String& path,
                             const String& sha) {
  File f = SD_MMC.open(path, FILE_WRITE);
  if (!f) return false;
  static uint8_t buf[8192];
  G26Sha readBack;
  g26ShaInit(readBack);
  uint32_t size = panelasset::expectedSize(id), done = 0;
  bool ok = true;
  while (done < size) {
    size_t take = min(sizeof(buf), (size_t)(size - done));
    if (esp_partition_read(part, panelasset::assetOffset(id) + done, buf, take) != ESP_OK ||
        f.write(buf, take) != take) {
      ok = false;
      break;
    }
    done += (uint32_t)take;
  }
  f.close();
  if (!ok) return false;
  // Confere de volta do cartão: só troca as pastas com tudo íntegro.
  f = SD_MMC.open(path, FILE_READ);
  if (!f || f.size() != size) {
    if (f) f.close();
    return false;
  }
  done = 0;
  while (done < size) {
    size_t read = f.read(buf, min(sizeof(buf), (size_t)(size - done)));
    if (!read) break;
    g26ShaUpdate(readBack, buf, read);
    done += (uint32_t)read;
  }
  f.close();
  return done == size && g26ShaHex(readBack) == sha;
}

// Chamado no setup(), antes de g26LoadAssets() e do Wi-Fi.
static void assetUpdateBootApply() {
  // Resultado da última tentativa (para a tela/status depois do reinício).
  prefs.begin("painel", true);
  String lastState = prefs.getString("artState", "");
  String lastMsg = prefs.getString("artMsg", "");
  prefs.end();
  if (lastState == "applied") assetUpdate.state = panelasset::State::Applied;
  else if (lastState == "failed") assetUpdate.state = panelasset::State::Failed;
  if (lastMsg.length()) panelasset::setMessage(assetUpdate, lastMsg.c_str());

  const esp_partition_t* part = assetStagingPartition();
  if (!part || part->size < panelasset::containerBytes()) return;
  panelasset::Header header;
  if (esp_partition_read(part, panelasset::HEADER_OFFSET, &header, sizeof(header)) != ESP_OK ||
      !panelasset::headerValid(header))
    return;   // sem pacote pendente: boot normal

  assetUpdate.state = panelasset::State::WaitingBoot;
  if (!panelasset::beginApply(assetUpdate)) return;

  std::vector<uint8_t> raw(header.manifestBytes + 1, 0);
  String shas[panelasset::ASSET_COUNT], err;
  if (esp_partition_read(part, panelasset::MANIFEST_OFFSET, raw.data(),
                         header.manifestBytes) != ESP_OK ||
      assetShaOf(raw.data(), header.manifestBytes) != String(header.manifestSha) ||
      !assetParseManifest(String((const char*)raw.data()), shas, err)) {
    // Pacote guardado incoerente: limpa a espera para não tentar todo boot.
    esp_partition_erase_range(part, panelasset::HEADER_OFFSET, panelasset::SECTOR);
    panelasset::fail(assetUpdate, "Pacote de arte guardado inválido. Arte atual mantida.");
    assetUpdateSaveResult();
    return;
  }
  String manifestText((const char*)raw.data());

  if (!SD_MMC.begin("/sdcard", false)) {
    // Sem cartão agora: mantém o pendente para o próximo boot.
    panelasset::fail(assetUpdate,
                     "Sem cartão microSD para aplicar a arte. Ela continua esperando.");
    assetUpdate.state = panelasset::State::WaitingBoot;
    assetUpdateSaveResult();
    return;
  }
  const String root = "/gamehub/assets";
  const String current = root + "/2.6";
  const String next = root + "/2.6.nova";
  const String previous = root + "/2.6.anterior";
  bool ok = assetRemoveTree(next) && (SD_MMC.exists(root) || SD_MMC.mkdir(root));
  ok = ok && SD_MMC.mkdir(next) && SD_MMC.mkdir(next + "/room");
  if (ok) {
    File f = SD_MMC.open(next + "/manifest.json", FILE_WRITE);
    ok = f && f.print(manifestText) == manifestText.length();
    if (f) f.close();
  }
  uint32_t applied = 0;
  for (int id = 0; ok && id < panelasset::ASSET_COUNT; id++) {
    ok = assetWriteToCard(part, id, next + "/" + panelasset::EXPECTED[id].path, shas[id]);
    if (ok) {
      applied += panelasset::expectedSize(id);
      panelasset::noteApplied(assetUpdate, applied);
    }
  }
  if (!ok) {
    assetRemoveTree(next);
    SD_MMC.end();
    // Mantém o pendente: a arte atual não foi tocada e o próximo boot tenta
    // de novo (cartão cheio/removido costuma ser transitório).
    panelasset::fail(assetUpdate,
                     "Falha ao gravar a arte nova no cartão. Arte atual mantida.");
    assetUpdate.state = panelasset::State::WaitingBoot;
    assetUpdateSaveResult();
    return;
  }
  // Troca as pastas: a atual vira retorno (2.6.anterior) antes de a nova
  // assumir o nome que o carregador lê. Se a segunda troca falhar, volta.
  assetRemoveTree(previous);
  bool hadCurrent = SD_MMC.exists(current);
  ok = !hadCurrent || SD_MMC.rename(current, previous);
  if (ok && !SD_MMC.rename(next, current)) {
    if (hadCurrent) SD_MMC.rename(previous, current);
    ok = false;
  }
  SD_MMC.end();
  if (!ok) {
    panelasset::fail(assetUpdate,
                     "Falha ao trocar a pasta da arte. Arte atual mantida.");
    assetUpdate.state = panelasset::State::WaitingBoot;
    assetUpdateSaveResult();
    return;
  }
  esp_partition_erase_range(part, panelasset::HEADER_OFFSET, panelasset::SECTOR);
  panelasset::markApplied(assetUpdate);
  assetUpdateSaveResult();
  Serial.println("[ARTE] arte nova aplicada ao cartão; anterior em 2.6.anterior");
}
