# Build configuration (development V5.9.85)

Open Firmware/CrOs/CrOs.ino in Arduino IDE, keeping all sketch headers and the recursive src/ folder together. This is the real uploaded source, not a test fixture. The public variant differs only in its original replacement art assets.

## Target

- CrowPanel Advance 10.1-inch, development hardware V1.3, ESP32-P4 with 32 MB PSRAM and 16 MB flash.
- EK79007 display over MIPI-DSI; resolution 1024 × 600.
- GT911 touch, I²C SDA 45 / SCL 46, from the supplied board configuration.
- Arduino-ESP32 core 3.3.12 is confirmed from the exported build; the embedded IDF version is v5.5.5. ESP32_Display_Panel 2.0.0 was reported during development. The supplied lv_conf.h identifies the LVGL v9.1.0 configuration. The exact remaining external library versions still need confirmation.

## Libraries

The source uses Arduino-ESP32/ESP-IDF facilities and external libraries including ESP32_Display_Panel, LVGL, RadioLib, ESP8266Audio (for MP3), JPEGDEC, PNGdec and LibSSH-ESP32. The source also includes the panel configuration headers; apply them to the panel library according to the tested installation. Exact dependency installation paths/versions and any ESP32-C6 hosted-connectivity requirements must be recorded from the working development installation before marking this release reproducible.

The uploaded sketch enables MP3, JPEG, PNG, SSH and hosted BLE HID. These settings have been retained. The Lua and DOOM engine sources are vendored under src/; do not substitute random versions.

## Flash partition layout

The supplied custom partitions.csv describes the full 16 MB device:

| Partition | Offset | Size |
|---|---:|---:|
| nvs | 0x9000 | 0x5000 |
| otadata | 0xE000 | 0x2000 |
| app0 | 0x10000 | 0x600000 (6 MiB) |
| spiffs (data partition label) | 0x610000 | 0x9E0000 |
| coredump | 0xFF0000 | 0x10000 |

Use the tested custom partition scheme rather than choosing a generic 3 MB app scheme. The partition label does not by itself determine the filesystem format. Changing partitions can destroy data, so back up the device before modifying them.

The owner has exported a compiled public-artwork candidate. See [firmware candidate verification](Firmware-Candidate.md) for the confirmed bootloader and partition-table offsets, image integrity checks and Arduino board options. Actual hardware validation is still required before publishing an installable release.

## Validation

The source was reviewed against the V5.9.85 regression fixture and real Lua host tests. All 89 regression groups passed both with the supplied snapshot and with the public artwork variant. A host simulator cannot validate MIPI-DSI, I²C electrical behaviour or a firmware image on actual hardware. The public artwork variant has now compiled; the candidate image has passed file-level integrity checks. Test the exact candidate on the target CrowPanel before releasing.
