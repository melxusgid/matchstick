// SPDX-License-Identifier: MIT
// A 240x135 window in the middle of a 172x320 ST7789 panel, with a line of
// text under it that the sketch cannot draw over.
#pragma once

#include <M5GFX.h>
#include <lgfx/v1/panel/Panel_ST7789.hpp>

class StickPanel : public lgfx::Panel_ST7789 {
public:
  static constexpr int APP_W = 135, APP_H = 240; // as the panel sees it, upright
  static constexpr int GLASS_W = 172, GLASS_H = 320;
  static constexpr int GLASS_X = 34; // first visible column of the 240 in memory
  static constexpr int SIDE = (GLASS_W - APP_W) / 2;   // 18, leaving 19 on the other side
  static constexpr int END = (GLASS_H - APP_H) / 2;
  static constexpr int HINT_H = 18;
  static constexpr int CORNER = 28;

  StickPanel() {
    _cfg.memory_width = 240;
    _cfg.memory_height = 320;
    _cfg.offset_rotation = 2; // this board is used the other way up from a StickC
    _cfg.invert = true;
    _cfg.rgb_order = true;
    _cfg.readable = false;
    _cfg.bus_shared = true;
    useWholeGlass(false);
  }

  bool init(bool use_reset) override {
    if (!Panel_ST7789::init(use_reset)) return false;
    // The backlight is still off here, so what memory held is never seen.
    setColorDepth(lgfx::rgb565_2Byte);
    startWrite();
    useWholeGlass(true);
    writeFillRectPreclipped(0, 0, _width, _height, 0);
    useWholeGlass(false);
    endWrite();
    return true;
  }

  // Turns the picture half way round. What is on the glass stays until it is drawn again.
  void setFlipped(bool flipped) {
    _cfg.offset_rotation = flipped ? 0 : 2;
    setRotation(_rotation);
  }
  bool flipped() const { return _cfg.offset_rotation == 0; }

  // Clears everything around the app area and writes the hint for the current rotation.
  void drawSurround(const char *hint);

private:
  void useWholeGlass(bool whole) {
    _cfg.panel_width = whole ? GLASS_W : APP_W;
    _cfg.panel_height = whole ? GLASS_H : APP_H;
    _cfg.offset_x = whole ? GLASS_X : GLASS_X + SIDE;
    _cfg.offset_y = whole ? 0 : END;
    setRotation(_rotation); // works out the memory window; the sketch's rotation stays
  }
};
