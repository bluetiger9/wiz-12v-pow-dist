// =============================================================================
// SerialConsole.cpp
// =============================================================================
#include "SerialConsole.h"
#include <LittleFS.h>

void SerialConsole::begin(PersistedConfig *cfg) {
  _cfg = cfg;
  _lineBuf.reserve(96);
  Serial.println(F("[Console] Type 'help' for provisioning commands"));
}

void SerialConsole::update() {
  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());

    if (_capturingCert) {
      // Cert capture mode: accumulate raw lines verbatim until "cert-end".
      if (c == '\n') {
        String line = _lineBuf;
        line.trim();
        _lineBuf = "";
        if (line == "cert-end") {
          _capturingCert = false;
          if (Persistence::saveRootCA(_certBuf)) {
            Serial.print(F("[Console] Certificate saved ("));
            Serial.print((int)_certBuf.length());
            Serial.println(F(" bytes). Reboot to apply."));
          } else {
            Serial.println(F("[Console] ERROR: failed to save certificate"));
          }
          _certBuf = "";
        } else {
          _certBuf += line;
          _certBuf += '\n';
        }
      } else if (c != '\r') {
        _lineBuf += c;
      }
      continue;
    }

    if (c == '\n') {
      String line = _lineBuf;
      line.trim();
      _lineBuf = "";
      if (line.length() > 0) handleLine(line);
    } else if (c != '\r') {
      _lineBuf += c;
    }
  }
}

bool SerialConsole::parseIp(const String &s, uint8_t out[4]) {
  int parts[4];
  int start = 0;
  for (int i = 0; i < 4; i++) {
    int dot = (i < 3) ? s.indexOf('.', start) : s.length();
    if (dot < 0) return false;
    parts[i] = s.substring(start, dot).toInt();
    if (parts[i] < 0 || parts[i] > 255) return false;
    start = dot + 1;
  }
  for (int i = 0; i < 4; i++) out[i] = static_cast<uint8_t>(parts[i]);
  return true;
}

void SerialConsole::printHelp() {
  Serial.println(F(
    "Commands:\n"
    "  status\n"
    "  set-mqtt-host <host>\n"
    "  set-mqtt-port <port>\n"
    "  set-mqtt-user <username>\n"
    "  set-mqtt-pass <password>\n"
    "  set-topic-base <base>\n"
    "  set-hostname <hostname>\n"
    "  set-dhcp <on|off>\n"
    "  set-static-ip/gw/mask/dns <a.b.c.d>\n"
    "  cert-begin ... cert-end   (paste PEM, terminate with 'cert-end')\n"
    "  cert-show\n"
    "  factory-reset yes\n"
    "  reboot"
  ));
}

void SerialConsole::printStatus() {
  if (!_cfg) return;
  Serial.println(F("--- Current configuration ---"));
  Serial.print(F("MQTT host: ")); Serial.print(_cfg->mqtt.host);
  Serial.print(':'); Serial.println(_cfg->mqtt.port);
  Serial.print(F("MQTT user: ")); Serial.println(_cfg->mqtt.username[0] ? _cfg->mqtt.username : "(none)");
  Serial.print(F("Topic base: ")); Serial.println(_cfg->mqtt.topicBase);
  Serial.print(F("Hostname: ")); Serial.println(_cfg->network.hostname);
  Serial.print(F("DHCP: ")); Serial.println(_cfg->network.useDhcp ? "on" : "off");
  if (!_cfg->network.useDhcp) {
    Serial.printf("Static IP: %u.%u.%u.%u\n", _cfg->network.staticIp[0], _cfg->network.staticIp[1],
                  _cfg->network.staticIp[2], _cfg->network.staticIp[3]);
  }
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    Serial.printf("CH%u: default=%s limit=%.2fA\n", i + 1,
                  _cfg->channels[i].defaultOn ? "on" : "off",
                  _cfg->channels[i].currentLimitA);
  }
  String cert;
  bool hasCert = Persistence::loadRootCA(cert);
  Serial.print(F("Root CA stored: "));
  Serial.println(hasCert ? "yes" : "no (using compiled-in placeholder)");
}

