#pragma once
// =============================================================================
// Persistence.h - Runtime-configurable settings, persisted to LittleFS flash.
//
// Compile-time values in config.h are used as the factory-default fallback.
// Anything saved here overrides those defaults after first MQTT config write,
// and survives reboot/power-cycle.
// =============================================================================
#include <Arduino.h>
#include "config.h"

struct ChannelRuntimeConfig {
  bool  defaultOn;
  float currentLimitA;
};

struct NetworkRuntimeConfig {
  bool    useDhcp;
  uint8_t mac[6];
  // Static IP fields (only used if useDhcp == false)
  uint8_t staticIp[4];
  uint8_t staticGw[4];
  uint8_t staticMask[4];
  uint8_t staticDns[4];
  char    hostname[32];
};

struct MqttRuntimeConfig {
  char     host[64];
  uint16_t port;
  char     username[32];
  char     password[32];
  char     topicBase[32];
  // Root CA is stored as a separate file (can be large), see Persistence.cpp
};

// Aggregate persisted configuration, loaded once at boot into RAM and only
// re-written to flash on explicit change (to limit flash wear).
struct PersistedConfig {
  uint32_t              magic;     // sanity marker
  uint32_t              version;   // schema version, for future migrations
  ChannelRuntimeConfig   channels[NUM_CHANNELS];
  NetworkRuntimeConfig   network;
  MqttRuntimeConfig      mqtt;
};

namespace Persistence {

// Mounts LittleFS, loads config from flash if present & valid, otherwise
// populates `out` with compile-time defaults (and writes them out so the
// filesystem always has a valid config after first boot).
bool begin(PersistedConfig &out);

// Persists the full config struct to flash (atomic-ish: write to temp file,
// then rename, to avoid corruption on power loss mid-write).
bool save(const PersistedConfig &cfg);

// Root CA certificate is stored separately as a raw PEM file since it can be
// a few KB; avoids bloating the fixed-size config struct.
bool loadRootCA(String &outPem);
bool saveRootCA(const String &pem);

// Resets persisted config back to compile-time factory defaults (does not
// touch the root CA file unless eraseCert is true).
void resetToFactoryDefaults(PersistedConfig &out, bool eraseCert = false);

} // namespace Persistence
