# CrOs

**A lightweight retro-inspired desktop environment for the Elecrow CrowPanel Advance 10.1.**

CroS is an original embedded desktop project for the ESP32-P4, inspired by the simplicity of early graphical desktop environments. It runs using Arduino and LVGL, without a general-purpose operating system. It is not Apple system software and is not affiliated with Apple or Elecrow.

## Release status

[**v0.1.0-beta**](https://github.com/Ratty7198/CrOs/releases/tag/v0.1.0-beta) is the first public pre-release, based on development revision V5.9.85 plus the automatic battery-status fix. The owner-approved original branding and icons are retained. All 89 host regression groups passed, and the owner confirmed the automatic battery icon on the development CrowPanel. The clean rebuilt application and full-flash image passed offline checks, including the removal of local compiler diagnostic paths. The verified firmware and SHA-256 checksum are available in the [first public beta release](https://github.com/Ratty7198/CrOs/releases/tag/v0.1.0-beta). See [firmware verification](Documentation/Firmware-Candidate.md) for the exact checksum and beta limitations.

## Target hardware

| Component | Target |
|---|---|
| Board | Elecrow CrowPanel Advance 10.1, ESP32-P4 |
| Display | 1024 × 600 capacitive touchscreen |
| Memory | 32 MB PSRAM |
| Flash | 16 MB |
| Connectivity | Onboard Wi-Fi/Bluetooth companion and supported LoRa hardware |
| Storage | Internal flash filesystem and FAT32 external SD card |

The development unit is the 10.1-inch V1.3 model. Other panel sizes, board revisions and peripherals are not assumed compatible.

## Features

- Windowed desktop, system settings, taskbar, accessibility options, calendar and alerts.
- File Manager, INT/EXT storage, Disk Usage, Trash, screenshots and system backups.
- Wi-Fi, network drive/file transfer, network utilities, email and LoRa communications.
- Media, notes and productivity utilities, weather and games.
- CSP packages installed to external SD storage, including Lua-based applications.

This is early beta software. Some network and hardware features are experimental and may require additional configuration. Back up important data and report reproducible issues.

## CSP applications

| Application | Version | Description |
|---|---|---|
| [To Do](Packages/ToDo/) | 1.1 | Touch checklist, separate named lists and notes saved to SD. |
| [Field Library](Packages/FieldLibrary/) | 1.1 | Offline reader for locally imported, legally obtained text collections. |

These optional packages can be installed separately from the desktop. They require the appropriate CroS runtime and cannot run directly on a blank ESP32.

## Repository

- [Firmware](Firmware/) — Arduino sketch and real hardware/partition configuration.
- [Documentation](Documentation/) — installation status, user guide and CSP developer guide.
- [Packages](Packages/) — optional CSP applications, independent of the firmware.
- [Tools](Tools/) — desktop-side preparation tools.
- Screenshots of the running device will be added as beta testing continues.
- [Changelog](CHANGELOG.md) and [Roadmap](ROADMAP.md).

## Installation

See [installation](Documentation/Installation.md), [build configuration](Documentation/Build.md) and [artwork notes](Documentation/Artwork.md). The initial firmware asset is a single 16 MiB merged flash image. The full image is for first installation only and overwrites internal storage. Use only the verified release image for the supported board.

## Licence

The project uses the repository's [GPL-3.0 licence](LICENSE). Third-party libraries, artworks and imported content retain their applicable licence terms. See [third-party notices](Documentation/Third-Party.md) for provenance and remaining dependency documentation. Commercial game ROMs, WADs, reference collections and private user data are not bundled.
