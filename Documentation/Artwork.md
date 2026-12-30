# Public-release artwork

The personal development build is unchanged. For the public source release, the owner requested original replacement artwork wherever redistribution permissions were unclear.

Tools/generate_public_art.py creates the replacement artwork from original geometric shapes, with no image inputs or external icon font. The public variant substitutes 69 native sprites and an original CroS boot wordmark; To Do and Field Library also receive original 48×48 monochrome CSP icon masks. The underlying image descriptors, dimensions, pixel formats, launcher names and app functions are preserved. The DOOM launcher uses a generic original gate-and-target graphic rather than the previous wordmark; the engine and game behaviour are unchanged.

Replacement header files:

- CrowBatteryArt.h
- CrowBootArt.h
- CrowCoreArt.h
- CrowDesktopArt.h
- CrowFileArt.h (folder/package art only)
- CrowGamesArt.h
- CrowLauncherArt.h
- CrowNativeDoomArt.h
- CrowSystemArt.h
- CrowSystemFolderArt.h
- CrowVolumeArt.h (sound sprite only; original desktop disk icons retained)

The original CroS geometric artwork, including the INT/EXT disk icons and the original Field Library category and Weather artwork, remains. The previous standalone artwork file, legacy update scripts and ROM binaries are not distributed in this public source snapshot.

To regenerate the replacement sprites (Python 3 and Pillow required):

    python3 Tools/generate_public_art.py Firmware/Macintosh_755_CrowPanel --packages-dir Packages

Regenerate in a clean working tree and inspect changes before committing. The artwork generator operates on the public source arrays; it does not read or redistribute the supplied reference images.
