// SPDX-License-Identifier: MIT
// One real button turned into taps, double taps and holds, and the virtual
// buttons those drive. Plain C++ with the time passed in, so it runs anywhere.
#pragma once

#include <stdint.h>

enum class StickAction : uint8_t { None, A, B, Power, HoldA, HoldB };

class StickGestures {
public:
  static constexpr uint32_t DEBOUNCE_MS = 30;
  static constexpr uint32_t HOLD_MS = 600;
  static constexpr uint32_t DOUBLE_TAP_MS = 300;

  // Safe to call on every loop: an unchanged mapping does nothing.
  void map(StickAction tap, StickAction doubleTap, StickAction hold) {
    if (tap == _tap && doubleTap == _doubleTap && hold == _hold) return;
    _tap = tap;
    _doubleTap = doubleTap;
    _hold = hold;
    _tapWaiting = _second = _holdDue = false;
    _ignore = _down || _raw;
  }

  // Call once per loop. Returns the action that fires now, if any.
  StickAction update(uint32_t now, bool pressed) {
    if (!_started) {
      _started = true;
      _raw = _down = _ignore = pressed;
      _edge = _last = now;
      return StickAction::None;
    }
    if (pressed != _raw) {
      _raw = pressed;
      _edge = now;
    }
    // A loop slower than the bounce cannot see it, so it need not wait.
    const bool settled = now - _edge >= DEBOUNCE_MS || now - _last > DEBOUNCE_MS;
    _last = now;

    if (settled && _raw != _down) {
      _down = _raw;
      return _down ? onPress() : onRelease();
    }
    if (_down) return whileDown(now);
    if (_raw) return StickAction::None;
    if (settled) _ignore = false;
    if (_tapWaiting && now - _releasedAt > DOUBLE_TAP_MS) {
      _tapWaiting = false;
      return _tap;
    }
    return StickAction::None;
  }

private:
  StickAction onPress() {
    _pressedAt = _edge;
    _held = false;
    const bool waiting = _tapWaiting;
    _tapWaiting = false;
    _second = waiting && _edge - _releasedAt <= DOUBLE_TAP_MS;
    return waiting && !_second ? _tap : StickAction::None;
  }

  StickAction onRelease() {
    if (_ignore) {
      _ignore = false;
      return StickAction::None;
    }
    if (_held) return dueHold();
    if (_second) {
      _second = false;
      return _doubleTap;
    }
    if (_doubleTap == StickAction::None) return _tap;
    _tapWaiting = true;
    _releasedAt = _edge;
    return StickAction::None;
  }

  StickAction whileDown(uint32_t now) {
    if (_held) return dueHold();
    if (_ignore || _hold == StickAction::None || now - _pressedAt < HOLD_MS) return StickAction::None;
    _held = true;
    // Tap, then hold: the first tap was real, so it goes first and the hold follows.
    if (_second && _tap != StickAction::None) {
      _second = false;
      _holdDue = true;
      return _tap;
    }
    return _hold;
  }

  StickAction dueHold() {
    if (!_holdDue) return StickAction::None;
    _holdDue = false;
    return _hold;
  }

  StickAction _tap = StickAction::B;
  StickAction _doubleTap = StickAction::Power;
  StickAction _hold = StickAction::A;
  uint32_t _edge = 0, _last = 0, _pressedAt = 0, _releasedAt = 0;
  bool _started = false;
  bool _raw = false, _down = false;
  bool _ignore = false;     // this press does not count
  bool _held = false;       // the hold of this press has fired
  bool _tapWaiting = false; // one tap done, may become a double tap
  bool _second = false;     // this press is the second of a double tap
  bool _holdDue = false;
};

// A button with the methods of M5Unified's Button_Class. A click is pressed for
// one update() and released on the next; a hold is the same, but looks 10 s old.
class StickButton {
public:
  enum button_state_t { state_nochange, state_clicked, state_hold, state_decide_click_count };
  enum class Press : uint8_t { None, Click, Hold };

  static constexpr uint32_t LONG_AGO_MS = 10000;

  void update(uint32_t now, Press press) {
    if (_state == state_decide_click_count) _clicks = 0;
    _state = state_nochange;
    _now = now;
    _old = _press;
    if (_press) {
      _queued = press;
      _press = 0;
      _heldFor = _old == 2 ? LONG_AGO_MS : 0;
      _changed = now;
      if (_old == 1) {
        _state = state_clicked;
        ++_clicks;
      }
      return;
    }
    if (press == Press::None) press = _queued;
    _queued = Press::None;
    if (press == Press::Click) {
      _press = 1;
      _changed = now;
    } else if (press == Press::Hold) {
      _press = 2;
      _changed = now - LONG_AGO_MS;
      _state = state_hold;
      _clicks = 0;
    } else if (_clicks && now - _changed > _holdThresh) {
      _state = state_decide_click_count;
    }
  }

  bool isPressed() const { return _press; }
  bool isReleased() const { return !_press; }
  bool isHolding() const { return _press == 2; }
  bool wasPressed() const { return !_old && _press; }
  bool wasReleased() const { return _old && !_press; }
  bool wasChangePressed() const { return !_old != !_press; }
  bool wasClicked() const { return _state == state_clicked; }
  bool wasHold() const { return _state == state_hold; }
  bool wasReleasedAfterHold() const { return _old == 2 && !_press; }
  bool wasReleaseFor(uint32_t ms) const { return wasReleased() && _heldFor >= ms; }
  bool wasReleasefor(uint32_t ms) const { return wasReleaseFor(ms); }
  bool pressedFor(uint32_t ms) const { return _press && _now - _changed >= ms; }
  bool releasedFor(uint32_t ms) const { return !_press && _now - _changed >= ms; }

  bool wasDecideClickCount() const { return _state == state_decide_click_count; }
  bool wasDeciedClickCount() const { return wasDecideClickCount(); }
  bool wasSingleClicked() const { return wasDecideClickCount() && _clicks == 1; }
  bool wasDoubleClicked() const { return wasDecideClickCount() && _clicks == 2; }
  uint8_t getClickCount() const { return _clicks; }

  button_state_t getState() const { return _state; }
  uint32_t lastChange() const { return _changed; }
  uint32_t getUpdateMsec() const { return _now; }
  uint32_t getDebounceThresh() const { return StickGestures::DEBOUNCE_MS; }
  uint32_t getHoldThresh() const { return _holdThresh; }
  void setDebounceThresh(uint32_t) {}
  void setHoldThresh(uint32_t ms) { _holdThresh = ms; }

private:
  uint32_t _now = 0, _changed = 0, _heldFor = 0, _holdThresh = 500;
  button_state_t _state = state_nochange;
  Press _queued = Press::None;
  uint8_t _press = 0, _old = 0; // 0 up, 1 down, 2 held
  uint8_t _clicks = 0;
};

// The one real button driving all three virtual ones.
struct StickButtons {
  StickGestures gestures;
  StickButton a, b, power;

  void update(uint32_t now, bool pressed) {
    using Press = StickButton::Press;
    const StickAction action = gestures.update(now, pressed);
    auto press = [action](StickAction click, StickAction hold) {
      if (action == StickAction::None) return Press::None;
      return action == click ? Press::Click : action == hold ? Press::Hold : Press::None;
    };
    a.update(now, press(StickAction::A, StickAction::HoldA));
    b.update(now, press(StickAction::B, StickAction::HoldB));
    power.update(now, press(StickAction::Power, StickAction::None));
  }
};
