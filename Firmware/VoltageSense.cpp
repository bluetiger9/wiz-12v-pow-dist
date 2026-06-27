// =============================================================================
// VoltageSense.cpp
// =============================================================================
#include "VoltageSense.h"

void VoltageSense::begin() {
  pinMode(PIN_VSENSE_1, INPUT);
  pinMode(PIN_VSENSE_2, INPUT);
  analogReadResolution(ADC_RESOLUTION_BITS);
  // Prime initial readings so callers don't see a false ABSENT at boot
  // before the first update() cycle.
  _in1.volts = readVoltage(PIN_VSENSE_1);
  _in1.state = classify(_in1.volts);
  _in2.volts = readVoltage(PIN_VSENSE_2);
  _in2.state = classify(_in2.volts);
  _lastSampleMs = millis();
}

float VoltageSense::readVoltage(uint8_t pin) const {
  uint32_t acc = 0;
  for (uint8_t i = 0; i < ADC_OVERSAMPLE_COUNT; i++) {
    acc += analogRead(pin);
  }
  float counts = static_cast<float>(acc) / ADC_OVERSAMPLE_COUNT;
  float vAdc = (counts / ADC_MAX_COUNTS) * ADC_VREF_VOLTS;
  return vAdc * VOLTAGE_DIVIDER_RATIO;
}

InputState VoltageSense::classify(float volts) {
  if (volts < INPUT_PRESENT_THRESHOLD_V)  return InputState::ABSENT;
  if (volts < INPUT_NOMINAL_LOW_V)        return InputState::LOW_VOLTAGE;
  if (volts > INPUT_NOMINAL_HIGH_V)       return InputState::OVER_VOLTAGE;
  return InputState::NOMINAL;
}

void VoltageSense::update() {
  uint32_t now = millis();
  if (now - _lastSampleMs < INPUT_SENSE_PERIOD_MS) return;
  _lastSampleMs = now;

  _in1.volts = readVoltage(PIN_VSENSE_1);
  _in1.state = classify(_in1.volts);

  _in2.volts = readVoltage(PIN_VSENSE_2);
  _in2.state = classify(_in2.volts);
}