void SerialConsole::handleLine(const String &line) {
  int sp = line.indexOf(' ');
  String cmd = (sp < 0) ? line : line.substring(0, sp);
  String arg = (sp < 0) ? String("") : line.substring(sp + 1);
  arg.trim();

  if (cmd == "help") {
    printHelp();
  } else if (cmd == "status") {
    printStatus();
  } else if (cmd == "cert-begin") {
    _capturingCert = true;
    _certBuf = "";
    Serial.println(F("[Console] Paste PEM now, finish with a line: cert-end"));
  } else if (cmd == "cert-show") {
    String cert;
    bool ok = Persistence::loadRootCA(cert);
    Serial.println(ok ? F("Certificate is stored.") : F("No certificate stored."));
  } else if (cmd == "set-mqtt-host") {
    strncpy(_cfg->mqtt.host, arg.c_str(), sizeof(_cfg->mqtt.host) - 1);
    _cfg->mqtt.host[sizeof(_cfg->mqtt.host) - 1] = '\0';
    Persistence::save(*_cfg);
    Serial.println(F("OK. Reboot to apply."));
  } else if (cmd == "set-mqtt-port") {
    _cfg->mqtt.port = static_cast<uint16_t>(arg.toInt());
    Persistence::save(*_cfg);
    Serial.println(F("OK. Reboot to apply."));
  } else if (cmd == "set-mqtt-user") {
    strncpy(_cfg->mqtt.username, arg.c_str(), sizeof(_cfg->mqtt.username) - 1);
    _cfg->mqtt.username[sizeof(_cfg->mqtt.username) - 1] = '\0';
    Persistence::save(*_cfg);
    Serial.println(F("OK. Reboot to apply."));
  } else if (cmd == "set-mqtt-pass") {
    strncpy(_cfg->mqtt.password, arg.c_str(), sizeof(_cfg->mqtt.password) - 1);
    _cfg->mqtt.password[sizeof(_cfg->mqtt.password) - 1] = '\0';
    Persistence::save(*_cfg);
    Serial.println(F("OK. Reboot to apply."));
  } else if (cmd == "set-topic-base") {
    strncpy(_cfg->mqtt.topicBase, arg.c_str(), sizeof(_cfg->mqtt.topicBase) - 1);
    _cfg->mqtt.topicBase[sizeof(_cfg->mqtt.topicBase) - 1] = '\0';
    Persistence::save(*_cfg);
    Serial.println(F("OK. Reboot to apply."));
  } else if (cmd == "set-hostname") {
    strncpy(_cfg->network.hostname, arg.c_str(), sizeof(_cfg->network.hostname) - 1);
    _cfg->network.hostname[sizeof(_cfg->network.hostname) - 1] = '\0';
    Persistence::save(*_cfg);
    Serial.println(F("OK. Reboot to apply."));
  } else if (cmd == "set-dhcp") {
    arg.toLowerCase();
    _cfg->network.useDhcp = (arg == "on" || arg == "true" || arg == "1");
    Persistence::save(*_cfg);
    Serial.println(F("OK. Reboot to apply."));
  } else if (cmd == "set-static-ip" || cmd == "set-static-gw" ||
             cmd == "set-static-mask" || cmd == "set-static-dns") {
    uint8_t parts[4];
    if (!parseIp(arg, parts)) {
      Serial.println(F("ERROR: expected a.b.c.d"));
    } else {
      uint8_t *target = (cmd == "set-static-ip") ? _cfg->network.staticIp
                       : (cmd == "set-static-gw") ? _cfg->network.staticGw
                       : (cmd == "set-static-mask") ? _cfg->network.staticMask
                       : _cfg->network.staticDns;
      memcpy(target, parts, 4);
      Persistence::save(*_cfg);
      Serial.println(F("OK. Reboot to apply."));
    }
  } else if (cmd == "factory-reset") {
    if (arg == "yes") {
      Persistence::resetToFactoryDefaults(*_cfg, /*eraseCert=*/true);
      Serial.println(F("Factory reset complete. Reboot to apply."));
    } else {
      Serial.println(F("Type 'factory-reset yes' to confirm - this erases all "
                        "saved config AND the stored certificate."));
    }
  } else if (cmd == "reboot") {
    Serial.println(F("Rebooting..."));
    delay(100);
    rp2040.reboot();
  } else {
    Serial.print(F("Unknown command: "));
    Serial.println(cmd);
    printHelp();
  }
}
