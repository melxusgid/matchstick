// SPDX-License-Identifier: MIT
#include "StickPanel.h"

void StickPanel::drawSurround(const char *hint) {
  startWrite();
  int x0 = _colstart, y0 = _rowstart;
  const int appW = _width, appH = _height;
  useWholeGlass(true);
  x0 -= _colstart; // now the app area's corner on the glass
  y0 -= _rowstart;
  const int w = _width, h = _height;
  const int x1 = x0 + appW, y1 = y0 + appH;
  writeFillRectPreclipped(0, 0, w, y0, 0);
  writeFillRectPreclipped(0, y1, w, h - y1, 0);
  writeFillRectPreclipped(0, y0, x0, appH, 0);
  writeFillRectPreclipped(x1, y0, w - x1, appH, 0);

  if (hint && *hint) {
    const int left = w > h ? CORNER : 4; // upright, the strip is clear of the corners
    const int room = w - 2 * left;
    lgfx::LGFX_Sprite text;
    text.setColorDepth(1);
    if (text.createSprite(room, HINT_H)) {
      text.setFont(&lgfx::fonts::Font2);
      if (text.textWidth(hint) > room) text.setFont(&lgfx::fonts::Font0);
      text.setTextWrap(false);
      text.setTextColor(1);
      text.setTextDatum(lgfx::middle_center);
      text.drawString(hint, room / 2, HINT_H / 2);
      const uint32_t grey = lgfx::swap565(170, 170, 170);
      for (int y = 0; y < HINT_H; ++y) {
        for (int x = 0; x < room;) {
          int end = x;
          while (end < room && text.readPixelValue(end, y)) ++end;
          if (end > x) writeFillRectPreclipped(left + x, y1 + y, end - x, 1, grey);
          x = end + 1;
        }
      }
    }
  }
  useWholeGlass(false);
  endWrite();
}
