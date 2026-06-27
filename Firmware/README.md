# 12V Power Distribution Board — Firmware

Arduino firmware for a custom 4-channel 12V power distribution board built
around the **WIZnet W55RP20-EVB-Pico** (RP2040 + W5500 SiP).

---

## 1. Toolchain setup

1. Install **Arduino IDE 2.x**.
2. Install the **arduino-pico** core (Earle Philhower):
   `File → Preferences → Additional Boards Manager URLs`, add:
   `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
   Then `Tools → Board → Boards Manager`, search "Raspberry Pi Pico/RP2040",
   install.
3. Select the board: `Tools → Board → Raspberry Pi RP2040 Boards →
   WIZnet W55RP20-EVB-Pico`.
4. Install the one external library via Library Manager:
   - **PubSubClient** (Nick O'Leary)

   Everything else (`W5500lwIP`, `BearSSL::WiFiClientSecure`, `LittleFS`,
   `WiFiNTP`) ships inside the arduino-pico core — no separate install.
5. Under `Tools`, set a **Flash Size** option that reserves space for a
   filesystem (e.g. "2MB (Sketch 1MB, FS 1MB)") — LittleFS is used for
   persisted config and the TLS root CA certificate. Without a reserved FS
   partition, `LittleFS.begin()` will fail and the board falls back to
   RAM-only (non-persisted) config every boot.

Open `PowerDistributionBoard.ino` and upload.

---

## 2. First-time provisioning (do this before expecting MQTT to connect)

MQTTS needs a CA certificate and broker credentials before it can connect —
and those are deployment secrets, not something to hardcode per-board or
push over the MQTT channel itself (you can't configure the secure channel
*using* the secure channel). Provisioning is done over **USB serial**
instead, which inherently requires physical/local access to the board.

Open a serial terminal at **115200 baud** and type `help`. Key commands:

```
set-mqtt-host  mqtt.example.com
set-mqtt-port  8883
set-mqtt-user  myuser
set-mqtt-pass  mypassword
set-topic-base pdb

cert-begin
-----BEGIN CERTIFICATE-----
... paste your broker's CA root PEM here ...
-----END CERTIFICATE-----
cert-end

