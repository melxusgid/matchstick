// SPDX-License-Identifier: MIT
// Counts presses of A and B. The border should show whole on all four sides.
#include <M5StickCPlus2.h>

static int a = 0, b = 0;

static void draw() {
  auto &lcd = StickCP2.Display;
  lcd.startWrite();
  lcd.fillScreen(BLACK);
  lcd.drawRect(0, 0, lcd.width(), lcd.height(), RED);
  lcd.setTextSize(3);
  lcd.setTextColor(WHITE);
  lcd.setCursor(20, 30);
  lcd.printf("A %d", a);
  lcd.setCursor(20, 75);
  lcd.printf("B %d", b);
  lcd.endWrite();
}

void setup() {
  auto cfg = StickCP2.config();
  StickCP2.begin(cfg);
  StickCP2.Display.setRotation(1);
  StickCP2.oneButton(StickAction::B, StickAction::Power, StickAction::A, "tap: B   2x: turn   hold: A");
  draw();
}

void loop() {
  StickCP2.update();
  if (StickCP2.BtnA.wasPressed()) {
    ++a;
    draw();
  }
  if (StickCP2.BtnB.wasPressed()) {
    ++b;
    draw();
  }
  if (StickCP2.BtnPWR.wasPressed()) {
    StickCP2.Display.setRotation((StickCP2.Display.getRotation() + 1) % 4);
    StickCP2.Display.fillScreen(BLACK);
    draw();
  }
  delay(5);
}
