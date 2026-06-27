#pragma once
// =============================================================================
// StatusIndicator.h - Drives STATUS_1 / STATUS_2 general-purpose status LEDs.
//
// Encoding (simple 2-LED scheme, prioritized so the most actionable problem
// is always visible):
//
//   STATUS_1 (network/MQTT health):
//     OFF          - link down (no ethernet)
//     SLOW BLINK   - link up, MQTT not connected (or TLS handshake retrying)
//     SOLID ON     - link up, MQTT connected
//
//   STATUS_2 (power/fault health):
//     OFF          - all channels nominal, no faults
//     FAST BLINK   - at least one channel TRIPPED (soft breaker fault)
//     SOLID ON     - an input voltage condition is abnormal (absent/low/over)
//                    on whichever input is supposed to be primary, i.e. board
//                    is running in a degraded power state
//
// If both a breaker trip AND an input fault are active, STATUS_2 fast-blinks
// (breaker faults are more actionable / require button or MQTT clear).
// =============================================================================
#include <Arduino.h>
#include "config.h"

class StatusIndicator {
public:
  void begin();

  void setNetworkLinkUp(bool up)       { _linkUp = up; }
  void setMqttConnected(bool connected) { _mqttConnected = connected; }
  void setAnyBreakerTripped(bool tripped) { _anyTripped = tripped; }
  void setInputFault(bool fault)       { _inputFault = fault; }

  // Drives the actual LED outputs based on blink timing; call every loop().
  void update();

private:
  bool _linkUp = false;
  bool _mqttConnected = false;
  bool _anyTripped = false;
  bool _inputFault = false;

  uint32_t _blink1PhaseMs = 0;
  bool     _blink1On = false;
  uint32_t _blink2PhaseMs = 0;
  bool     _blink2On = false;

  // Advances a free-running square-wave blink generator; returns current
  // on/off state. periodMs is the full on+off cycle length.
  static bool blinkState(uint32_t periodMs, uint32_t &phaseMs, bool &onState);
};
