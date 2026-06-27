#pragma once
// =============================================================================
// config.h - Hardware pinout, compile-time defaults, and tunable parameters
// Board: WIZNet W55RP20-EVB-Pico (RP2040 + W5500 SiP), Arduino core: arduino-pico
// =============================================================================
#include <Arduino.h>

// -----------------------------------------------------------------------------
// Firmware identity
// -----------------------------------------------------------------------------
#define FW_NAME            "pdb-firmware"
#define FW_VERSION         "1.0.0"
#define NUM_CHANNELS        4

// -----------------------------------------------------------------------------
// Pinout (per hardware spec)
// -----------------------------------------------------------------------------
// Channel enable outputs (drive MOSFET gate driver), active high
static const uint8_t PIN_CH_EN[NUM_CHANNELS]  = { 6, 7, 8, 9 };

// Per-channel status LEDs, active high
static const uint8_t PIN_CH_LED[NUM_CHANNELS] = { 2, 3, 4, 5 };

// General status LEDs (active high)
#define PIN_STATUS_1        13
#define PIN_STATUS_2        14

// User buttons (active low, internal pull-up enabled)
#define PIN_BTN_1           12
#define PIN_BTN_2           15

// Analog mux (74HC4051) select lines. SEL_2 is hardwired low -> only 4 of 8
// mux channels are reachable (mux inputs 0-3), which is exactly what we need
// for 4 current-sense channels.
#define PIN_SEL_0           10
#define PIN_SEL_1           11

// Amplified current sense (100mOhm shunt, 20x gain), multiplexed across
// channels via the 74HC4051. Single shared ADC input.
#define PIN_CURRENT_SENSE    27   // ADC1

// Input voltage sense, resistive divider 1/10
#define PIN_VSENSE_1         26   // ADC0 - Input 1
#define PIN_VSENSE_2         28   // ADC2 - Input 2

// -----------------------------------------------------------------------------
// ADC / analog front-end characteristics
// -----------------------------------------------------------------------------
#define ADC_VREF_VOLTS              3.3f
#define ADC_RESOLUTION_BITS         12
#define ADC_MAX_COUNTS              ((1 << ADC_RESOLUTION_BITS) - 1)

// Current sense: shunt 100mOhm, amplifier gain 20x.
// V_adc = I * R_shunt * Gain  =>  I = V_adc / (R_shunt * Gain)
#define CURRENT_SHUNT_OHMS          0.100f
#define CURRENT_SENSE_GAIN          20.0f
#define CURRENT_SENSE_VOLTS_PER_AMP (CURRENT_SHUNT_OHMS * CURRENT_SENSE_GAIN) // 2.0 V/A

// Voltage sense divider ratio (1/10 means Vin = Vadc * 10)
#define VOLTAGE_DIVIDER_RATIO       10.0f

// Mux settle time before sampling (74HC4051 channel switch + amplifier
// settling). Conservative value, tune down once measured on hardware.
#define MUX_SETTLE_US               50

// Number of ADC samples averaged per reading (oversampling for noise reduction)
#define ADC_OVERSAMPLE_COUNT        8

// -----------------------------------------------------------------------------
// Channel default configuration (compile-time defaults; can be overridden at
// runtime via MQTT and persisted to flash - see Persistence.h)
// -----------------------------------------------------------------------------
struct ChannelDefaults {
  bool    defaultOn;        // power-on state: true = enabled by default
  float   currentLimitA;    // soft breaker trip threshold, Amps
};

// Adjust these to match your actual load expectations per channel.
static const ChannelDefaults CHANNEL_DEFAULTS[NUM_CHANNELS] = {
  /* CH1 */ { true,  3.0f },
  /* CH2 */ { true,  3.0f },
  /* CH3 */ { false, 2.0f },
  /* CH4 */ { false, 2.0f },
};

// Absolute hard ceiling - no matter what a user/MQTT config requests, the
// soft breaker can never be configured above this. Acts as a sanity backstop
// against bad config (e.g. derived from wiring/MOSFET/PCB trace ratings).
#define CURRENT_LIMIT_ABS_MAX_A     8.0f
#define CURRENT_LIMIT_ABS_MIN_A     0.2f

// -----------------------------------------------------------------------------
// Soft circuit breaker behavior
// -----------------------------------------------------------------------------
// To avoid nuisance trips from inrush/transients, the breaker requires the
// over-current condition to persist for OC_DEBOUNCE_MS before tripping.
#define OC_DEBOUNCE_MS              150

