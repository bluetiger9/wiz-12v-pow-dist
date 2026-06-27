#pragma once
// =============================================================================
// NetworkManager.h - W5500 (via W55RP20 SiP) ethernet bring-up using the
// arduino-pico core's lwIP-based Wiznet5500lwIP driver.
//
// On the W55RP20-EVB-Pico, the W5500 is integrated into the SiP and wired
// internally to the RP2040's SPI bus; the earlephilhower arduino-pico core
// has a board definition for this exact module, so the default SPI pinout
// configured by that board definition is used as-is (no manual SPI.setRX/
// setCS/etc. remap - that's only needed for *discrete* W5500 modules wired
// to arbitrary GPIOs).
// =============================================================================
#include <Arduino.h>
#include <W5500lwIP.h>
#include "config.h"
#include "Persistence.h"

class NetworkManager {
public:
  // chipSelectPin: pass the CS pin used internally by the W55RP20 board
  // definition. For the WIZnet W55RP20-EVB-Pico board package this is wired
  // internally; consult the board's variant pins_arduino.h if you need to
  // override it. Defaulting to 1 here purely as the common convention seen
  // on Wiznet *-EVB-Pico boards - confirm against your board package.
  explicit NetworkManager(uint8_t chipSelectPin = 1) : _eth(chipSelectPin) {}

  void begin(const NetworkRuntimeConfig &cfg);

  // Call every loop() iteration; cheap, just checks link state.
  void update();

  // Not const: the underlying Wiznet5500lwIP/LwipIntfDev library methods are
  // not guaranteed const-qualified (they derive from an ESP8266-style
  // LwipIntfDev base where connected()/localIP() are plain non-const
  // methods), so we avoid asserting const-correctness we can't verify here.
  bool linkUp() { return _eth.connected(); }
  IPAddress localIP() { return _eth.localIP(); }

  // Returns the underlying lwIP ethernet object so MqttClient can wrap it
  // with a secure client.
  Wiznet5500lwIP &raw() { return _eth; }

private:
  Wiznet5500lwIP _eth;
  bool _everLinked = false;
};
