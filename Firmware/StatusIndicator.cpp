// =============================================================================
// StatusIndicator.cpp
// =============================================================================
#include "StatusIndicator.h"

void StatusIndicator::begin() {
  pinMode(PIN_STATUS_1, OUTPUT);
  pinMode(PIN_STATUS_2, OUTPUT);
  digitalWrite(PIN_STATUS_1, LOW);
  digitalWrite(PIN_STATUS_2, LOW);
}

bool StatusIndicator::blinkState(uint32_t periodMs, uint32_t &phaseMs, bool &onState) {
  uint32_t now = millis();
  uint32_t halfPeriod = periodMs / 2;
  if (now - phaseMs >= halfPeriod) {
    phaseMs = now;
    onState = !onState;
  }
  return onState;
}

void StatusIndicator::update() {
  // --- STATUS_1: network / MQTT health ---
  bool status1;
  if (!_linkUp) {
    status1 = false;
  } else if (!_mqttConnected) {
    status1 = blinkState(STATUS_BLINK_SLOW_MS, _blink1PhaseMs, _blink1On);
  } else {
    status1 = true;
  }
  digitalWrite(PIN_STATUS_1, status1 ? HIGH : LOW);

  // --- STATUS_2: power / fault health ---
  bool status2;
  if (_anyTripped) {
    status2 = blinkState(STATUS_BLINK_FAST_MS, _blink2PhaseMs, _blink2On);
  } else if (_inputFault) {
    status2 = true;
  } else {
    status2 = false;
  }
  digitalWrite(PIN_STATUS_2, status2 ? HIGH : LOW);
}
