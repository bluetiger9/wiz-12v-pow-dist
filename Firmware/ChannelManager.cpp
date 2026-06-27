// =============================================================================
// ChannelManager.cpp
// =============================================================================
#include "ChannelManager.h"

void ChannelManager::begin(const PersistedConfig &cfg, CurrentSense *currentSense) {
  _currentSense = currentSense;

  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    pinMode(PIN_CH_EN[i],  OUTPUT);
    pinMode(PIN_CH_LED[i], OUTPUT);
    digitalWrite(PIN_CH_EN[i],  LOW);
    digitalWrite(PIN_CH_LED[i], LOW);

    _currentLimitA[i] = constrain(cfg.channels[i].currentLimitA,
                                   CURRENT_LIMIT_ABS_MIN_A, CURRENT_LIMIT_ABS_MAX_A);
    _defaultOn[i]     = cfg.channels[i].defaultOn;
    _outputEnabled[i] = false;
    _state[i]         = ChannelState::OFF;
    _commandedOn[i]   = _defaultOn[i];
  }

  // Kick off the sequenced startup: channels that should be on by default
  // are queued in order CH1..CH4, each staggered by STARTUP_SEQUENCE_DELAY_MS.
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    if (_commandedOn[i]) {
      enterState(i, ChannelState::STARTUP_PENDING);
    }
  }
  _startupIndex   = -1; // serviceStartupSequencer() will pick the first pending channel
  _startupStepAtMs = millis();
  _startupComplete = false;
}

void ChannelManager::enterState(uint8_t ch, ChannelState newState) {
  _state[ch] = newState;
  _stateEnteredAtMs[ch] = millis();

  switch (newState) {
    case ChannelState::OFF:
      setOutput(ch, false);
      _ocConditionSinceMs[ch] = 0;
      break;
    case ChannelState::STARTUP_PENDING:
      setOutput(ch, false);
      break;
    case ChannelState::STARTUP_SETTLE:
      setOutput(ch, true);
      _ocConditionSinceMs[ch] = 0;
      break;
    case ChannelState::ON:
      setOutput(ch, true);
      break;
    case ChannelState::TRIPPED:
      setOutput(ch, false);
      _commandedOn[ch] = false; // require explicit reset, don't auto-retry
      break;
  }
  notifyChange(ch);
}

void ChannelManager::setOutput(uint8_t ch, bool enabled) {
  _outputEnabled[ch] = enabled;
  digitalWrite(PIN_CH_EN[ch],  enabled ? HIGH : LOW);
  digitalWrite(PIN_CH_LED[ch], enabled ? HIGH : LOW);
}

void ChannelManager::notifyChange(uint8_t ch) {
  if (_onChange) {
    _onChange(ch, status(ch));
  }
}

// ---------------------------------------------------------------------------
// Startup sequencer: releases one STARTUP_PENDING channel at a time, spaced
// by STARTUP_SEQUENCE_DELAY_MS, so multiple "on by default" channels don't
// all inrush simultaneously at power-up.
// ---------------------------------------------------------------------------
void ChannelManager::serviceStartupSequencer() {
  if (_startupComplete) return;

  uint32_t now = millis();
  if (now - _startupStepAtMs < STARTUP_SEQUENCE_DELAY_MS) return;

  // Find next pending channel in order.
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    if (_state[i] == ChannelState::STARTUP_PENDING) {
      enterState(i, ChannelState::STARTUP_SETTLE);
      _startupStepAtMs = now;
      return; // release at most one per step
    }
  }
  // No pending channels left -> sequencer done. (Channels turned on later by
  // user/MQTT bypass this queue - see requestOn().)
  _startupComplete = true;
}

