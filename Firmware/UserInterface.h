#pragma once
// =============================================================================
// UserInterface.h - Buttons (BTN_1/BTN_2) + general status LEDs (STATUS_1/2)
//
// UI scheme (2 buttons, 2 status LEDs, channels also have their own LEDs):
//   - BTN_1 short press: cycle the "selected channel" (1->2->3->4->1...).
//     The selected channel is indicated by blinking that channel's LED
//     (CH LED stays solid if on+selected blinks briefly, handled by caller).
//   - BTN_2 short press: toggle the currently selected channel on/off.
//   - BTN_2 long press : if the selected channel is TRIPPED, reset it.
//                         if not tripped, reset ALL tripped channels (handy
//                         when nothing is selected/visible faulted state).
//   - BTN_1 long press : reset ALL tripped channels regardless of selection.
//
// STATUS_1 / STATUS_2 are driven by StatusIndicator (see StatusIndicator.h),
// not directly by this module - UserInterface only owns input handling and
// exposes the "selected channel" + events for main.ino to act on.
// =============================================================================
#include <Arduino.h>
#include "config.h"

enum class UiEvent : uint8_t {
  NONE = 0,
  SELECT_NEXT,        // BTN_1 short press
  TOGGLE_SELECTED,     // BTN_2 short press
  RESET_SELECTED_OR_ALL, // BTN_2 long press
  RESET_ALL,           // BTN_1 long press
};

class UserInterface {
public:
  void begin();

  // Polls buttons, returns at most one event per call (debounced/edge
  // detected internally). Call every loop() iteration.
  UiEvent update();

  uint8_t selectedChannel() const { return _selected; } // 0-based index
  void selectNext() { _selected = (_selected + 1) % NUM_CHANNELS; }

private:
  struct ButtonState {
    uint8_t  pin;
    bool     stableLevel;     // debounced level, true = pressed
    bool     rawLevel;        // last raw read
    uint32_t lastChangeMs;
    uint32_t pressedAtMs;
    bool     longPressFired;
    bool     prevStableLevel; // stable level as of the previous update() call
  };

  void pollButton(ButtonState &b);
  bool wasShortPressed(ButtonState &b);   // true once, on release before long-press threshold
  bool wasLongPressed(ButtonState &b);    // true once, when held past threshold

  ButtonState _btn1 { PIN_BTN_1, false, false, 0, 0, false, false };
  ButtonState _btn2 { PIN_BTN_2, false, false, 0, 0, false, false };
  uint8_t     _selected = 0;
};
