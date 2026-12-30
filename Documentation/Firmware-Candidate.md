# Firmware candidate verification

Planned public version: v0.1.0-beta. Development revision V5.9.85 plus automatic battery status. This record describes the owner-tested candidate with restored original artwork, not a publicly approved binary.

## Build configuration

- Target: Elecrow CrowPanel Advance 10.1 V1.3, ESP32-P4 pre-v3 chip variant, 32 MB PSRAM, 16 MiB flash, custom partition scheme.
- Arduino-ESP32 3.3.12, ESP-IDF v5.5.5, CPU configuration 360 MHz.
- Actual generated flash arguments: DIO, 80 MHz, 16 MB. The IDE FQBN reports QIO in the menu; use the image headers and generated arguments.
- Application size: 4,377,808 bytes (69.58% of the 6 MiB app partition), 1,913,648 bytes remaining.

## Actual flash layout

| Address | Component | Size (bytes) |
|---|---|---:|
| 0x2000 | ESP32-P4 bootloader | 21,488 |
| 0x8000 | Partition table | 3,072 |
| 0xE000 | boot_app0 / OTA data | 8,192 |
| 0x10000 | Application | 4,377,808 |

The merged image is exactly 16,777,216 bytes (16 MiB). Its base address is 0x0, not 0x10000. The original bootloader, partition table, OTA data and application match their respective byte ranges. All remaining bytes are erased-state padding (no private NVS or INT Disk contents).

**Flashing the merged image replaces the entire internal flash: existing settings and INT Disk files will be erased.**

## Verification

- ZIP CRC, ESP32-P4 bootloader/application segment checksums and appended SHA-256 digests passed.
- Binary partition table MD5 and CSV layout matched; ELF digest matched the application descriptor.
- Seventy linked original artwork arrays matched the supplied source; nine unused arrays were not linked into the application.
- The automatic battery-status monitor strings are present; the owner confirmed that its icon appears automatically after boot. The 89 host regression groups passed for the source changes, including the delayed monitor, USB-only invalid readings, charging/in-use and low icons, fault-stop and manual alert eligibility.
- The actual tested merged candidate SHA-256 is `fbf13a3cf5253ad622c7a8c652c03e391cc64e4662115ebe950151540a39978e`.

The owner requested removal of all local diagnostic paths. One core path remains, likely from a cached object, so this candidate will not be uploaded as a release asset. The original build archive also contains debug artifacts and is not distributed. The final clean rebuild will need new checksums. A complete blank-flash first installation has not yet been independently tested; use the supported board only and back up before flashing.

See the [official ESP32-P4 esptool flashing guide](https://docs.espressif.com/projects/esptool/en/latest/esp32p4/esptool/flashing-firmware.html).