// ---------------------------------------------------------------------------
// Soft circuit breaker: debounced over-current detection -> latch off.
// ---------------------------------------------------------------------------
void ChannelManager::serviceBreaker(uint8_t ch) {
  if (_state[ch] != ChannelState::ON && _state[ch] != ChannelState::STARTUP_SETTLE) return;
  if (_currentSense == nullptr || !_currentSense->hasValidReadings()) return;

  float current = _currentSense->currentA(ch);
  bool overLimit = current > _currentLimitA[ch];

  if (_state[ch] == ChannelState::STARTUP_SETTLE) {
    // During inrush settle, allow transient over-current without tripping,
    // but still transition to ON (breaker armed) once settle time elapses.
    if (millis() - _stateEnteredAtMs[ch] >= STARTUP_SETTLE_MS) {
      enterState(ch, ChannelState::ON);
    }
    return;
  }

  // ChannelState::ON - breaker is armed.
  if (!overLimit) {
    _ocConditionSinceMs[ch] = 0;
    return;
  }

  if (_ocConditionSinceMs[ch] == 0) {
    _ocConditionSinceMs[ch] = millis(); // start debounce timer
    return;
  }

  if (millis() - _ocConditionSinceMs[ch] >= OC_DEBOUNCE_MS) {
    Serial.printf("[ChannelManager] CH%u over-current trip: %.2fA > limit %.2fA\n",
                  ch + 1, current, _currentLimitA[ch]);
    enterState(ch, ChannelState::TRIPPED);
  }
}

void ChannelManager::update() {
  serviceStartupSequencer();
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    serviceBreaker(i);
  }
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------
void ChannelManager::requestOn(uint8_t ch) {
  if (ch >= NUM_CHANNELS) return;
  if (_state[ch] == ChannelState::ON || _state[ch] == ChannelState::STARTUP_SETTLE ||
      _state[ch] == ChannelState::STARTUP_PENDING) {
    return; // already on / on its way on
  }
  // Channels turned on outside the initial boot sequence go straight to
  // STARTUP_SETTLE (still get the inrush grace period, but don't wait behind
  // other channels in the boot queue).
  _commandedOn[ch] = true;
  enterState(ch, ChannelState::STARTUP_SETTLE);
}

void ChannelManager::requestOff(uint8_t ch) {
  if (ch >= NUM_CHANNELS) return;
  _commandedOn[ch] = false;
  if (_state[ch] == ChannelState::TRIPPED) return; // stay latched; off is implicit
  enterState(ch, ChannelState::OFF);
}

void ChannelManager::requestToggle(uint8_t ch) {
  if (ch >= NUM_CHANNELS) return;
  if (_outputEnabled[ch]) requestOff(ch);
  else                    requestOn(ch);
}

void ChannelManager::requestReset(uint8_t ch) {
  if (ch >= NUM_CHANNELS) return;
  if (_state[ch] != ChannelState::TRIPPED) return;
  Serial.printf("[ChannelManager] CH%u breaker reset\n", ch + 1);
  // After reset, go through the settle phase again rather than ON directly,
  // since whatever caused the trip may still be present.
  requestOn(ch);
}

void ChannelManager::requestResetAll() {
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) requestReset(i);
}

void ChannelManager::setCurrentLimit(uint8_t ch, float amps) {
  if (ch >= NUM_CHANNELS) return;
  _currentLimitA[ch] = constrain(amps, CURRENT_LIMIT_ABS_MIN_A, CURRENT_LIMIT_ABS_MAX_A);
}

void ChannelManager::setDefaultOn(uint8_t ch, bool on) {
  if (ch >= NUM_CHANNELS) return;
  _defaultOn[ch] = on;
}

// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------
ChannelStatus ChannelManager::status(uint8_t ch) const {
  ChannelStatus s;
  if (ch >= NUM_CHANNELS) {
    s.state = ChannelState::OFF;
    s.currentA = 0; s.currentLimitA = 0; s.defaultOn = false;
    return s;
  }
  s.state         = _state[ch];
  s.currentA      = _currentSense ? _currentSense->currentA(ch) : 0.0f;
  s.currentLimitA = _currentLimitA[ch];
  s.defaultOn     = _defaultOn[ch];
  return s;
}

bool ChannelManager::anyTripped() const {
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    if (_state[i] == ChannelState::TRIPPED) return true;
  }
  return false;
}
