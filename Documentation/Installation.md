# Installing CroS

## Current status

There is no verified public firmware build yet. This document describes the planned distribution process rather than a working set of flashing commands. Do not use the source of a different ESP32 board or flash a generic partition image.

## First installation (planned)

1. Verify the release supports the exact CrowPanel Advance 10.1 board revision.
2. Download the release firmware and check its published SHA-256 checksum.
3. Back up any existing device data. Initial flashing and partition changes can erase internal storage.
4. Follow the release's verified flashing method, offsets and settings.
5. After boot, configure your own settings and mount a FAT32 SD card for external packages.

The release will state whether it contains a merged full-flash image or separate bootloader, partition and application binaries, and will identify the correct flash addresses. These details cannot be guessed from a file extension.

## Building from source (planned)

The real sketch and hardware/partition files are in Firmware/Macintosh_755_CrowPanel. See [Build](Build.md) for the current configuration. Exact dependency versions and the public artwork build must still be verified on the development hardware. Keep personal Wi-Fi and mail credentials in the device's settings, never in the source repository.

## Installing CSP packages

Once running a compatible CroS firmware:

1. Use a FAT32 SD card and ensure EXT Disk appears in CroS.
2. Follow each package's instructions. Copy package files into `/Packages/` on EXT Disk and merge any required AppData folders.
3. Open the `.csp` file in File Manager, then choose Install.
4. Launch the application from Applications.
5. Use Package Manager to uninstall an app. Keep backups of its AppData before updating.

Never overwrite existing list or library data with blank starter files. Uninstalling an application removes its installed package, not its user data. Read the package-specific instructions before opening a newer version.
