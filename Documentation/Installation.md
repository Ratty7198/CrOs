# Installing CroS

## Current status

The first public beta (v0.1.0-beta) contains the tested automatic battery-status fix and the original CrOs artwork. The final clean rebuilt image passed offline verification. Check [GitHub Releases](https://github.com/Ratty7198/CrOs/releases) for the verified firmware asset and compare it against the SHA-256 in [firmware verification](Firmware-Candidate.md). Do not flash a different build using this checksum.

## First installation

**Warning: a merged 16 MiB image erases all internal flash, including INT Disk files, saved accounts and settings. Back up first.** Only use it on the supported CrowPanel Advance 10.1 V1.3 ESP32-P4, 16 MiB flash/32 MB PSRAM. Other board revisions are unverified.

1. Download the merged `.bin` and accompanying SHA-256 checksum from GitHub Releases.
2. Verify the checksum, back up the device, and remove/back up the external SD card. On Linux, run `sha256sum -c SHA256SUMS.txt` in the download directory. The output should say OK. Stop if it does not match.
3. Connect to the correct ESP32-P4 programming port and enter the board's serial download mode if necessary.
4. Use the first-install full image at address **0x0**, not 0x10000. With the verified release asset and esptool 5 installed, run:

```bash
python -m esptool --chip esp32p4 --port YOUR_SERIAL_PORT write-flash 0x0 CrOs-v0.1.0-beta-ESP32P4-16MB.bin
```

Replace YOUR_SERIAL_PORT with the actual P4 port. Keep the embedded flash settings (DIO, 80 MHz, 16 MiB); do not force another mode or bypass esptool safety checks. This is a documented full-image method verified offline against the exported image geometry, not a separately validated blank-device installation. The ESP32-C6 companion firmware is not included or rewritten by this image.

5. After flashing, restart, configure your own settings, and mount a FAT32 SD card for external packages. Do not format your existing SD card as part of firmware flashing. Set your own LoRa node name in System > LoRa Settings (the development default is CrowPanel-Ollie), choose your intended channel, and configure networking. Use the battery estimate as an indication, not a substitute for a protected battery and the charging hardware.

See [candidate verification](Firmware-Candidate.md) and [Espressif's ESP32-P4 flashing guide](https://docs.espressif.com/projects/esptool/en/latest/esp32p4/esptool/flashing-firmware.html).

## Building from source

The real sketch and hardware/partition files are in Firmware/CrOs. See [Build](Build.md) for the current configuration. The owner tested the source build on the development panel; remaining external dependency versions are not yet pinned. Keep personal Wi-Fi and mail credentials in the device's settings, never in the source repository.

## Installing CSP packages

Once running a compatible CroS firmware:

1. Use a FAT32 SD card and ensure EXT Disk appears in CroS.
2. Follow each package's instructions. Copy package files into `/Packages/` on EXT Disk and merge any required AppData folders.
3. Open the `.csp` file in File Manager, then choose Install.
4. Launch the application from Applications.
5. Use Package Manager to uninstall an app. Keep backups of its AppData before updating.

Never overwrite existing list or library data with blank starter files. Uninstalling an application removes its installed package, not its user data. Read the package-specific instructions before opening a newer version.
