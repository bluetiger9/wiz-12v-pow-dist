// =============================================================================
// MqttClient.cpp
// =============================================================================
#include "MqttClient.h"

MqttClient *MqttClient::_activeInstance = nullptr;

void MqttClient::begin(const MqttRuntimeConfig &mqttCfg, const String &rootCaPem) {
  _activeInstance = this;
  _cfg = mqttCfg;

  // --- TLS setup --------------------------------------------------------
  if (rootCaPem.length() > 0) {
    // setCACert expects the buffer to remain valid for the lifetime of the
    // connection; BearSSL::WiFiClientSecure copies/parses it internally on
    // call, so a temporary is fine here.
    _secureClient.setCACert(rootCaPem.c_str());
    _certLoaded = true;
    Serial.println(F("[MQTT] CA certificate loaded - server cert WILL be validated"));
  } else {
    // No certificate available: explicitly do NOT fall back to insecure
    // "trust anyone" mode. Requirement is SSL root cert validation; refusing
    // to connect without a cert is safer than silently disabling validation.
    _certLoaded = false;
    Serial.println(F("[MQTT] WARNING: no root CA certificate stored - MQTTS will NOT connect "
                      "until one is provisioned (see Persistence::saveRootCA)"));
  }
  _secureClient.setTLSConnectTimeout(MQTT_TLS_CONNECT_TIMEOUT_MS);

  // --- MQTT client setup --------------------------------------------------
  _mqtt.setClient(_secureClient);
  _mqtt.setServer(_cfg.host, _cfg.port);
  _mqtt.setKeepAlive(MQTT_KEEPALIVE_SEC);
  _mqtt.setCallback(MqttClient::staticOnMessage);
  // Status JSON payloads can exceed the 256B PubSubClient default; size
  // generously for board-status (4 channels + 2 inputs) plus topic overhead.
  _mqtt.setBufferSize(768);

  // Stable client ID: prefix + last 3 MAC bytes-ish derived from chip id
  // would be ideal; fall back to a fixed value + millis() seed if no unique
  // ID source is wired up. Using hostname-derived id here for stability
  // across reboots (important so the broker doesn't see "different" devices
  // and so retained LWT/status topics behave predictably).
  _clientId = String(MQTT_CLIENT_ID_PREFIX) + String(rp2040.getChipID(), HEX);

  _lastReconnectAttemptMs = 0;
  _reconnectBackoffMs = MQTT_RECONNECT_MIN_MS;
}

String MqttClient::topicFor(const char *suffix) const {
  String t = _cfg.topicBase;
  t += '/';
  t += suffix;
  return t;
}

String MqttClient::channelTopicFor(uint8_t channel, const char *suffix) const {
  String t = _cfg.topicBase;
  t += "/ch";
  t += String(channel + 1);
  t += '/';
  t += suffix;
  return t;
}

bool MqttClient::reconnect() {
  if (!_certLoaded) {
    return false; // refuse to connect insecurely; see begin()
  }

  String availTopic = topicFor("availability");
  Serial.print(F("[MQTT] Connecting to "));
  Serial.print(_cfg.host);
  Serial.print(':');
  Serial.println(_cfg.port);

  const char *user = (_cfg.username[0] != '\0') ? _cfg.username : nullptr;
  const char *pass = (_cfg.password[0] != '\0') ? _cfg.password : nullptr;

  bool ok = _mqtt.connect(_clientId.c_str(), user, pass,
                           availTopic.c_str(), /*willQos=*/1, /*willRetain=*/true,
                           "offline");

  if (ok) {
    Serial.println(F("[MQTT] Connected"));
    _mqtt.publish(availTopic.c_str(), "online", /*retained=*/true);
    subscribeAll();
  } else {
    Serial.print(F("[MQTT] Connect failed, rc="));
    Serial.println(_mqtt.state());
  }
  return ok;
}

void MqttClient::subscribeAll() {
  for (uint8_t ch = 0; ch < NUM_CHANNELS; ch++) {
    _mqtt.subscribe(channelTopicFor(ch, "set").c_str());
    _mqtt.subscribe(channelTopicFor(ch, "config/set").c_str());
  }
  _mqtt.subscribe(topicFor("reset_all/set").c_str());
}