// Once tripped, channel output latches OFF until explicitly reset via
// button or MQTT (per requirements: latch-off, no auto-retry).
// Channels also fault-latch if no plausible current reading is obtainable
// (e.g. ADC fault) -- handled defensively, see ChannelManager.

// -----------------------------------------------------------------------------
// Sequenced startup (avoid simultaneous inrush of multiple channels)
// -----------------------------------------------------------------------------
#define STARTUP_SEQUENCE_DELAY_MS   400   // delay between enabling successive channels
#define STARTUP_SETTLE_MS           250   // time after enabling a channel before
                                            // current limit enforcement begins
                                            // (allow inrush to decay)

// -----------------------------------------------------------------------------
// Input voltage / power detect thresholds
// -----------------------------------------------------------------------------
#define INPUT_PRESENT_THRESHOLD_V   8.0f   // below this, input considered "absent"
#define INPUT_NOMINAL_LOW_V         10.5f  // below this (but present), "low voltage" warning
#define INPUT_NOMINAL_HIGH_V        15.0f  // above this, "over voltage" warning
#define INPUT_SENSE_PERIOD_MS       500

// -----------------------------------------------------------------------------
// Current sense sampling period (per channel, round-robin across mux)
// -----------------------------------------------------------------------------
#define CURRENT_SENSE_PERIOD_MS     20    // one channel sampled every period;
                                            // full 4-channel sweep every 80ms

// -----------------------------------------------------------------------------
// Button handling
// -----------------------------------------------------------------------------
#define BUTTON_DEBOUNCE_MS          30
#define BUTTON_LONGPRESS_MS         1500

// -----------------------------------------------------------------------------
// Status LED patterns (timing base, ms)
// -----------------------------------------------------------------------------
#define STATUS_BLINK_FAST_MS        150
#define STATUS_BLINK_SLOW_MS        600

// -----------------------------------------------------------------------------
// Network defaults (overridable via persisted config / build flags)
// -----------------------------------------------------------------------------
#define NET_USE_DHCP_DEFAULT        true
#define NET_HOSTNAME_DEFAULT        "pdb-board"

// MAC address - W55RP20 SiP does not have a factory-burned MAC visible to
// Arduino in the same way some EVBs do; define a locally-administered MAC.
// IMPORTANT: change the last 3 bytes to be unique per physical board if you
// deploy more than one, to avoid IP/ARP conflicts on the same network.
static const uint8_t NET_MAC_DEFAULT[6] = { 0x02, 0x55, 0x52, 0x50, 0x20, 0x01 };

// -----------------------------------------------------------------------------
// MQTT defaults (overridable via persisted config)
// -----------------------------------------------------------------------------
#define MQTT_BROKER_HOST_DEFAULT    "mqtt.example.local"
#define MQTT_BROKER_PORT_DEFAULT    8883
#define MQTT_CLIENT_ID_PREFIX       "pdb-"
#define MQTT_KEEPALIVE_SEC          30
#define MQTT_RECONNECT_MIN_MS       2000
#define MQTT_RECONNECT_MAX_MS       60000
#define MQTT_TLS_CONNECT_TIMEOUT_MS 15000

// Topic layout (base prefix is configurable; defaults below)
// <base>/status            (retained, JSON) - board-level status, published periodically + on change
// <base>/chN/status        (retained, JSON) - per-channel status, published on change
// <base>/chN/set           (subscribe)      - payload: "on" | "off" | "reset"
// <base>/chN/config/set    (subscribe)      - JSON: {"defaultOn":bool,"currentLimitA":float}
// <base>/availability      (retained)       - "online" / "offline" (LWT)
#define MQTT_TOPIC_BASE_DEFAULT     "pdb"

// Default CA certificate (PEM). Replace with your actual broker's CA root.
// This is a placeholder; the real cert MUST be supplied (build flag, or
// overwritten in Persistence-stored config) before deploying to production.
static const char DEFAULT_ROOT_CA[] PROGMEM = R"EOF(
-----BEGIN CERTIFICATE-----
REPLACE_THIS_WITH_YOUR_ACTUAL_BROKER_ROOT_CA_CERTIFICATE_PEM_BLOCK
-----END CERTIFICATE-----
)EOF";
