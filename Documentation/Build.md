# Build configuration (development V5.9.85)

Open Firmware/CrOs/CrOs.ino in Arduino IDE, keeping all sketch headers and the recursive src/ folder together. This is the real uploaded source, not a test fixture. The original owner-approved artwork is restored. The sketch and folder filenames have been changed to CrOs. The original supplied firmware files are unchanged except for CrOs.ino and CrowBattery.h, which implement the tested automatic top-bar battery status.

## Target

- CrowPanel Advance 10.1-inch, development hardware V1.3, ESP32-P4 with 32 MB PSRAM and 16 MB flash.
- EK79007 display over MIPI-DSI; resolution 1024 × 600.
- GT911 touch, I²C SDA 45 / SCL 46, from the supplied board configuration.
- Arduino-ESP32 core 3.3.12 is confirmed from the exported build; the embedded IDF version is v5.5.5. ESP32_Display_Panel 2.0.0 was reported during development. The supplied lv_conf.h identifies the LVGL v9.1.0 configuration. The exact remaining external library versions still need confirmation.

## Libraries

The source uses Arduino-ESP32/ESP-IDF facilities and external libraries including ESP32_Display_Panel, LVGL, RadioLib, ESP8266Audio (for MP3), JPEGDEC, PNGdec and LibSSH-ESP32. The source also includes the panel configuration headers; apply them to the panel library according to the tested installation. Exact dependency installation paths/versions and any ESP32-C6 hosted-connectivity requirements must be recorded from the working development installation before marking this release reproducible.

The uploaded sketch enables MP3, JPEG, PNG, SSH and hosted BLE HID. These settings have been retained. The Lua and DOOM engine sources are vendored under src/; do not substitute random versions.

## Public build: anonymise local diagnostic paths

On Linux, from the CrOs sketch directory, create a local-only `build_opt.h` to map the home-directory prefix out of compiled diagnostic strings:

```bash
printf '%s\n' "-ffile-prefix-map=$HOME=/build" > build_opt.h
```

If the file already exists, append the flag instead of overwriting existing options. Arduino-ESP32 3.3.12 reads this file as a compiler response file for C and C++ compilation. Do not add the local file to Git; it contains a machine-specific path. Recompile from the new sketch directory and export the binaries. If cached compiler objects retain old paths, use a clean rebuild (Arduino CLI `compile --clean`). Inspect the exported binary again for local paths; this compiler flag is not a substitute for final inspection. The final clean rebuild removed the cached Arduino core diagnostic path. In Arduino IDE 2, close the IDE, add the same flag to the `compiler.c.extra_flags` and `compiler.cpp.extra_flags` settings in `platform.local.txt` next to the ESP32 core 3.3.12 `platform.txt` (preserve existing flags), and rename the local Arduino build cache to a backup before rebuilding. The normal Linux cache location is `~/.cache/arduino`; custom configurations may differ. Alternatively, to force a fresh build and apply the flag directly to C and C++ compilation, run the following from the CrOs sketch directory with the same Arduino CLI configuration and installed libraries as the IDE:

```bash
arduino-cli compile --clean --export-binaries \
  --fqbn 'esp32:esp32:esp32p4:UploadSpeed=921600,USBMode=default,CDCOnBoot=default,MSCOnBoot=default,DFUOnBoot=default,UploadMode=default,FlashFreq=80,FlashMode=qio,FlashSize=16M,PartitionScheme=custom,DebugLevel=none,PSRAM=enabled,EraseFlash=none,JTAGAdapter=default,ChipVariant=prev3' \
  --build-property "compiler.c.extra_flags=-ffile-prefix-map=$HOME=/build" \
  --build-property "compiler.cpp.extra_flags=-ffile-prefix-map=$HOME=/build" \
  .
```

If the existing local CLI config already has extra compiler flags, preserve them when adding the path-remapping option. The final build still needs to be inspected and tested before publication.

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

See [firmware candidate verification](Firmware-Candidate.md) for the latest tested build, confirmed offsets, partition table and image integrity checks. The final exported build passed the diagnostic path inspection.

## Validation

The source was reviewed against the V5.9.85 regression fixture and real Lua host tests. All 89 regression groups passed both with the supplied snapshot and with the public artwork variant. A host simulator cannot validate MIPI-DSI, I²C electrical behaviour or a firmware image on actual hardware. The final source with restored artwork and automatic battery status passed all 89 groups; the owner confirmed the battery icon appeared automatically on the CrowPanel. The final clean build was verified offline; it is based on the owner-tested source. A separate blank-flash installation and broader hardware regression pass remain outstanding.