void MqttClient::update() {
  if (_mqtt.connected()) {
    _mqtt.loop();
    return;
  }

  if (!_timeValid) {
    // Don't even try - TLS will fail cert date validation with an unsynced
    // clock, and we'd just burn the long TLS connect timeout for nothing.
    return;
  }

  uint32_t now = millis();
  if (now - _lastReconnectAttemptMs < _reconnectBackoffMs) return;
  _lastReconnectAttemptMs = now;

  if (reconnect()) {
    _reconnectBackoffMs = MQTT_RECONNECT_MIN_MS;
  } else {
    // Exponential backoff, capped, to avoid hammering a broker that's down
    // or rejecting auth.
    _reconnectBackoffMs = min(_reconnectBackoffMs * 2, (uint32_t)MQTT_RECONNECT_MAX_MS);
  }
}

void MqttClient::staticOnMessage(char *topic, uint8_t *payload, unsigned int length) {
  if (_activeInstance) {
    _activeInstance->onMessage(topic, payload, length);
  }
}

void MqttClient::onMessage(char *topic, uint8_t *payload, unsigned int length) {
  String topicStr(topic);
  String payloadStr;
  payloadStr.reserve(length + 1);
  for (unsigned int i = 0; i < length; i++) payloadStr += static_cast<char>(payload[i]);

  Serial.print(F("[MQTT] RX "));
  Serial.print(topicStr);
  Serial.print(F(" = "));
  Serial.println(payloadStr);

  String base = _cfg.topicBase;

  if (topicStr == base + "/reset_all/set") {
    if (_resetAllCb) _resetAllCb();
    return;
  }

  // Match <base>/ch<N>/set and <base>/ch<N>/config/set
  String prefix = base + "/ch";
  if (topicStr.startsWith(prefix)) {
    int afterPrefix = prefix.length();
    int slashIdx = topicStr.indexOf('/', afterPrefix);
    if (slashIdx > afterPrefix) {
      int chNum = topicStr.substring(afterPrefix, slashIdx).toInt();
      uint8_t ch = static_cast<uint8_t>(chNum - 1);
      if (ch < NUM_CHANNELS) {
        String remainder = topicStr.substring(slashIdx + 1);
        if (remainder == "set" && _channelSetCb) {
          _channelSetCb(ch, payloadStr);
        } else if (remainder == "config/set" && _channelConfigCb) {
          _channelConfigCb(ch, payloadStr);
        }
      }
    }
  }
}

void MqttClient::publishChannelStatus(uint8_t channel, const ChannelStatus &s) {
  if (!_mqtt.connected()) return;

  const char *stateStr = "off";
  switch (s.state) {
    case ChannelState::OFF:             stateStr = "off"; break;
    case ChannelState::STARTUP_PENDING: stateStr = "startup_pending"; break;
    case ChannelState::STARTUP_SETTLE:  stateStr = "starting"; break;
    case ChannelState::ON:              stateStr = "on"; break;
    case ChannelState::TRIPPED:         stateStr = "tripped"; break;
  }

  char buf[200];
  snprintf(buf, sizeof(buf),
           "{\"state\":\"%s\",\"current_a\":%.3f,\"current_limit_a\":%.3f,"
           "\"default_on\":%s}",
           stateStr, s.currentA, s.currentLimitA, s.defaultOn ? "true" : "false");

  _mqtt.publish(channelTopicFor(channel, "status").c_str(), buf, /*retained=*/true);
}

void MqttClient::publishBoardStatus(bool input1Present, float input1V,
                                     bool input2Present, float input2V,
                                     bool anyTripped) {
  if (!_mqtt.connected()) return;

  char buf[300];
  snprintf(buf, sizeof(buf),
           "{\"firmware\":\"%s %s\",\"uptime_s\":%lu,"
           "\"input1\":{\"present\":%s,\"volts\":%.2f},"
           "\"input2\":{\"present\":%s,\"volts\":%.2f},"
           "\"any_tripped\":%s}",
           FW_NAME, FW_VERSION, millis() / 1000UL,
           input1Present ? "true" : "false", input1V,
           input2Present ? "true" : "false", input2V,
           anyTripped ? "true" : "false");

  _mqtt.publish(topicFor("status").c_str(), buf, /*retained=*/true);
}
