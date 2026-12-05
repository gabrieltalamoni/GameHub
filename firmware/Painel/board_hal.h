// MiSTer Monitor
// Copyright (C) 2025-2026 chipster6502
// SPDX-License-Identifier: GPL-3.0-or-later

// ============================================================================
//  Compatibility layer for the Guition JC8012P4A1C (10.1" ESP32-P4)
//
//  Provides the same `display` + `Board` facade as the CYD ports, so the
//  sketch's drawing and input logic stays hardware-agnostic.
//
//  Hardware:
//    - Panel:   800x1280 MIPI-DSI, JD9365 controller, software-rotated to
//               landscape. GameHub draws on the complete 1280x800 area
//               (see Panel_JD9365.hpp).
//    - Touch:   GSL3680 capacitive over I2C, via the vendor esp_lcd driver.
//    - Storage: microSD on the SDMMC peripheral, slot 0, IO bank powered by
//               the on-chip LDO channel 4. The core's ESP32P4 Dev Module
//               variant already selects that slot and LDO for SD_MMC. It also
//               pulses its reference board's SD power switch on GPIO45, which
//               here is only an expansion-header pin.
//    - WiFi:    ESP32-C6 coprocessor over SDIO (ESP-Hosted), handled by the
//               core. No pin setup needed; connection pattern in the .ino.
//
//  Confirmed pinout (vendor schematic):
//    LCD:    RST=27  BL=23 (PWM, active high)     D-PHY power: LDO channel 3
//    Touch:  SDA=7   SCL=8   RST=22  INT=21
//    SD:     CLK=43  CMD=44  D0..D3=39..42         IO power:    LDO channel 4
//    C6:     SDIO CLK=18 CMD=19 D0..D3=14..17 RST=54 (esp_hosted defaults)
//    Other:  WS2812 LED data=26, audio codec on I2S (both unused)
// ============================================================================

#pragma once

#include <FS.h>       // antes do M5GFX: liga o suporte a arquivos (drawJpgFile/drawPngFile)
#include <M5GFX.h>
#include <SD_MMC.h>
#include "Panel_JD9365.hpp"
#include "src/touch/gsl3680_touch.h"

// ---------- Touch wiring ---------------------------------------------------
#define JC8012_TP_SDA  7
#define JC8012_TP_SCL  8
#define JC8012_TP_RST  22
#define JC8012_TP_INT  21

// The sketch uses the Arduino FS API through `SD`; on this board that is the
// SDMMC card. Same call sites as the SPI boards, different transport.
static fs::SDMMCFS& SD = SD_MMC;

extern m5gfx_user::LGFX_JC8012P4A1C display;

// ---------- Touch state structs (identical contract to the CYD ports) ------

struct TouchDetail {
  bool _pressed = false;
  bool held = false;      // dedo encostado agora (para arrastar)
  int  x = 0;
  int  y = 0;
  bool wasPressed() const { return _pressed; }
};

struct BoardTouch {
  // Latest polled state, refreshed by Board.update().
  TouchDetail _current;
  TouchDetail getDetail() { return _current; }
};

// Um toque é publicado como evento (borda de pressão e de soltura) por uma task
// própria. Sem isso o render() de ~220 ms bloqueava a leitura do controlador e
// engolia qualquer toque mais curto que um quadro.
struct TouchEvent {
  uint16_t x = 0, y = 0;
  uint32_t at = 0;
  bool down = false;
};

struct BoardSpeaker {
  // No-op: the board has an audio codec on I2S, but this port does not drive it.
  void begin() {}
  void setVolume(int) {}
  void tone(int /*freq*/, int /*duration_ms*/) {}
};

struct BoardConfig {
  bool clear_display = true;
  bool output_power  = true;
  bool internal_imu  = false;
  bool external_imu  = false;
};

struct BoardClass {
  m5gfx_user::LGFX_JC8012P4A1C& Display = display;
  BoardTouch    Touch;
  BoardSpeaker  Speaker;

  BoardConfig config() { return BoardConfig(); }

