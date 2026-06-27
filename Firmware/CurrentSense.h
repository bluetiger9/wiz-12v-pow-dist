#pragma once
// =============================================================================
// CurrentSense.h - Multiplexed current sensing across 4 channels via 74HC4051
//
// The mux is sampled round-robin: one channel is selected, given time to
// settle, then read; the next call advances to the next channel. This keeps
// any single call cheap (no blocking delays beyond the settle time) so it can
// be driven from the main loop without starving other tasks.
// =============================================================================
#include <Arduino.h>
#include "config.h"

class CurrentSense {
public:
  void begin();

  // Call frequently from loop(). Internally rate-limited; advances the mux
  // round-robin by (at most) one channel per call when due.
  void update();

  // Latest known current reading for a channel, in Amps. Updated every
  // ~CURRENT_SENSE_PERIOD_MS * NUM_CHANNELS (full sweep).
  float currentA(uint8_t channel) const {
    return (channel < NUM_CHANNELS) ? _currentA[channel] : 0.0f;
  }

  // True once every channel has been sampled at least once since begin().
  bool hasValidReadings() const { return _sweepsCompleted > 0; }

private:
  void selectMuxChannel(uint8_t channel) const;
  float sampleCurrent() const;

  float    _currentA[NUM_CHANNELS] = { 0 };
  uint8_t  _activeChannel = 0;
  uint32_t _lastStepMs = 0;
  uint32_t _muxSwitchedAtUs = 0;
  bool     _waitingForSettle = false;
  uint32_t _sweepsCompleted = 0;
};
