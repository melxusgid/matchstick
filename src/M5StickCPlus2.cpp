// SPDX-License-Identifier: MIT
#include "M5StickCPlus2.h"

#include <driver/gpio.h>
#include <esp_sleep.h>

stick::Device StickCP2;
stick::Device &M5 = StickCP2;

namespace stick {

// The screen and the SD card share wires, so the card must never be selected by accident.
static void deselectSd() {
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
}

static bool buttonDown() { return digitalRead(PIN_BUTTON) == LOW; }

Display::Display() {
  auto bus = _bus.config();
  bus.spi_host = SPI2_HOST;
  bus.spi_mode = 3;
  bus.spi_3wire = false;
  bus.freq_write = 40000000;
  bus.pin_sclk = PIN_SCLK;
  bus.pin_mosi = PIN_MOSI;
  bus.pin_miso = PIN_MISO;
  bus.pin_dc = PIN_LCD_DC;
  _bus.config(bus);

  auto light = _light.config();
  light.pin_bl = PIN_BACKLIGHT;
  _light.config(light);

  auto panel = _stickPanel.config();
  panel.pin_cs = PIN_LCD_CS;
  panel.pin_rst = PIN_LCD_RST;
  _stickPanel.config(panel);

  _stickPanel.setBus(&_bus);
  _stickPanel.setLight(&_light);
  setPanel(&_stickPanel);
}

void Power::deepSleep(uint64_t micros, bool) {
  StickCP2.Display.setBrightness(0);
  StickCP2.Display.sleep();
  // Pins float in deep sleep; hold the backlight off and the SD card deselected.
  pinMode(PIN_BACKLIGHT, OUTPUT);
  digitalWrite(PIN_BACKLIGHT, LOW);
  deselectSd();
  gpio_hold_en((gpio_num_t)PIN_BACKLIGHT);
  gpio_hold_en((gpio_num_t)PIN_SD_CS);
  if (micros != sleep_no_timer) esp_sleep_enable_timer_wakeup(micros);
  esp_deep_sleep_start();
}

RtcDateTime Rtc::getDateTime() const {
  const time_t now = ::time(nullptr);
  struct tm t;
  gmtime_r(&now, &t);
  RtcDateTime out;
  out.date.year = t.tm_year + 1900;
  out.date.month = t.tm_mon + 1;
  out.date.date = t.tm_mday;
  out.date.weekDay = t.tm_wday;
  out.time.hours = t.tm_hour;
  out.time.minutes = t.tm_min;
  out.time.seconds = t.tm_sec;
  return out;
}

void Device::begin(const Config &cfg) {
  gpio_hold_dis((gpio_num_t)PIN_BACKLIGHT);
  gpio_hold_dis((gpio_num_t)PIN_SD_CS);
  deselectSd();
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  if (cfg.serial_baudrate) Serial.begin(cfg.serial_baudrate);

  Display.init();
  _started = true;
  showHint();
  delay(1); // let the pull-up settle
  _buttons.update(millis(), buttonDown());
}

void Device::update() {
  _buttons.update(millis(), buttonDown());
  if (_hint[0] && Display.getRotation() != _hintRotation) showHint();
}

void Device::oneButton(StickAction tap, StickAction doubleTap, StickAction hold, const char *hint) {
  _buttons.gestures.map(tap, doubleTap, hold);
  char next[sizeof(_hint)];
  strlcpy(next, hint ? hint : "", sizeof(next));
  if (strcmp(next, _hint) == 0) return;
  strcpy(_hint, next);
  if (_started) showHint();
}

void Device::setFlipped(bool flipped) {
  if (flipped == Display.flipped()) return;
  Display.setFlipped(flipped);
  if (_started) showHint();
}

void Device::showHint() {
  _hintRotation = Display.getRotation();
  Display.drawSurround(_hint);
}

// USB serial takes only part of a write when the computer is slow to read.
static bool sendAll(Stream &out, const uint8_t *data, size_t len) {
  uint32_t lastProgress = millis();
  while (len) {
    const size_t sent = out.write(data, len);
    if (sent) {
      data += sent;
      len -= sent;
      lastProgress = millis();
    } else if (millis() - lastProgress > 2000) {
      return false;
    } else {
      delay(1);
    }
  }
  return true;
}

bool Device::sendScreenshot(Stream &out, lgfx::LGFX_Sprite *canvas) {
  const bool have = canvas && canvas->getBuffer();
  const char *header = have ? "SHOT 240 135\n" : "SHOT 0 0\n";
  if (!sendAll(out, (const uint8_t *)header, strlen(header)) || !have) return false;
  uint8_t row[240 * 2];
  for (int y = 0; y < 135; ++y) {
    for (int x = 0; x < 240; ++x) {
      const bool inside = x < canvas->width() && y < canvas->height();
      const uint16_t color = inside ? canvas->readPixel(x, y) : 0;
      row[2 * x] = color & 0xFF;
      row[2 * x + 1] = color >> 8;
    }
    if (!sendAll(out, row, sizeof(row))) return false;
  }
  return true;
}

} // namespace stick
