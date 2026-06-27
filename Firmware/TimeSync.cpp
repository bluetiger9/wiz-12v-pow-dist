// =============================================================================
// TimeSync.cpp
// =============================================================================
#include "TimeSync.h"
#include <WiFi.h>      // pulls in WiFiNTP.h (the global `NTP` object) along with
                        // its dependencies (e.g. hostByName()); WiFiNTP.h cannot
                        // be included standalone on this core.
#include <time.h>

bool TimeSync::begin() {
  Serial.print(F("[TimeSync] Syncing clock via NTP ("));
  Serial.print(NTP_SERVER_1);
  Serial.println(F(")..."));

  NTP.begin(NTP_SERVER_1, NTP_SERVER_2);
  _started = true;

  bool ok = NTP.waitSet([]() { Serial.print('.'); }, NTP_SYNC_WAIT_TIMEOUT_MS);
  Serial.println();

  if (ok) {
    time_t now = time(nullptr);
    Serial.print(F("[TimeSync] Synced, current UTC: "));
    Serial.println(ctime(&now));
    _timeValid = true;
  } else {
    Serial.println(F("[TimeSync] WARNING: NTP sync did not complete in time. "
                      "TLS/MQTTS connections will fail until time is valid "
                      "(BearSSL rejects certs without a correct clock). "
                      "Will keep retrying in the background."));
  }
  return ok;
}

void TimeSync::update() {
  if (_timeValid) return;

  if (!_started) {
    // Link wasn't up when setup() ran; kick off NTP now without the
    // blocking wait (the wait there was only to give a fast-path "synced
    // before MQTT's first attempt" experience - here we just let it sync
    // opportunistically in the background and MQTT's own retry/backoff
    // naturally waits for isTimeValid()).
    Serial.println(F("[TimeSync] Link available, starting deferred NTP sync"));
    NTP.begin(NTP_SERVER_1, NTP_SERVER_2);
    _started = true;
    return;
  }

  // time(NULL) returns seconds since epoch; a sane post-2020 Unix time is
  // comfortably above this threshold, matching the check NTP.waitSet() uses
  // internally (10,000,000s ~= Apr 1970, well below any real synced time but
  // well above the all-zero/un-synced state).
  if (time(nullptr) >= 10000000) {
    Serial.println(F("[TimeSync] Clock became valid"));
    _timeValid = true;
  }
}
