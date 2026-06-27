#pragma once
// =============================================================================
// SerialConsole.h - Minimal line-based USB-serial provisioning console.
//
// This exists to solve a chicken-and-egg problem: MQTTS needs a root CA
// certificate and credentials before it can connect, but those are
// deployment-specific secrets that shouldn't be hardcoded for every board
// or pushed over MQTT itself (you can't configure the secure channel using
// the secure channel). USB serial, which requires physical/local access to
// the board, is the appropriate out-of-band channel for initial commissioning.
//
// Protocol: plain text lines over Serial @ 115200, commands are:
//   help                          - list commands
//   status                        - dump current config summary
//   set-mqtt-host <host>          - set broker hostname/IP
//   set-mqtt-port <port>          - set broker port
//   set-mqtt-user <username>      - set MQTT username (empty string clears)
//   set-mqtt-pass <password>     - set MQTT password (empty string clears)
//   set-topic-base <base>         - set MQTT topic prefix
//   set-hostname <hostname>       - set DHCP hostname
//   set-dhcp <on|off>             - enable/disable DHCP (static IP fields are
//                                   set via set-static-ip/gw/mask/dns)
//   set-static-ip <a.b.c.d>       - static IP (used only when DHCP is off)
//   set-static-gw <a.b.c.d>
//   set-static-mask <a.b.c.d>
//   set-static-dns <a.b.c.d>
//   cert-begin                    - start root CA upload; send PEM lines,
//                                    then a line containing only "cert-end"
//   cert-show                     - print whether a cert is currently stored
//   factory-reset                 - wipe config + cert back to compile-time
//                                    defaults (requires "factory-reset yes"
//                                    to actually execute, as a safety check)
//   reboot                        - restart the board (apply any saved
//                                    network/MQTT changes, which require a
//                                    reboot to take effect)
//
// All "set-*" commands immediately persist to flash (Persistence::save) but
// most require a reboot to take effect (network/MQTT clients are only
// (re)initialized in setup()).
// =============================================================================
#include <Arduino.h>
#include "config.h"
#include "Persistence.h"

class SerialConsole {
public:
  void begin(PersistedConfig *cfg);

  // Call every loop() iteration; non-blocking, processes one line at a time
  // as bytes become available on Serial.
  void update();

private:
  void handleLine(const String &line);
  void printHelp();
  void printStatus();
  static bool parseIp(const String &s, uint8_t out[4]);

  PersistedConfig *_cfg = nullptr;
  String _lineBuf;

  bool   _capturingCert = false;
  String _certBuf;
};
