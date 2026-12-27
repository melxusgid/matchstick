# Matchstick

Run M5StickC Plus2 apps on a cheap one-button ESP32 board.

Matchstick is an Arduino library that takes the place of `M5StickCPlus2.h`. Rebuild a sketch with it,
and calls meant for the M5Stick's screen and three buttons go to your board's screen and single button.

| Menu | Headlines |
|:---:|:---:|
| ![News menu](docs/menu.png) | ![A headline](docs/news.png) |

*[M5CyberNews World](https://github.com/LeandroSummo/M5CyberNews-World) by LeandroSummo, made for the
M5StickC Plus2, captured on a Waveshare ESP32-C6-LCD-1.47. The port is in
[examples/M5CyberNewsWorld](examples/M5CyberNewsWorld).*

**Early version.** One board and one real app so far. Expect to add things for other apps.

## What it does

- **Screen:** the sketch gets the 240x135 screen it expects, centred and unscaled on the 320x172 panel.
  The two screens have nearly the same pixel density, so apps look about the same size.
- **Buttons:** tap, double tap and hold on one button stand in for A, B and power. A line under the app
  says what they do, and a sketch can change them for each screen.
- **Missing parts:** the buzzer, battery, motion sensor and clock chip have harmless stand-ins, so code
  that uses them still builds. Sound does nothing, the battery reads 100% and the board always seems to lie flat.

It works on source code. **Ready-made M5Stick `.bin` files will not run**, because the chips are different.

## Supported boards

| Board | Status |
|---|---|
| Waveshare ESP32-C6-LCD-1.47 (no touch) | Works |

Pins are in `src/M5StickCPlus2.h`, and the panel's size and offsets in `src/StickPanel.h`. Other boards
need those changed; there is no board menu yet.

## Install

You need the [ESP32 Arduino core](https://github.com/espressif/arduino-esp32) and the M5GFX library.
Tested with core 4.0.0 and M5GFX 0.3.2.

1. Download this repository as a ZIP. In the Arduino IDE, choose **Sketch > Include Library > Add .ZIP Library**.
2. Install **M5GFX** from the Library Manager. The news example also needs **WiFiManager**.
3. Remove the real M5StickCPlus2 library if you have it, or the IDE may pick that one.
4. Choose the board **ESP32C6 Dev Module**, with **USB CDC On Boot: Enabled** and **Partition Scheme: Huge APP**.
5. Open **File > Examples > Matchstick > Hello** and upload it.

## Port a sketch

A simple sketch may only need a button mapping, set whenever the screen changes:

```cpp
#include <M5StickCPlus2.h>

StickCP2.oneButton(StickAction::B,      // tap
                   StickAction::None,   // double tap
                   StickAction::A,      // hold
                   "Tap: next   Hold: select");
```

The actions are `None`, `A`, `B`, `Power`, `HoldA` and `HoldB`. The last two act like a long press, so
`BtnA.pressedFor(2000)` is true at once. Without this call, tap is B, double tap is power and hold is A.
With no double tap set, a tap acts the moment you let go.

To let people hold the board the other way up, call `StickCP2.setFlipped(true)` and draw the screen
again. The sketch's own `setRotation()` keeps working as before.

Then check for:

- **Memory.** The Plus2 has 2 MB of extra memory and this board has none. Read big downloads in pieces.
- **On-screen hints** that name buttons A and B.
- **Pins.** GPIO 4 keeps a Plus2 switched on, but selects the SD card here. Remove code that sets it low.
- **Long waits.** The button is only read in `update()`, so taps during a long download are missed.

## Limits

- No sound, microphone, motion, infrared or Bluetooth Classic: the board does not have them.
- `Display` is an `LGFX_Device`, so functions that take an `M5GFX&` need a small edit.
- `Power.powerOff()` is deep sleep. Press RESET or replug the board to wake it. This has not been tested yet.
- An SD card in the slot sometimes stops responding until it is taken out and put back. The cause is not known.

## Similar projects

- [M5Unified](https://github.com/m5stack/M5Unified) is M5Stack's own library for its own boards.
- [ESP32-Chimera-Core](https://github.com/tobozo/ESP32-Chimera-Core) does a similar job for the older
  `M5Stack.h` on several other boards.

## Tests

`test/run.sh` checks the button logic on a computer, with no board needed.
`examples/M5CyberNewsWorld/test/run.sh` checks the news reader.

## License

MIT, see [LICENSE](LICENSE). The news example is MIT and copyright its original author, see
[its license](examples/M5CyberNewsWorld/LICENSE). M5GFX is a separate library with its own license.
Not affiliated with M5Stack or Waveshare.