  void begin(const BoardConfig& cfg) {
    display.init();                  // vendor DSI bring-up, rotation 1
    display.setColorDepth(16);
    if (cfg.clear_display) {
      display.fillScreen(TFT_BLACK);
    }
    display.setBrightness(204);      // 80%

    // Touch is optional: the display keeps working if the controller fails.
    _touchReady = _touch.begin();
    if (_touchReady) {
      // Portrait controller onto the landscape canvas; mapping confirmed on hardware.
      _touch.setRotationLandscape(false, false);
    }
  }

  bool touchReady() const { return _touchReady; }

  // A task lê o controlador a cada TOUCH_POLL_MS e publica as bordas. O laço
  // principal só consome, então um quadro longo não perde mais o toque.
  void startTouchTask() {
    if (!_touchReady || _touchQ) return;
    _touchQ = xQueueCreate(32, sizeof(TouchEvent));
    if (!_touchQ) return;
    xTaskCreatePinnedToCore([](void* arg) { static_cast<BoardClass*>(arg)->touchLoop(); },
                            "touch", 3072, this, 3, nullptr, 0);
  }

  bool nextTouch(TouchEvent& e) {
    return _touchQ && xQueueReceive(_touchQ, &e, 0) == pdTRUE;
  }

  // Diagnóstico pelo USB: injeta um evento na mesma fila do controlador.
  bool pushTouch(const TouchEvent& e) {
    return _touchQ && xQueueSend(_touchQ, &e, 0) == pdTRUE;
  }

  // Mount the card. Slot, pins and LDO come from the board variant.
  bool beginSD() {
    return SD_MMC.begin("/sdcard", false);
  }

  void update() {
    // wasPressed() == true for exactly one update cycle on the press edge.
    Touch._current._pressed = false;
    if (!_touchReady) return;
    // Com a task de toque ativa ela é a única dona do I2C; aqui não se lê nada.
    if (_touchQ) return;

    // The controller is polled over I2C; a short cadence is plenty for taps.
    const unsigned long now = millis();
    if (now - _lastPoll < TOUCH_POLL_MS) return;
    _lastPoll = now;

    uint16_t rx = 0, ry = 0;
    const bool nowPressed = _touch.getTouch(&rx, &ry);
    if (nowPressed) mapPoint(rx, ry, Touch._current.x, Touch._current.y);
    Touch._current.held = nowPressed;
    Touch._current._pressed = (nowPressed && !_lastTouchState);
    _lastTouchState = nowPressed;
  }

private:
  static constexpr unsigned long TOUCH_POLL_MS = 10;

  // Painel -> janela da interface: recorte do topo, espelho de 180 graus e limite.
  static void mapPoint(uint16_t rx, uint16_t ry, int& tx, int& ty) {
    tx = (int)rx;
    ty = (int)ry - JD9365_UI_INSET;
    if ((display.getRotation() & 3) == 3) {
      tx = display.width()  - 1 - tx;
      ty = display.height() - 1 - ty;
    }
    if (tx < 0) tx = 0;
    if (ty < 0) ty = 0;
    if (tx > display.width()  - 1) tx = display.width()  - 1;
    if (ty > display.height() - 1) ty = display.height() - 1;
  }

  void touchLoop() {
    bool last = false;
    for (;;) {
      uint16_t rx = 0, ry = 0;
      const bool now = _touch.getTouch(&rx, &ry);
      if (now != last) {
        TouchEvent e;
        e.down = now;
        e.at   = millis();
        if (now) {
          // mapPoint escreve int: usar temporários evita sobrescrever e.at,
          // que fica colado em x/y no struct (uint16_t).
          int tx = 0, ty = 0;
          mapPoint(rx, ry, tx, ty);
          e.x = (uint16_t)tx;
          e.y = (uint16_t)ty;
        }
        xQueueSend(_touchQ, &e, 0);
        last = now;
      }
      vTaskDelay(pdMS_TO_TICKS(TOUCH_POLL_MS));
    }
  }

  gsl3680_touch _touch{JC8012_TP_SDA, JC8012_TP_SCL, JC8012_TP_RST, JC8012_TP_INT};
  bool          _touchReady     = false;
  bool          _lastTouchState = false;
  unsigned long _lastPoll       = 0;
  QueueHandle_t _touchQ         = nullptr;
};

extern BoardClass Board;
