// =============================================================================
// PowerDistributionBoard.ino
//
// 12V Power Distribution Board firmware
// Hardware: custom board built around WIZnet W55RP20-EVB-Pico (RP2040 + W5500)
// Platform: Arduino (earlephilhower arduino-pico core)
//
// Board package: select "WIZnet W55RP20-EVB-Pico" under
//   Tools > Board > Raspberry Pi RP2040 Boards
// in Arduino IDE (requires the arduino-pico core to be installed - see
// https://github.com/earlephilhower/arduino-pico).
//
// Required libraries (Library Manager):
//   - PubSubClient (by Nick O'Leary)
// Built-in with arduino-pico core (no separate install needed):
//   - W5500lwIP / Wiznet5500lwIP (wired ethernet)
//   - BearSSL::WiFiClientSecure (TLS)
//   - LittleFS
// =============================================================================
#include <Arduino.h>
#include "config.h"
#include "Persistence.h"
#include "VoltageSense.h"
#include "CurrentSense.h"
#include "ChannelManager.h"
#include "UserInterface.h"
#include "StatusIndicator.h"
#include "NetworkManager.h"
#include "TimeSync.h"
#include "MqttClient.h"
#include "SerialConsole.h"

// -----------------------------------------------------------------------------
// Globals
// -----------------------------------------------------------------------------
PersistedConfig   g_config;

VoltageSense     g_voltageSense;
CurrentSense     g_currentSense;
ChannelManager    g_channels;
UserInterface     g_ui;
StatusIndicator   g_status;
NetworkManager    g_network;
TimeSync          g_timeSync;
MqttClient        g_mqtt;
SerialConsole     g_console;

// Tracks last-published channel states so we only publish-on-change (MQTT)
// rather than flooding the broker every loop iteration.
static ChannelState s_lastPublishedState[NUM_CHANNELS];
static bool          s_everPublished[NUM_CHANNELS] = { false };

static uint32_t s_lastBoardStatusPublishMs = 0;
#define BOARD_STATUS_PUBLISH_PERIOD_MS  10000UL

// -----------------------------------------------------------------------------
// MQTT command handlers (wired into MqttClient callbacks)
// -----------------------------------------------------------------------------
void onMqttChannelSet(uint8_t channel, const String &payload) {
  String p = payload;
  p.trim();
  p.toLowerCase();
  if (p == "on") {
    g_channels.requestOn(channel);
  } else if (p == "off") {
    g_channels.requestOff(channel);
  } else if (p == "reset") {
    g_channels.requestReset(channel);
  } else {
    Serial.print(F("[MQTT] Unknown channel command: "));
    Serial.println(payload);
  }
}

// Minimal hand-rolled JSON field extraction (avoids pulling in ArduinoJson
// for two simple scalar fields; swap for ArduinoJson if the config payload
// grows more complex).
static bool extractJsonBool(const String &json, const char *key, bool &out) {
  String pattern = "\"" + String(key) + "\"";
  int idx = json.indexOf(pattern);
  if (idx < 0) return false;
  int colon = json.indexOf(':', idx);
  if (colon < 0) return false;
  int truePos  = json.indexOf("true", colon);
  int falsePos = json.indexOf("false", colon);
  int commaPos = json.indexOf(',', colon);
  int bracePos = json.indexOf('}', colon);
  int fieldEnd = json.length();
  if (commaPos >= 0) fieldEnd = min(fieldEnd, commaPos);
  if (bracePos >= 0) fieldEnd = min(fieldEnd, bracePos);
  if (truePos >= 0 && truePos < fieldEnd)  { out = true;  return true; }
  if (falsePos >= 0 && falsePos < fieldEnd) { out = false; return true; }
  return false;
}

static bool extractJsonFloat(const String &json, const char *key, float &out) {
  String pattern = "\"" + String(key) + "\"";
  int idx = json.indexOf(pattern);
  if (idx < 0) return false;
  int colon = json.indexOf(':', idx);
  if (colon < 0) return false;
  out = json.substring(colon + 1).toFloat();
  return true;
}

void onMqttChannelConfigSet(uint8_t channel, const String &jsonPayload) {
  bool  defaultOn;
  float currentLimitA;
  bool  changed = false;

  if (extractJsonBool(jsonPayload, "defaultOn", defaultOn)) {
    g_channels.setDefaultOn(channel, defaultOn);
    g_config.channels[channel].defaultOn = defaultOn;
    changed = true;
  }
  if (extractJsonFloat(jsonPayload, "currentLimitA", currentLimitA)) {
    g_channels.setCurrentLimit(channel, currentLimitA);
    g_config.channels[channel].currentLimitA =
        constrain(currentLimitA, CURRENT_LIMIT_ABS_MIN_A, CURRENT_LIMIT_ABS_MAX_A);
    changed = true;
  }

  if (changed) {
    Persistence::save(g_config);
    Serial.print(F("[Config] CH"));
    Serial.print(channel + 1);
    Serial.println(F(" runtime config updated & persisted"));
  }
}

void onMqttResetAll() {
  g_channels.requestResetAll();
}

