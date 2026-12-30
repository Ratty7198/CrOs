# CrOs v0.1.0-beta

The first public beta of CrOs — an original, retro-inspired touch desktop for the Elecrow CrowPanel Advance 10.1 ESP32-P4.

## Highlights

- Windowed desktop, monochrome icon artwork, system applets, alerts, clock and accessibility settings.
- INT and EXT Disk file management, Trash, screenshots, backups and SD-based CSP package installation.
- LoRa channel messaging, Wi-Fi, local network file transfer, email, weather and utilities.
- Media and productivity apps, games, a Lua package runtime, and optional To Do and Field Library CSP apps.
- Automatic battery status after boot, low-battery indicator below 15% and blink at 10% or less; fitted-battery confirmation controls alerts.

## Supported hardware

Elecrow CrowPanel Advance 10.1 V1.3, ESP32-P4 pre-v3, 16 MiB flash, 32 MB PSRAM, 1024 × 600 touch display. Other models or revisions are unverified. The ESP32-C6 companion firmware is not included.

## Firmware

The first-install image is **CrOs-v0.1.0-beta-ESP32P4-16MB.bin** (16,777,216 bytes). Check the supplied SHA256SUMS.txt before flashing. See [Installation](Documentation/Installation.md) and [firmware verification](Documentation/Firmware-Candidate.md).

**Warning:** this merged image is written at address **0x0** and overwrites all internal flash, including saved accounts, settings and INT Disk files. Back up first. Do not use it for a settings-preserving upgrade.

## Beta limitations

The source was tested by the project owner on the development board; all 89 host regression groups passed. The final clean export passed offline image integrity, flash-layout and compiler-path checks. A separate blank-flash hardware install, wider peripheral compatibility, and fully pinned build dependencies are still to be verified. The web app is a limited page preview, not a modern full browser. Network services and email may need configuration and provider-specific authentication. Use local network transfer only on a trusted network. Configure your own LoRa node name and intended default channel before transmitting. Do not rely on the battery estimate for independent charging protection or on the device as an emergency communications system.

No commercial game data, reference collections, credentials, raw build archives or debug files are distributed. See [third-party notices](Documentation/Third-Party.md) for upstream components, licences and remaining version verification.

Please report issues with the board revision, feature, reproduction steps and a redacted serial log. Include no credentials, personal paths or private data.
