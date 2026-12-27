// SPDX-License-Identifier: MIT
#include "StickGestures.h"

#include <stdio.h>
#include <string>

using A = StickAction;

static int failures = 0;
static int checks = 0;

#define CHECK(ok)                                          \
  do {                                                     \
    ++checks;                                              \
    if (!(ok)) {                                           \
      ++failures;                                          \
      printf("line %d: failed: %s\n", __LINE__, #ok);      \
    }                                                      \
  } while (0)

// Steps the time and writes down what fires, as "B@130 ".
struct Bench {
  StickButtons s;
  uint32_t start, t = 0, step;
  bool down = false;
  std::string log;

  explicit Bench(uint32_t start = 1000, uint32_t step = 5, bool down = false) : start(start), step(step), down(down) { tick(0); }

  void tick(uint32_t ms) {
    t += ms;
    s.update(start + t, down);
    note(s.a, "A");
    note(s.b, "B");
    note(s.power, "P");
  }
  void note(const StickButton &b, const char *name) {
    if (b.wasPressed()) log += std::string(b.isHolding() ? "Hold" : "") + name + "@" + std::to_string(t) + " ";
  }
  Bench &run(bool pressed, uint32_t ms) {
    down = pressed;
    for (uint32_t end = t + ms; t < end;) tick(step);
    return *this;
  }
  Bench &press(uint32_t ms) { return run(true, ms); }
  Bench &release(uint32_t ms) { return run(false, ms); }
  bool fired(const char *expected) {
    if (log == expected) return true;
    printf("  got \"%s\", expected \"%s\"\n", log.c_str(), expected);
    return false;
  }
};

static void taps() {
  Bench b;
  b.release(100).press(100).release(1000);
  CHECK(b.fired("B@510 ")); // the first look past release (205) + 300

  Bench quick;
  quick.s.gestures.map(A::B, A::None, A::A);
  quick.release(100).press(100).release(1000);
  CHECK(quick.fired("B@235 ")); // at release, once it has settled

  Bench dbl;
  dbl.release(100).press(80).release(120).press(80).release(1000);
  CHECK(dbl.fired("P@415 "));

  Bench edge; // the second press starts exactly 300 ms after the release
  edge.release(100).press(80).release(300).press(80).release(1000);
  CHECK(edge.fired("P@595 "));

  Bench late;
  late.release(100).press(80).release(310).press(80).release(1000);
  CHECK(late.fired("B@490 B@880 "));

  Bench three;
  three.release(100).press(80).release(100).press(80).release(100).press(80).release(1000);
  CHECK(three.fired("P@395 B@850 "));
}

static void holds() {
  Bench b;
  b.release(100).press(600);
  CHECK(b.fired(""));
  b.press(5);
  CHECK(b.fired("A@705 ")); // 600 after the press was first seen at 105
  b.press(3000).release(1000);
  CHECK(b.fired("A@705 "));

  Bench none; // without a hold action a long press is a slow tap
  none.s.gestures.map(A::A, A::None, A::None);
  none.release(100).press(2000).release(100);
  CHECK(none.fired("A@2135 "));

  Bench both; // tap, then hold: both, in that order
  both.release(100).press(80).release(100).press(1000).release(1000);
  CHECK(both.fired("B@885 A@890 "));

  Bench same; // the same button twice in a row still gets two separate presses
  same.s.gestures.map(A::A, A::Power, A::HoldA);
  same.release(100).press(80).release(100).press(1000).release(1000);
  CHECK(same.fired("A@885 HoldA@895 "));
}

static void clickLifetime() {
  Bench b;
  b.s.gestures.map(A::A, A::None, A::None);
  b.release(100).press(100);
  b.down = false;
  while (!b.s.a.wasPressed()) b.tick(5);
  const StickButton &a = b.s.a;
  CHECK(a.isPressed() && !a.wasReleased() && !a.wasClicked() && !a.isHolding() && !a.pressedFor(1));
  CHECK(!b.s.b.isPressed() && !b.s.power.isPressed());
  b.tick(5);
  CHECK(!a.isPressed() && !a.wasPressed() && a.wasReleased() && a.wasClicked() && a.wasChangePressed());
  CHECK(!a.wasReleaseFor(500) && !a.wasReleasedAfterHold());
  b.tick(5);
  CHECK(!a.wasReleased() && !a.wasClicked() && !a.wasChangePressed());
  CHECK(a.releasedFor(5) && !a.releasedFor(6));
  int decided = 0;
  for (int i = 0; i < 200; ++i) {
    b.tick(5);
    decided += a.wasSingleClicked();
  }
  CHECK(decided == 1 && a.getClickCount() == 0);
}

static void holdLifetime() {
  Bench b;
  b.s.gestures.map(A::B, A::None, A::HoldA);
  b.release(100);
  b.down = true;
  while (!b.s.a.wasPressed() && b.t < 5000) b.tick(5);
  const StickButton &a = b.s.a;
  CHECK(b.t == 705);
  CHECK(a.isPressed() && a.isHolding() && a.wasHold());
  CHECK(a.pressedFor(2000) && a.pressedFor(10000) && !a.pressedFor(10001));
  b.tick(5); // the finger is still down
  CHECK(!a.isPressed() && a.wasReleased() && !a.wasClicked() && !a.wasHold());
  CHECK(a.wasReleaseFor(2000) && a.wasReleasedAfterHold() && !a.pressedFor(0));
  b.press(500).release(1000);
  CHECK(b.fired("HoldA@705 "));

  Bench other;
  other.s.gestures.map(A::A, A::None, A::HoldB);
  other.release(100).press(1000).release(500);
  CHECK(other.fired("HoldB@705 "));
}

static void bounce() {
  Bench b(1000, 1);
  b.s.gestures.map(A::B, A::Power, A::A);
  b.release(100);
  for (int i = 0; i < 6; ++i) b.press(3).release(2);
  b.press(100);
  for (int i = 0; i < 6; ++i) b.release(3).press(2);
  b.release(1000);
  CHECK(b.fired("B@562 ")); // one tap; the last release was at 261

  Bench glitch(1000, 1);
  glitch.release(100).press(20).release(1000);
  CHECK(glitch.fired(""));

  Bench dip(1000, 1); // a short dropout does not restart a hold
  dip.release(100).press(300).release(10).press(1000).release(1000);
  CHECK(dip.fired("A@701 "));

  Bench wait(1000, 1); // a glitch while waiting does not make a double tap
  wait.release(100).press(80).release(290).press(15).release(1000);
  CHECK(wait.fired("B@486 "));
}

static void boot() {
  Bench b(0, 5, true);
  b.press(3000).release(1000);
  CHECK(b.fired(""));
  b.press(100).release(1000);
  CHECK(b.fired("B@4410 "));
}

static void remap() {
  Bench b; // released after the change
  b.release(100).press(200);
  b.s.gestures.map(A::A, A::None, A::HoldB);
  b.press(100).release(1000);
  CHECK(b.fired(""));
  b.press(100).release(100);
  CHECK(b.fired("A@1535 "));

  Bench held; // still down when the hold time passes
  held.release(100).press(200);
  held.s.gestures.map(A::A, A::None, A::HoldB);
  held.press(2000).release(1000);
  CHECK(held.fired(""));

  Bench after; // changed in answer to the hold itself
  after.release(100).press(620);
  after.s.gestures.map(A::A, A::None, A::HoldB);
  after.press(2000).release(1000);
  CHECK(after.fired("A@705 "));

  Bench early; // changed before the press has settled
  early.release(100).press(10);
  early.s.gestures.map(A::A, A::None, A::HoldB);
  early.press(1000).release(1000);
  CHECK(early.fired(""));

  Bench waiting; // changed while a tap waits for its second
  waiting.release(100).press(80).release(100);
  waiting.s.gestures.map(A::A, A::None, A::HoldB);
  waiting.release(1000).press(80).release(100);
  CHECK(waiting.fired("A@1395 "));

  Bench same; // setting the same mapping on every loop changes nothing
  same.release(100);
  for (int i = 0; i < 400; ++i) {
    same.s.gestures.map(A::B, A::Power, A::A);
    same.run(i < 20, 5);
  }
  CHECK(same.fired("B@510 "));
}

static void wraparound() {
  for (uint32_t before = 0; before <= 1500; before += 5) {
    Bench b(0u - before);
    b.s.gestures.map(A::B, A::Power, A::HoldA);
    b.release(100).press(100).release(400).press(80).release(80).press(80).release(200).press(700).release(100);
    if (!b.fired("B@510 P@875 HoldA@1645 ")) {
      CHECK(!"wraparound");
      return;
    }
  }
  CHECK(true);

  Bench b(0u - 705); // the hold lands on millis() == 0
  b.s.gestures.map(A::B, A::None, A::HoldA);
  b.release(100).press(605);
  CHECK(b.s.a.wasPressed() && b.s.a.pressedFor(2000));
}

static void slowLoop() {
  Bench b(1000, 200);
  b.release(200).press(200).release(1000);
  CHECK(b.fired("B@1000 "));

  Bench dbl(1000, 100);
  dbl.release(200).press(100).release(100).press(100).release(1000);
  CHECK(dbl.fired("P@600 "));

  Bench two(1000, 400); // too far apart, and the tap is noticed late
  two.release(400).press(400).release(400).press(400).release(1600);
  CHECK(two.fired("B@1600 B@2400 "));
}

int main() {
  taps();
  holds();
  clickLifetime();
  holdLifetime();
  bounce();
  boot();
  remap();
  wraparound();
  slowLoop();
  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
