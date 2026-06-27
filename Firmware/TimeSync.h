#pragma once
// =============================================================================
// TimeSync.h - NTP time synchronization.
//
// IMPORTANT: BearSSL (the TLS stack used by arduino-pico's WiFiClientSecure)
// validates certificate notBefore/notAfter dates. The RP2040 has no
// battery-backed RTC, so system time starts at the epoch on every boot. If
// time is not synced via NTP before the first TLS handshake, BearSSL will
// reject an otherwise-valid certificate chain as not-yet-valid, and every
// MQTTS connection attempt will fail. This module must complete (or at
// least be given a fair attempt) before MqttClient ever calls connect().
// =============================================================================
#include <Arduino.h>
#include "config.h"

#define NTP_SERVER_1   "pool.ntp.org"
#define NTP_SERVER_2   "time.nist.gov"
#define NTP_SYNC_WAIT_TIMEOUT_MS  10000

class TimeSync {
public:
  // Call once after the network link is up. Blocks for up to
  // NTP_SYNC_WAIT_TIMEOUT_MS waiting for the first sync; if it times out,
  // logs a warning and returns false (caller should still proceed - update()
  // will keep retrying in the background, and MqttClient's own retry/backoff
  // loop will naturally keep failing safely until time is valid).
  bool begin();

  // Cheap check; call from loop() to detect first-time-valid transition if
  // begin() timed out without yet having valid time. Safe to call even if
  // begin() was never invoked (e.g. no link was present at setup() time) -
  // it will lazily kick off NTP itself the first time it's called with a
  // link available.
  void update();

  bool isTimeValid() const { return _timeValid; }

private:
  bool _started = false;
  bool _timeValid = false;
};