// -----------------------------------------------------------------------------
// setup()
// -----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  uint32_t serialWaitStart = millis();
  while (!Serial && millis() - serialWaitStart < 2000) { /* allow USB CDC to enumerate, but don't hang forever */ }

  Serial.println();
  Serial.println(F("====================================================="));
  Serial.print(F(" ")); Serial.print(FW_NAME); Serial.print(F(" v")); Serial.println(FW_VERSION);
  Serial.println(F("====================================================="));

  // --- Persistence / config -------------------------------------------------
  Persistence::begin(g_config);

  // --- Serial provisioning console (USB) ------------------------------------
  g_console.begin(&g_config);

  // --- Sensing ---------------------------------------------------------------
  g_voltageSense.begin();
  g_currentSense.begin();

  // --- Channel control (sequenced startup happens inside begin()) ----------
  g_channels.begin(g_config, &g_currentSense);

  // --- User interface ---------------------------------------------------------
  g_ui.begin();
  g_status.begin();

  // --- Network -----------------------------------------------------------
  g_network.begin(g_config.network);

  // --- Time sync (REQUIRED before TLS: BearSSL validates cert dates) -------
  // Only attempt if the link actually came up; if not, TimeSync::update()
  // in loop() will keep trying once link recovers (see loop() below).
  if (g_network.linkUp()) {
    g_timeSync.begin();
  } else {
    Serial.println(F("[Setup] Skipping initial NTP sync - no link yet; "
                      "will sync once link is established"));
  }

  // --- MQTT --------------------------------------------------------------
  String rootCa;
  if (!Persistence::loadRootCA(rootCa)) {
    // Fall back to compile-time placeholder cert from config.h. Replace
    // DEFAULT_ROOT_CA in config.h with your actual broker CA before
    // deploying, or provision one at runtime (see README / MQTT config topic).
    rootCa = String((const char *)DEFAULT_ROOT_CA);
  }
  g_mqtt.begin(g_config.mqtt, rootCa);
  g_mqtt.setChannelSetCallback(onMqttChannelSet);
  g_mqtt.setChannelConfigCallback(onMqttChannelConfigSet);
  g_mqtt.setResetAllCallback(onMqttResetAll);

  Serial.println(F("[Setup] Complete, entering main loop"));
}

// -----------------------------------------------------------------------------
// loop()
// -----------------------------------------------------------------------------
void loop() {
  // --- Serial provisioning console (cheap, non-blocking) --------------------
  g_console.update();

  // --- Sensing (cheap, non-blocking, internally rate-limited) ---------------
  g_voltageSense.update();
  g_currentSense.update();

  // --- Channel state machine (breaker, sequencing) --------------------------
  g_channels.update();

  // --- User interface ---------------------------------------------------------
  UiEvent ev = g_ui.update();
  switch (ev) {
    case UiEvent::TOGGLE_SELECTED:
      g_channels.requestToggle(g_ui.selectedChannel());
      break;
    case UiEvent::RESET_SELECTED_OR_ALL: {
      ChannelStatus s = g_channels.status(g_ui.selectedChannel());
      if (s.state == ChannelState::TRIPPED) {
        g_channels.requestReset(g_ui.selectedChannel());
      } else {
        g_channels.requestResetAll();
      }
      break;
    }
    case UiEvent::RESET_ALL:
      g_channels.requestResetAll();
      break;
    case UiEvent::SELECT_NEXT:
    case UiEvent::NONE:
    default:
      break;
  }

  // --- Network / MQTT ---------------------------------------------------
  g_network.update();
  if (g_network.linkUp()) {
    g_timeSync.update();
  }
  g_mqtt.setTimeValid(g_timeSync.isTimeValid());
  g_mqtt.update();

  // --- Status LEDs --------------------------------------------------------
  InputReading in1 = g_voltageSense.input1();
  InputReading in2 = g_voltageSense.input2();
  bool inputFault = (in1.state != InputState::NOMINAL) && (in2.state != InputState::NOMINAL);
  // ^ Only flag a fault if BOTH inputs are non-nominal; redundant supply
  // design means one input being absent/low while the other is nominal is
  // normal/expected operation, not a fault condition.

  g_status.setNetworkLinkUp(g_network.linkUp());
  g_status.setMqttConnected(g_mqtt.connected());
  g_status.setAnyBreakerTripped(g_channels.anyTripped());
  g_status.setInputFault(inputFault);
  g_status.update();

  // --- MQTT publish-on-change for channel status -----------------------------
  for (uint8_t ch = 0; ch < NUM_CHANNELS; ch++) {
    ChannelStatus s = g_channels.status(ch);
    if (!s_everPublished[ch] || s.state != s_lastPublishedState[ch]) {
      g_mqtt.publishChannelStatus(ch, s);
      s_lastPublishedState[ch] = s.state;
      s_everPublished[ch] = true;
    }
  }

  // --- MQTT periodic board-level status (also serves as a heartbeat) --------
  uint32_t now = millis();
  if (now - s_lastBoardStatusPublishMs >= BOARD_STATUS_PUBLISH_PERIOD_MS) {
    s_lastBoardStatusPublishMs = now;
    g_mqtt.publishBoardStatus(in1.state != InputState::ABSENT, in1.volts,
                               in2.state != InputState::ABSENT, in2.volts,
                               g_channels.anyTripped());
  }
}
