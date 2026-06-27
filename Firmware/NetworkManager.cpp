// =============================================================================
// NetworkManager.cpp
// =============================================================================
#include "NetworkManager.h"

void NetworkManager::begin(const NetworkRuntimeConfig &cfg) {
  uint8_t mac[6];
  memcpy(mac, cfg.mac, 6);

  Serial.print(F("[Network] Starting ethernet, MAC: "));
  for (uint8_t i = 0; i < 6; i++) {
    if (i) Serial.print(':');
    if (mac[i] < 0x10) Serial.print('0');
    Serial.print(mac[i], HEX);
  }
  Serial.println();

  _eth.setHostname(cfg.hostname);

  if (cfg.useDhcp) {
    Serial.println(F("[Network] Using DHCP"));
    _eth.begin(mac);
  } else {
    IPAddress ip(cfg.staticIp[0], cfg.staticIp[1], cfg.staticIp[2], cfg.staticIp[3]);
    IPAddress gw(cfg.staticGw[0], cfg.staticGw[1], cfg.staticGw[2], cfg.staticGw[3]);
    IPAddress mask(cfg.staticMask[0], cfg.staticMask[1], cfg.staticMask[2], cfg.staticMask[3]);
    IPAddress dns(cfg.staticDns[0], cfg.staticDns[1], cfg.staticDns[2], cfg.staticDns[3]);
    Serial.print(F("[Network] Using static IP: "));
    Serial.println(ip);
    _eth.config(ip, gw, mask, dns);
    _eth.begin(mac);
  }

  // Non-blocking-ish wait with timeout for initial link, so a disconnected
  // cable at boot doesn't hang the whole board forever before other
  // subsystems (UI, breaker, sensing) get to run. Channels still start up
  // (sequenced) regardless of network state - power distribution is the
  // primary function and must not depend on network availability.
  uint32_t start = millis();
  while (!_eth.connected() && millis() - start < 5000) {
    delay(50);
  }

  if (_eth.connected()) {
    Serial.print(F("[Network] Link up, IP: "));
    Serial.println(_eth.localIP());
    _everLinked = true;
  } else {
    Serial.println(F("[Network] Link not yet up, will keep retrying in background"));
  }
}

void NetworkManager::update() {
  bool up = _eth.connected();
  if (up && !_everLinked) {
    Serial.print(F("[Network] Link up, IP: "));
    Serial.println(_eth.localIP());
    _everLinked = true;
  } else if (!up && _everLinked) {
    Serial.println(F("[Network] Link down"));
    _everLinked = false;
  }
}
