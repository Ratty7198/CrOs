# CroS user guide (draft)

The desktop is designed for touch input. Applications contains app launchers and installed external packages. System contains settings and utilities; the clock opens the calendar. Power uses the top-right menu. Available controls depend on firmware revision.

## File management

INT Disk is the internal filesystem; EXT Disk is the SD card. Keep user files backed up. Eject EXT Disk through CroS before removing the card. Installed packages depend on EXT Disk being mounted.

Package Manager installs and removes CSP applications. The application marks identify external applications; package data is stored separately in `/CroS/AppData/<package-id>/`.

## Applications

See the individual [To Do](../Packages/ToDo/) and [Field Library](../Packages/FieldLibrary/) guides for current workflows.

## Network and privacy

Configure your own network credentials on the device. Network file transfer should be enabled only when needed, on a trusted network. Do not expose the device's file transfer service directly to the internet. Do not publish system backups, mail credentials, Wi-Fi details or LoRa keys.

## Development status

This is a draft guide. The final user guide will include verified screenshots and exact menu labels from the released firmware.
