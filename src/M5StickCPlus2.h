// SPDX-License-Identifier: MIT
// Stands in for the M5StickCPlus2 library on a Waveshare ESP32-C6-LCD-1.47.
#pragma once

#include <Arduino.h>
#include <time.h>
#include <M5GFX.h>

#include "StickGestures.h"
#include "StickPanel.h"

namespace stick {

constexpr int PIN_MOSI = 6, PIN_SCLK = 7, PIN_MISO = 5;
constexpr int PIN_LCD_CS = 14, PIN_LCD_DC = 15, PIN_LCD_RST = 21, PIN_BACKLIGHT = 22;
constexpr int PIN_SD_CS = 4;
constexpr int PIN_BUTTON = 9;

class Display : public lgfx::LGFX_Device {
public:
  Display();
  void drawSurround(const char *hint) { _stickPanel.drawSurround(hint); }
  void setFlipped(bool flipped) { _stickPanel.setFlipped(flipped); }
  bool flipped() const { return _stickPanel.flipped(); }

private:
  lgfx::Bus_SPI _bus;
  lgfx::Light_PWM _light;
  StickPanel _stickPanel;
};

// Parts this board does not have. Calls do nothing and report "not there".

struct Speaker {
  bool begin() { return false; }
  void end() {}
  bool isEnabled() const { return false; }
  bool isRunning() const { return false; }
  size_t isPlaying() const { return 0; }
  size_t isPlaying(uint8_t) const { return 0; }
  void setVolume(uint8_t volume) { _volume = volume; }
  uint8_t getVolume() const { return _volume; }
  void setAllChannelVolume(uint8_t) {}
  void setChannelVolume(uint8_t, uint8_t) {}
  uint8_t getChannelVolume(uint8_t) const { return 0; }
  void stop() {}
  void stop(uint8_t) {}
  template <class... Args> bool tone(Args &&...) { return false; }
  template <class... Args> bool playRaw(Args &&...) { return false; }
  template <class... Args> bool playWav(Args &&...) { return false; }

private:
  uint8_t _volume = 64;
};

struct Power {
  bool begin() { return true; }
  int32_t getBatteryLevel() const { return 100; }
  int16_t getBatteryVoltage() const { return 4200; }
  int32_t getBatteryCurrent() const { return 0; }
  int16_t getVBUSVoltage() const { return 5000; }
  bool isCharging() const { return false; }
  bool setBatteryCharge(bool) { return false; }
  template <class... Args> bool setExtOutput(Args &&...) { return false; }
  bool getExtOutput() const { return false; }
  void setLed(uint8_t = 255) {}
  bool setVibration(uint8_t) { return false; }

  // Each of these ends in a restart, as if the board had been plugged in again.
  static constexpr uint64_t sleep_no_timer = ~0ull;
  void powerOff() { deepSleep(); } // RESET or unplugging brings it back
  void deepSleep(uint64_t micros = sleep_no_timer, bool touchWakeup = false);
  bool timerSleep(int seconds) {
    if (seconds <= 0) return false;
    deepSleep(seconds * 1000000ull);
    return true;
  }
};

struct ImuVector {
  float x, y, z;
};
struct ImuData {
  uint32_t usec;
  ImuVector accel, gyro, mag;
};

// Always lying flat and still.
struct Imu {
  bool begin() { return false; }
  bool isEnabled() const { return false; }
  int getType() const { return 0; }
  int update() { return 0; }
  ImuData getImuData() const { return {0, {0, 0, 1}, {0, 0, 0}, {0, 0, 0}}; }
  bool getAccel(float *x, float *y, float *z) const { return set(x, y, z, 1); }
  bool getAccelData(float *x, float *y, float *z) const { return set(x, y, z, 1); }
  bool getGyro(float *x, float *y, float *z) const { return set(x, y, z, 0); }
  bool getGyroData(float *x, float *y, float *z) const { return set(x, y, z, 0); }
  bool getMag(float *x, float *y, float *z) const { return set(x, y, z, 0); }
  bool getTemp(float *t) const {
    *t = 0;
    return false;
  }
  bool sleep() { return false; }

private:
  static bool set(float *x, float *y, float *z, float up) {
    *x = *y = 0;
    *z = up;
    return false;
  }
};

struct RtcDate {
  int16_t year = 1970;
  int8_t month = 1, date = 1, weekDay = 4;
};
struct RtcTime {
  int8_t hours = 0, minutes = 0, seconds = 0;
};
struct RtcDateTime {
  RtcDate date;
  RtcTime time;
};

// Reads the ESP32's own clock (UTC), which is right once a sketch has used NTP.
struct Rtc {
  bool begin() { return false; }
  bool isEnabled() const { return false; }
  bool getVoltLow() const { return false; }
  RtcDateTime getDateTime() const;
  RtcDate getDate() const { return getDateTime().date; }
  RtcTime getTime() const { return getDateTime().time; }
  void setDateTime(const struct tm *) {}
  void setDateTime(const RtcDateTime &) {}
  void setDate(const struct tm *) {}
  void setDate(const RtcDate &) {}
  void setTime(const struct tm *) {}
  void setTime(const RtcTime &) {}
  void setSystemTimeFromRtc(struct timezone * = nullptr) {}
};

// The usual settings, so that sketches that set them compile. Only
// serial_baudrate does anything; the screen is always cleared.
struct Config {
  uint32_t serial_baudrate = 115200;
  bool clear_display = true;
  bool output_power = true;
  bool pmic_button = true;
  bool internal_imu = true;
  bool internal_rtc = true;
  bool internal_mic = true;
  bool internal_spk = true;
  bool external_imu = false;
  bool external_rtc = false;
  bool disable_rtc_irq = true;
  uint8_t led_brightness = 0;
};

class Device {
public:
  using config_t = Config;

  stick::Display Display;
  stick::Display &Lcd = Display;
  StickButton &BtnA = _buttons.a;
  StickButton &BtnB = _buttons.b;
  StickButton &BtnPWR = _buttons.power;
  stick::Speaker Speaker;
  stick::Power Power;
  stick::Imu Imu;
  stick::Rtc Rtc;

  Config config() const { return Config(); }
  void begin(const Config &cfg = Config());
  void update();

  // What the one button does from now on, and a short line to say so (none clears it).
  void oneButton(StickAction tap, StickAction doubleTap, StickAction hold, const char *hint = nullptr);

  // Turns everything half way round, for holding the board the other way up. The rotation
  // the sketch set still counts from there. Call it after begin(), then draw the screen again.
  void setFlipped(bool flipped);
  bool flipped() const { return Display.flipped(); }

  // Writes "SHOT 240 135\n" and the canvas as RGB565, low byte first. The panel cannot
  // be read, so without a canvas it writes "SHOT 0 0\n" and returns false.
  bool sendScreenshot(Stream &out, lgfx::LGFX_Sprite *canvas = nullptr);

private:
  void showHint();

  StickButtons _buttons;
  char _hint[64] = "";
  uint8_t _hintRotation = 0;
  bool _started = false;
};

} // namespace stick

extern stick::Device StickCP2;
extern stick::Device &M5;
