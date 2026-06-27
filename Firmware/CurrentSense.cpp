// =============================================================================
// CurrentSense.cpp
// =============================================================================
#include "CurrentSense.h"

void CurrentSense::begin() {
  pinMode(PIN_SEL_0, OUTPUT);
  pinMode(PIN_SEL_1, OUTPUT);
  // SEL_2 is hardwired to GND on the PCB, restricting the 74HC4051 to its
  // first 4 inputs (Y0-Y3) - exactly matching our 4 current-sense channels.
  pinMode(PIN_CURRENT_SENSE, INPUT);
  analogReadResolution(ADC_RESOLUTION_BITS);

  selectMuxChannel(0);
  _activeChannel    = 0;
  _muxSwitchedAtUs  = micros();
  _waitingForSettle = true;
  _lastStepMs       = millis();
}

void CurrentSense::selectMuxChannel(uint8_t channel) const {
  // 74HC4051: Y0..Y3 selected by (SEL_1:SEL_0) = (00,01,10,11), SEL_2=0 (GND)
  digitalWrite(PIN_SEL_0, (channel & 0x01) ? HIGH : LOW);
  digitalWrite(PIN_SEL_1, (channel & 0x02) ? HIGH : LOW);
}

float CurrentSense::sampleCurrent() const {
  uint32_t acc = 0;
  for (uint8_t i = 0; i < ADC_OVERSAMPLE_COUNT; i++) {
    acc += analogRead(PIN_CURRENT_SENSE);
  }
  float counts = static_cast<float>(acc) / ADC_OVERSAMPLE_COUNT;
  float vAdc = (counts / ADC_MAX_COUNTS) * ADC_VREF_VOLTS;
  float amps = vAdc / CURRENT_SENSE_VOLTS_PER_AMP;
  return (amps < 0.0f) ? 0.0f : amps; // clamp tiny negative noise to 0
}

void CurrentSense::update() {
  uint32_t nowMs = millis();

  if (_waitingForSettle) {
    // Non-blocking wait for mux/amplifier settle time after channel switch.
    if (micros() - _muxSwitchedAtUs < MUX_SETTLE_US) return;
    _waitingForSettle = false;
    // Fall through to sample immediately once settled.
  } else {
    // Pace channel-to-channel steps so total sweep rate is predictable and
    // we don't hammer the ADC needlessly fast.
    if (nowMs - _lastStepMs < CURRENT_SENSE_PERIOD_MS) return;
  }

  _lastStepMs = nowMs;
  _currentA[_activeChannel] = sampleCurrent();

  // Advance to next channel.
  uint8_t next = (_activeChannel + 1) % NUM_CHANNELS;
  if (next == 0) {
    _sweepsCompleted++;
  }
  _activeChannel    = next;
  selectMuxChannel(_activeChannel);
  _muxSwitchedAtUs  = micros();
  _waitingForSettle = true;
}
