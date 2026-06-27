#pragma once
// =============================================================================
// VoltageSense.h - Input 1 / Input 2 voltage & presence detection
// =============================================================================
#include <Arduino.h>
#include "config.h"

enum class InputState : uint8_t {
  ABSENT = 0,     // no/near-zero voltage detected
  LOW_VOLTAGE,    // present but below nominal
  NOMINAL,        // present, within normal 12V range
  OVER_VOLTAGE,   // present but above nominal
};

struct InputReading {
  float       volts;
  InputState  state;
};

class VoltageSense {
public:
  void begin();

  // Call frequently from loop(); internally rate-limited to
  // INPUT_SENSE_PERIOD_MS so it's safe to call every iteration.
  void update();

  InputReading input1() const { return _in1; }
  InputReading input2() const { return _in2; }

  // True if at least one input is present (i.e. board has power source).
  bool anyInputPresent() const {
    return _in1.state != InputState::ABSENT || _in2.state != InputState::ABSENT;
  }

private:
  float readVoltage(uint8_t pin) const;
  static InputState classify(float volts);

  InputReading _in1 { 0.0f, InputState::ABSENT };
  InputReading _in2 { 0.0f, InputState::ABSENT };
  uint32_t     _lastSampleMs = 0;
};
