# Firmware verification — v0.1.0-beta

Public version: v0.1.0-beta. Development revision V5.9.85 plus automatic battery status. This record describes the final clean export of the owner-tested source with restored original artwork.

## Build configuration

- Target: Elecrow CrowPanel Advance 10.1 V1.3, ESP32-P4 pre-v3 chip variant, 32 MB PSRAM, 16 MiB flash, custom partition scheme.
- Arduino-ESP32 3.3.12, ESP-IDF v5.5.5, CPU configuration 360 MHz.
- Actual generated flash arguments: DIO, 80 MHz, 16 MB. The IDE FQBN reports QIO in the menu; use the image headers and generated arguments.
- Application size: 4,377,792 bytes (69.58% of the 6 MiB app partition), 1,913,664 bytes remaining.

## Actual flash layout

| Address | Component | Size (bytes) |
|---|---|---:|
| 0x2000 | ESP32-P4 bootloader | 21,488 |
| 0x8000 | Partition table | 3,072 |
| 0xE000 | boot_app0 / OTA data | 8,192 |
| 0x10000 | Application | 4,377,792 |

The merged image is exactly 16,777,216 bytes (16 MiB). Its base address is 0x0, not 0x10000. The original bootloader, partition table, OTA data and application match their respective byte ranges. All remaining bytes are erased-state padding (no private NVS or INT Disk contents).

**Flashing the merged image replaces the entire internal flash: existing settings and INT Disk files will be erased.**

## Verification

- ZIP CRC, ESP32-P4 bootloader/application segment checksums and appended SHA-256 digests passed.
- Binary partition table MD5 and CSV layout matched; ELF digest matched the application descriptor.
- All 130 directly matched artwork arrays in the previous owner-tested build are present byte-for-byte in the clean build, including the original boot logo.
- The automatic battery-status monitor strings are present; the owner confirmed that its icon appears automatically after boot. The 89 host regression groups passed for the source changes, including the delayed monitor, USB-only invalid readings, charging/in-use and low icons, fault-stop and manual alert eligibility.
- The final merged image SHA-256 is `e6d633e7aac3f3ad25e19d7b759f74aee2f788c626b3fefffefa78ce1dc5e49a`. The release filename is `CrOs-v0.1.0-beta-ESP32P4-16MB.bin`.

The clean rebuild contains no matched Linux/macOS/Windows home-directory diagnostic paths or the known development Wi-Fi SSID. The intentionally compiled default LoRa node name CrowPanel-Ollie is retained; change it in LoRa Settings. The original build ZIP, ELF, map and machine-specific build options are not distributed. A complete blank-flash first installation has not yet been independently tested; use the supported board only and back up before flashing. The final rebuild was inspected offline, not independently hardware-flashed.

See the [official ESP32-P4 esptool flashing guide](https://docs.espressif.com/projects/esptool/en/latest/esp32p4/esptool/flashing-firmware.html).
