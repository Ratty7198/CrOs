# Roadmap

## First public beta

- [x] Choose v0.1.0-beta as the first public version.
- [x] Define support target: CrowPanel Advance 10.1 V1.3, 16 MiB flash/32 MB PSRAM.
- [x] Import the owner-supplied Arduino sketch and real board/partition configuration; exclude test fixtures and private data.
- [x] Generate original replacement artwork for assets with unclear redistribution permissions.
- [x] Compile the public artwork variant for the CrowPanel; verify exported binary and partition integrity.
- [ ] Confirm remaining dependency versions.
- [x] Owner confirmed automatic battery icon on the development panel.
- [ ] Complete broader hardware/blank-flash beta testing and document results.
- [ ] Verify material third-party licence terms and include notices for firmware libraries and artwork.
- [x] Export and inspect a merged full-flash binary; confirm offsets and checksum.
- [x] Restore owner-approved original boot screen and icons after owner feedback.
- [x] Clean rebuild with anonymised diagnostic source paths; verify removal of cached core path.
- [x] Verify the final exported merged image and document its SHA-256 checksum.
- [ ] Publish the image and checksum as release assets; confirm a blank-flash install.
- [x] Add build and installation documentation.
- [ ] Add real screenshots.
- [ ] Publish the first tagged GitHub Release.

## After initial beta

- Organise optional CSP applications into downloadable suites.
- Extend and document the CSP SDK.
- Continue polishing file handling, networking and accessibility.
- Consider additional device targets only after hardware-specific validation.

This roadmap is provisional and can change as beta testing progresses.
