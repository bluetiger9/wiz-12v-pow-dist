// =============================================================================
// UserInterface.cpp
// =============================================================================
#include "UserInterface.h"

void UserInterface::begin() {
  pinMode(_btn1.pin, INPUT_PULLUP);
  pinMode(_btn2.pin, INPUT_PULLUP);
  _selected = 0;
}

void UserInterface::pollButton(ButtonState &b) {
  bool raw = (digitalRead(b.pin) == LOW); // active low
  uint32_t now = millis();

  if (raw != b.rawLevel) {
    b.rawLevel = raw;
    b.lastChangeMs = now;
  }

  if ((now - b.lastChangeMs) >= BUTTON_DEBOUNCE_MS && b.stableLevel != b.rawLevel) {
    b.stableLevel = b.rawLevel;
    if (b.stableLevel) {
      // Just pressed.
      b.pressedAtMs = now;
      b.longPressFired = false;
    }
  }
}

bool UserInterface::wasLongPressed(ButtonState &b) {
  if (!b.stableLevel) return false; // not currently pressed
  if (b.longPressFired) return false;
  if (millis() - b.pressedAtMs >= BUTTON_LONGPRESS_MS) {
    b.longPressFired = true;
    return true;
  }
  return false;
}

bool UserInterface::wasShortPressed(ButtonState &b) {
  // Detect release-edge; only counts as "short" if long-press didn't already fire.
  bool released = b.prevStableLevel && !b.stableLevel;
  b.prevStableLevel = b.stableLevel;

  if (released && !b.longPressFired) {
    return true;
  }
  if (released) {
    b.longPressFired = false; // clear for next press
  }
  return false;
}

UiEvent UserInterface::update() {
  pollButton(_btn1);
  pollButton(_btn2);

  // Long-press checks first (fire while still held).
  if (wasLongPressed(_btn1)) {
    return UiEvent::RESET_ALL;
  }
  if (wasLongPressed(_btn2)) {
    return UiEvent::RESET_SELECTED_OR_ALL;
  }

  // Short-press (release-edge) checks.
  if (wasShortPressed(_btn1)) {
    selectNext();
    return UiEvent::SELECT_NEXT;
  }
  if (wasShortPressed(_btn2)) {
    return UiEvent::TOGGLE_SELECTED;
  }

  return UiEvent::NONE;
}
