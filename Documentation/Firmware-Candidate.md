# Firmware candidate verification

Development revision V5.9.85 — pre-release verification only. Planned public version: v0.1.0-beta. The owner exported the public-artwork sketch before the Arduino sketch folder was renamed to CrOs. The rename changed no firmware file contents.

## Build configuration observed in the export

- Board: ESP32-P4, chip variant pre-v3, 16 MiB flash, PSRAM enabled, custom partition scheme, 80 MHz flash setting.
- Arduino-ESP32 3.3.12; embedded ESP-IDF v5.5.5; CPU configuration 360 MHz.
- The Arduino FQBN reports QIO in its menu selection, but the actual generated flash arguments and image headers use DIO. Use the generated image/arguments rather than trying to override the mode.
- Application size: 4,373,456 bytes (69.51% of the 6 MiB application partition); 1,918,000 bytes remaining.

## Actual generated flash layout

| Address | Component | Size (bytes) |
|---|---|---:|
| 0x2000 | ESP32-P4 bootloader | 21,488 |
| 0x8000 | Partition table | 3,072 |
| 0xE000 | boot_app0 / OTA data | 8,192 |
| 0x10000 | Application | 4,373,456 |

The merged export is 16,777,216 bytes (16 MiB), and its base address is 0x0. Every component matches its corresponding byte range in that image. The remaining flash bytes are erased-state padding. This is a **full internal flash replacement**, not an application-only update. Existing settings and INT Disk contents will be lost. It does not carry private NVS or internal filesystem data.

## Offline verification

- ZIP CRC checks passed.
- Bootloader and application image checksums and appended SHA-256 digests matched.
- The binary partition table MD5 matched, and its geometry matches the source partitions.csv.
- The application descriptor's ELF SHA-256 matched the exported ELF.
- All 61 linked replacement-art arrays (including the boot wordmark) matched the public-release source. Nine additional unused replacement arrays were not linked into the application; no replaced private arrays were found.
- Candidate merged image SHA-256 (not a released asset):
  `58fc07a77929763f9cf0bc9e1c88c0ca49bed634afefe155fcf9543aeaa4cd67`

This establishes the candidate's offline consistency, not that the panel, touch, networking or first-time blank-flash initialization have been tested. The raw build archive contains debug artifacts and local diagnostic source paths; it is not being published. The owner subsequently confirmed testing the candidate on the CrowPanel, but reported that the boot screen and icons are not correct. The owner requested a rebuild with anonymised source paths. The current candidate will not be distributed; review the final artwork and revalidate the rebuilt firmware before tagging or distributing a release.

See the [official ESP32-P4 esptool flashing guide](https://docs.espressif.com/projects/esptool/en/latest/esp32p4/esptool/flashing-firmware.html) for the serial flashing tool.
