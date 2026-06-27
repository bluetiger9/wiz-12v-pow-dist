#pragma once
// =============================================================================
// MqttClient.h - Secure (TLS) MQTT client with user/password auth and CA
// root certificate validation. Built on PubSubClient + arduino-pico's
// BearSSL::WiFiClientSecure (works transparently over the W5500 lwIP
// ethernet interface since it implements the standard Client interface).
//
// Topic layout (base prefix configurable, default "pdb"):
//   <base>/availability        (pub, retained) "online" | "offline" (LWT)
//   <base>/status               (pub, retained) board-level JSON status
//   <base>/ch<N>/status         (pub, retained) per-channel JSON status
//   <base>/ch<N>/set             (sub) payload: "on" | "off" | "reset"
//   <base>/ch<N>/config/set      (sub) JSON: {"defaultOn":bool,"currentLimitA":float}
//   <base>/reset_all/set         (sub) payload: anything -> reset all tripped channels
// =============================================================================
#include <Arduino.h>
#include <WiFi.h>          // brings in BearSSL::WiFiClientSecure (works transparently
                            // over wired W5500 ethernet too - "WiFi" is a historical
                            // name in this core, not radio-specific)
#include <PubSubClient.h>
#include "config.h"
#include "Persistence.h"
#include "ChannelManager.h"
#include "VoltageSense.h"

class MqttClient {
public:
  // Command callbacks the main sketch wires up to ChannelManager / Persistence.
  using ChannelSetCb       = void (*)(uint8_t channel, const String &payload);
  using ChannelConfigSetCb = void (*)(uint8_t channel, const String &jsonPayload);
  using ResetAllCb         = void (*)();

  void begin(const MqttRuntimeConfig &mqttCfg, const String &rootCaPem);

  void setChannelSetCallback(ChannelSetCb cb)       { _channelSetCb = cb; }
  void setChannelConfigCallback(ChannelConfigSetCb cb) { _channelConfigCb = cb; }
  void setResetAllCallback(ResetAllCb cb)           { _resetAllCb = cb; }

  // MqttClient refuses to attempt connect() until this is set true.
  // BearSSL validates certificate notBefore/notAfter dates, which requires a
  // correct system clock (see TimeSync) - attempting TLS before that just
  // wastes the ~15s connect timeout on a guaranteed failure.
  void setTimeValid(bool valid) { _timeValid = valid; }

  // Drives reconnect-with-backoff and PubSubClient::loop(); call every
  // loop() iteration.
  void update();

  bool connected() { return _mqtt.connected(); }

  // --- Publishing helpers ----------------------------------------------------
  void publishChannelStatus(uint8_t channel, const ChannelStatus &status);
  void publishBoardStatus(bool input1Present, float input1V,
                           bool input2Present, float input2V,
                           bool anyTripped);

private:
  void onMessage(char *topic, uint8_t *payload, unsigned int length);
  static void staticOnMessage(char *topic, uint8_t *payload, unsigned int length);
  bool reconnect();
  void subscribeAll();
  String topicFor(const char *suffix) const;
  String channelTopicFor(uint8_t channel, const char *suffix) const;

  // PubSubClient requires a plain C-style callback; we route through a
  // static pointer to the single active instance (one MQTT client per
  // device, which matches this board's use case).
  static MqttClient *_activeInstance;

  BearSSL::WiFiClientSecure _secureClient;
  PubSubClient              _mqtt;

  MqttRuntimeConfig _cfg;
  String            _clientId;

  ChannelSetCb       _channelSetCb = nullptr;
  ChannelConfigSetCb _channelConfigCb = nullptr;
  ResetAllCb         _resetAllCb = nullptr;

  uint32_t _lastReconnectAttemptMs = 0;
  uint32_t _reconnectBackoffMs = MQTT_RECONNECT_MIN_MS;
  bool     _certLoaded = false;
  bool     _timeValid = false;
};
