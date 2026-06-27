#pragma once
// =============================================================================
// ChannelManager.h - Per-channel output control with:
//   - sequenced startup (staggered enable to avoid simultaneous inrush)
//   - continuous current monitoring
//   - soft circuit breaker (debounced over-current -> latch off)
//   - runtime-configurable default-state & current limit
// =============================================================================
#include <Arduino.h>
#include "config.h"
#include "CurrentSense.h"
#include "Persistence.h"

enum class ChannelState : uint8_t {
  OFF = 0,          // intentionally off (user/MQTT/default commanded off)
  STARTUP_PENDING,  // commanded on, waiting its turn in the startup sequence
  STARTUP_SETTLE,   // output enabled, inrush settle period, breaker not yet armed
  ON,               // output enabled, breaker armed and monitoring
  TRIPPED,          // soft breaker tripped - output forced off, latched until reset
};

struct ChannelStatus {
  ChannelState state;
  float        currentA;
  float        currentLimitA;
  bool         defaultOn;
};

class ChannelManager {
public:
  void begin(const PersistedConfig &cfg, CurrentSense *currentSense);

  // Drives the state machine; call every loop() iteration.
  void update();

  // --- Commands -------------------------------------------------------------
  void requestOn(uint8_t ch);
  void requestOff(uint8_t ch);
  void requestToggle(uint8_t ch);
  void requestReset(uint8_t ch);   // clear a TRIPPED latch and turn back on
  void requestResetAll();

  // --- Runtime config updates (persisted by caller via Persistence::save) --
  void setCurrentLimit(uint8_t ch, float amps);
  void setDefaultOn(uint8_t ch, bool on);

  // --- Status ----------------------------------------------------------------
  ChannelStatus status(uint8_t ch) const;
  bool isOutputActive(uint8_t ch) const { return _outputEnabled[ch]; }
  bool anyTripped() const;
  bool startupComplete() const { return _startupComplete; }

  // Fires once per channel the instant its status changes (state, not
  // current value), so callers (e.g. MQTT) can publish on-change rather than
  // polling. Set to nullptr to disable.
  using ChangeCallback = void (*)(uint8_t channel, const ChannelStatus &status);
  void setOnChangeCallback(ChangeCallback cb) { _onChange = cb; }

private:
  void setOutput(uint8_t ch, bool enabled);
  void enterState(uint8_t ch, ChannelState newState);
  void serviceStartupSequencer();
  void serviceBreaker(uint8_t ch);

  ChannelState _state[NUM_CHANNELS];
  bool         _outputEnabled[NUM_CHANNELS] = { false };
  float        _currentLimitA[NUM_CHANNELS];
  bool         _defaultOn[NUM_CHANNELS];

  uint32_t     _stateEnteredAtMs[NUM_CHANNELS] = { 0 };
  uint32_t     _ocConditionSinceMs[NUM_CHANNELS] = { 0 }; // 0 = not currently over-limit
  bool         _commandedOn[NUM_CHANNELS] = { false }; // desired state, independent of sequencer

  CurrentSense *_currentSense = nullptr;
  ChangeCallback _onChange = nullptr;

  // Startup sequencer bookkeeping
  bool    _startupComplete = false;
  int8_t  _startupIndex = -1; // -1 = sequencer not yet started
  uint32_t _startupStepAtMs = 0;

  void notifyChange(uint8_t ch);
};
