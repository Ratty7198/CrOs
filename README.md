# CrOs

**A lightweight, system 7 homage desktop environment for the Elecrow CrowPanel Advance 10.1.**

CroS is an original embedded desktop project for the ESP32-P4, inspired by the simplicity of early graphical desktop environments. It runs using Arduino and LVGL, without a general-purpose operating system. It is not Apple system software and is not affiliated with Apple or Elecrow.

## Release status

The first public beta, **v0.1.0-beta**, is being prepared from development revision V5.9.85 plus the automatic battery-status fix. The owner-approved original branding and icons are restored. All 89 host regression groups passed, and the owner confirmed the new build shows battery status automatically on the target CrowPanel. The application and full-flash image passed offline integrity checks. The final clean rebuild to remove a remaining compiler diagnostic path is pending; no public firmware binary has been published yet. See [candidate verification](Documentation/Firmware-Candidate.md).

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

## Features in development

- Windowed desktop, system settings, taskbar, accessibility options, calendar and alerts.
- File Manager, INT/EXT storage, Disk Usage, Trash, screenshots and system backups.
- Wi-Fi, network drive/file transfer, network utilities, email and LoRa communications.
- Media, notes and productivity utilities, weather and games.
- CSP packages installed to external SD storage, including Lua-based applications.

These features describe the ongoing development project, not a guarantee of compatibility or a completed release. Some network and hardware features still require verification.

## CSP applications

| Application | Version | Description |
|---|---|---|
| [To Do](Packages/ToDo/) | 1.1 | Touch checklist, separate named lists and notes saved to SD. |
| [Field Library](Packages/FieldLibrary/) | 1.1 | Offline reader for locally imported, legally obtained text collections. |

These packages are available for review while the firmware release is prepared. They require the appropriate CroS runtime and cannot run directly on a blank ESP32.

## Repository

- [Firmware](Firmware/) — Arduino sketch and real hardware/partition configuration.
- [Documentation](Documentation/) — installation status, user guide and CSP developer guide.
- [Packages](Packages/) — optional CSP applications, independent of the firmware.
- [Tools](Tools/) — desktop-side preparation tools.
- [Screenshots](Screenshots/) — verified images of the running device to be added.
- [Changelog](CHANGELOG.md) and [Roadmap](ROADMAP.md).

## Installation

See [installation preparation](Documentation/Installation.md), [build configuration](Documentation/Build.md) and [artwork notes](Documentation/Artwork.md). The first release will provide a single 16 MiB merged flash image and board-specific instructions. The full image is for first installation only and overwrites internal storage. Do not flash unverified files or partition images.

## Licence

The project uses the repository's [GPL-3.0 licence](LICENSE). Third-party libraries, artworks and imported content retain their applicable licence terms. The release will include relevant notices and attribution. Commercial game ROMs, WADs, reference collections and private user data are not bundled.
