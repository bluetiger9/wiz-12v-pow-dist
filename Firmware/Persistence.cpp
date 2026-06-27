// =============================================================================
// Persistence.cpp
// =============================================================================
#include "Persistence.h"
#include <LittleFS.h>

namespace {
  constexpr uint32_t CFG_MAGIC   = 0x50444231; // "PDB1"
  constexpr uint32_t CFG_VERSION = 1;
  const char *CFG_PATH      = "/config.bin";
  const char *CFG_TMP_PATH  = "/config.bin.tmp";
  const char *CACERT_PATH     = "/cacert.pem";
  const char *CACERT_TMP_PATH = "/cacert.pem.tmp";

  void applyFactoryDefaults(PersistedConfig &out) {
    out.magic   = CFG_MAGIC;
    out.version = CFG_VERSION;

    for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
      out.channels[i].defaultOn     = CHANNEL_DEFAULTS[i].defaultOn;
      out.channels[i].currentLimitA = CHANNEL_DEFAULTS[i].currentLimitA;
    }

    out.network.useDhcp = NET_USE_DHCP_DEFAULT;
    memcpy(out.network.mac, NET_MAC_DEFAULT, 6);
    out.network.staticIp[0]   = 192; out.network.staticIp[1]   = 168;
    out.network.staticIp[2]   = 1;   out.network.staticIp[3]   = 100;
    out.network.staticGw[0]   = 192; out.network.staticGw[1]   = 168;
    out.network.staticGw[2]   = 1;   out.network.staticGw[3]   = 1;
    out.network.staticMask[0] = 255; out.network.staticMask[1] = 255;
    out.network.staticMask[2] = 255; out.network.staticMask[3] = 0;
    out.network.staticDns[0]  = 192; out.network.staticDns[1]  = 168;
    out.network.staticDns[2]  = 1;   out.network.staticDns[3]  = 1;
    strncpy(out.network.hostname, NET_HOSTNAME_DEFAULT, sizeof(out.network.hostname) - 1);
    out.network.hostname[sizeof(out.network.hostname) - 1] = '\0';

    strncpy(out.mqtt.host, MQTT_BROKER_HOST_DEFAULT, sizeof(out.mqtt.host) - 1);
    out.mqtt.host[sizeof(out.mqtt.host) - 1] = '\0';
    out.mqtt.port = MQTT_BROKER_PORT_DEFAULT;
    out.mqtt.username[0] = '\0';
    out.mqtt.password[0] = '\0';
    strncpy(out.mqtt.topicBase, MQTT_TOPIC_BASE_DEFAULT, sizeof(out.mqtt.topicBase) - 1);
    out.mqtt.topicBase[sizeof(out.mqtt.topicBase) - 1] = '\0';
  }

  bool writeFileAtomic(const char *finalPath, const char *tmpPath,
                        const uint8_t *data, size_t len) {
    File f = LittleFS.open(tmpPath, "w");
    if (!f) return false;
    size_t written = f.write(data, len);
    f.close();
    if (written != len) {
      LittleFS.remove(tmpPath);
      return false;
    }
    // Replace final file with the freshly-written temp file.
    LittleFS.remove(finalPath);
    return LittleFS.rename(tmpPath, finalPath);
  }
}

namespace Persistence {

bool begin(PersistedConfig &out) {
  if (!LittleFS.begin()) {
    Serial.println(F("[Persistence] LittleFS mount failed, formatting..."));
    if (!LittleFS.format() || !LittleFS.begin()) {
      Serial.println(F("[Persistence] LittleFS format/mount failed - using RAM-only defaults"));
      applyFactoryDefaults(out);
      return false;
    }
  }

  File f = LittleFS.open(CFG_PATH, "r");
  if (f) {
    PersistedConfig loaded;
    size_t n = f.read(reinterpret_cast<uint8_t *>(&loaded), sizeof(loaded));
    f.close();
    if (n == sizeof(loaded) && loaded.magic == CFG_MAGIC && loaded.version == CFG_VERSION) {
      out = loaded;
      Serial.println(F("[Persistence] Loaded config from flash"));
      return true;
    }
    Serial.println(F("[Persistence] Stored config invalid/incompatible, resetting to defaults"));
  } else {
    Serial.println(F("[Persistence] No stored config found, writing factory defaults"));
  }

  applyFactoryDefaults(out);
  save(out);
  return true;
}

bool save(const PersistedConfig &cfg) {
  bool ok = writeFileAtomic(CFG_PATH, CFG_TMP_PATH,
                             reinterpret_cast<const uint8_t *>(&cfg), sizeof(cfg));
  if (!ok) Serial.println(F("[Persistence] ERROR: failed to save config"));
  return ok;
}

bool loadRootCA(String &outPem) {
  File f = LittleFS.open(CACERT_PATH, "r");
  if (!f) return false;
  outPem.reserve(f.size() + 1);
  outPem = "";
  while (f.available()) {
    outPem += static_cast<char>(f.read());
  }
  f.close();
  return outPem.length() > 0;
}

bool saveRootCA(const String &pem) {
  bool ok = writeFileAtomic(CACERT_PATH, CACERT_TMP_PATH,
                             reinterpret_cast<const uint8_t *>(pem.c_str()), pem.length());
  if (!ok) Serial.println(F("[Persistence] ERROR: failed to save root CA"));
  return ok;
}

void resetToFactoryDefaults(PersistedConfig &out, bool eraseCert) {
  applyFactoryDefaults(out);
  save(out);
  if (eraseCert) {
    LittleFS.remove(CACERT_PATH);
  }
  Serial.println(F("[Persistence] Reset to factory defaults"));
}

} // namespace Persistence