reboot
```

Run `status` any time to see the current configuration and confirm whether
a certificate is stored. `factory-reset yes` wipes everything (config +
cert) back to the compile-time defaults in `config.h`.

> **Note on the certificate:** `config.h` contains a `DEFAULT_ROOT_CA`
> placeholder that will NOT validate anything until replaced — either edit
> it directly and reflash, or (recommended) leave it as-is and provision the
> real cert via `cert-begin`/`cert-end` instead, so the secret isn't baked
> into firmware you might share or version-control.

---

## 3. Hardware / pinout assumptions

| Signal              | GPIO     | Notes                                          |
|---------------------|----------|--------------------------------------------------|
| LED_1..4            | 2–5      | Active-high, per-channel output indicator      |
| STATUS_1, STATUS_2  | 13, 14   | Active-high, general status (see §5)           |
| Power LED           | —        | Hardwired to 12V, not driven by firmware        |
| BTN_1, BTN_2        | 12, 15   | Active-low, internal pull-up enabled in firmware |
| SEL_0, SEL_1        | 10, 11   | 74HC4051 mux select (SEL_2 hardwired to GND)   |
| CH1_EN..CH4_EN      | 6–9      | Active-high, MOSFET output enables             |
| C_SENS              | 27 (ADC1)| Muxed, amplified current sense (100mΩ × 20×)   |
| VSNS_1              | 26 (ADC0)| Input 1 voltage sense (1/10 divider)           |
| VSNS_2              | 28 (ADC2)| Input 2 voltage sense (1/10 divider)           |

All of the above are defined in one place — `config.h` — if your final PCB
revision changes any assignment, that's the only file you need to touch.

**Things this firmware assumes about the analog front-end** that you should
verify against your actual schematic/BOM before trusting the current/voltage
numbers it reports:
- Current sense: 100 mΩ shunt, 20× amplifier gain → 2.0 V per Amp at the ADC.
- Voltage sense: 1/10 resistive divider on both inputs.
- `MUX_SETTLE_US` (50 µs) is a conservative placeholder for the 74HC4051
  channel-switch + amplifier settling time. **Verify on real hardware** —
  if your amplifier has a slow op-amp or large gain-setting resistors, this
  may need to be increased, or current readings during/just-after a mux
  switch could be slightly stale.

---

## 4. Functional behavior

### Sequenced startup
Channels configured `defaultOn = true` are enabled one at a time, spaced by
`STARTUP_SEQUENCE_DELAY_MS` (400 ms default), to avoid simultaneous inrush
across multiple channels at power-up. Each channel also gets an individual
`STARTUP_SETTLE_MS` (250 ms) grace period after being enabled, during which
the soft breaker won't trip — this absorbs the load's own inrush. Channels
turned on later (via button/MQTT, outside the boot sequence) skip the boot
queue but still get the same settle grace period.

### Soft circuit breaker
Per-channel current limit (configurable, see §6). If current exceeds the
limit continuously for `OC_DEBOUNCE_MS` (150 ms default — long enough to
reject brief transients, short enough to protect hardware), the channel
**latches off**. It does **not** auto-retry. Reset requires an explicit
action:
- MQTT: publish `reset` to `<base>/chN/set`, or anything to
  `<base>/reset_all/set`
- Button: see below

There's also a hard absolute ceiling (`CURRENT_LIMIT_ABS_MIN/MAX_A` in
`config.h`) that no configured limit — compile-time or runtime — can exceed,
as a backstop against a bad config value being pushed accidentally.

### Button UI (BTN_1, BTN_2)
- **BTN_1 short press** — cycle the selected channel (1→2→3→4→1...)
- **BTN_2 short press** — toggle the selected channel on/off
- **BTN_2 long press** (1.5 s) — reset the selected channel if tripped,
  otherwise reset *all* tripped channels
- **BTN_1 long press** (1.5 s) — reset all tripped channels, regardless of
  selection

The board currently has no display to show *which* channel is selected
beyond the per-channel LEDs (which show on/off, not "selected"). If you want
visual feedback for the selected channel distinct from its on/off state,
that's a straightforward addition (e.g. briefly flash the selected channel's
LED on `SELECT_NEXT`) — flagged here as a possible follow-up rather than
implemented speculatively.

### Status LEDs
- **STATUS_1** (network/MQTT): off = no link; slow blink = link up, MQTT not
  connected; solid = MQTT connected.
- **STATUS_2** (faults): off = nominal; fast blink = at least one channel
  tripped; solid = both inputs are in a non-nominal voltage state
  simultaneously (note: *one* input being absent/low while the other is
  nominal is treated as normal redundant-supply operation, not a fault).

### MQTTS
- TLS via `BearSSL::WiFiClientSecure` with CA root validation
  (`setCACert`) — there's no insecure-fallback path; if no certificate is
  stored, the firmware deliberately refuses to attempt any MQTT connection
  rather than connecting without server validation.
- **Important — clock sync:** BearSSL validates certificate `notBefore` /
  `notAfter` dates, and the RP2040 has no battery-backed RTC (time starts at
  the epoch every boot). Firmware syncs the clock via NTP (`pool.ntp.org` /
  `time.nist.gov`) immediately after the ethernet link comes up, and MQTT
  will not attempt to connect until that sync succeeds. If your network has
  no internet access (fully air-gapped LAN), point `TimeSync.cpp`'s NTP
  servers at a local NTP server instead, or the MQTTS connection will never
  succeed.
- User/password auth, Last-Will-and-Testament (`<base>/availability` =
  `offline` if the connection drops uncleanly).
- Reconnects with exponential backoff (2 s → 60 s cap) if disconnected.

#### Topics (base prefix defaults to `pdb`, set via console)
| Topic                          | Direction | Payload                                            |
|--------------------------------|-----------|------------------------------------------------------|
| `pdb/availability`              | pub, retained | `online` / `offline` (LWT)                    |
| `pdb/status`                    | pub, retained | JSON board status, every 10s (heartbeat)      |
| `pdb/chN/status`                | pub, retained | JSON per-channel status, on change            |
| `pdb/chN/set`                    | sub       | `on` \| `off` \| `reset`                           |
| `pdb/chN/config/set`             | sub       | `{"defaultOn":bool,"currentLimitA":float}`         |
| `pdb/reset_all/set`              | sub       | any payload → reset all tripped channels           |

Channel config changes pushed via `config/set` persist to flash immediately
(survive reboot/power-cycle) and take effect immediately — no reboot needed
for these (unlike network/MQTT broker settings, which do require a reboot).

---

## 5. Configuration reference

| Layer                        | Where                              | Survives reboot? |
|-------------------------------|-------------------------------------|-------------------|
| Compile-time factory defaults | `config.h`                          | n/a (baked in)    |
| Runtime channel config        | MQTT `config/set` topic             | yes (LittleFS)    |
| Runtime network/MQTT broker config | USB serial console              | yes (LittleFS)    |
| Root CA certificate           | USB serial console (`cert-begin`)   | yes (LittleFS)    |

`factory-reset yes` (serial console) wipes the runtime layers back to
compile-time defaults, including erasing the stored certificate.

---

## 6. Known simplifications / things to verify on real hardware

- **MAC address**: the W55RP20 SiP doesn't expose a factory-burned MAC the
  way some other boards do. `config.h` defines a locally-administered
  placeholder MAC. **If you build more than one board, change the last 3
  bytes per physical unit** or you'll get ARP/IP conflicts on the same
  network.
- **Mux settle time** (`MUX_SETTLE_US`) and the **current-sense scale
  factor** (`CURRENT_SHUNT_OHMS` / `CURRENT_SENSE_GAIN`) are taken directly
  from your stated hardware spec, but haven't been measured against a real
  board — verify the reported Amp values against a bench multimeter once
  hardware is in hand, and adjust `MUX_SETTLE_US` if you see any settling
  artifacts after a channel switch.
- **JSON parsing** for `config/set` is a minimal hand-rolled parser (not a
  general JSON library), sufficient for the two flat scalar fields used
  today. If you extend the config schema with nested objects or arrays,
  switch to ArduinoJson rather than extending the hand-rolled parser.
- This firmware does not implement OTA updates; reflashing requires USB.
