# Third-party source and notices

The repository's top-level GPL-3.0 licence is retained. The vendored and externally installed components maintain their applicable upstream notices. This file records the source components identified during release preparation; final dependency versions and all required notices must be verified before the beta is tagged.

| Component | Provenance / notice |
|---|---|
| Lua 5.4.9 | [Lua.org](https://www.lua.org/); original copyright and permission notice in [src/crowlua/LICENSE.txt](../Firmware/Macintosh_755_CrowPanel/src/crowlua/LICENSE.txt). |
| DOOM engine port | [ESP32P4DOOM](https://github.com/alexkid77/ESP32P4DOOM), based on the id Software engine and DoomGeneric/Chocolate Doom contributors. Existing GPL licence and attribution retained in [src/crowdoom/LICENSE.txt](../Firmware/Macintosh_755_CrowPanel/src/crowdoom/LICENSE.txt) and [UPSTREAM.txt](../Firmware/Macintosh_755_CrowPanel/src/crowdoom/UPSTREAM.txt). Individual source notices remain unchanged. No WAD/game data in the repository. |
| Espressif configuration headers | Supplied esp_panel_*_conf.h and esp_utils_conf.h files retain their Apache-2.0 identifiers and copyright headers. |
| LVGL and Arduino-ESP32 dependencies | Installed separately; version and licensing inventory pending verification. |
| Field Library importer | Converts locally provided compatible reference collections. No reference articles are distributed. Consult the [upstream project](https://github.com/everyday3d/esp32-cyd-survival-wiki) and original publishers for the applicable terms. |

CroS is an independent project and is not an Apple or Elecrow product. No commercial game assets, copyrighted ROM or BIOS images, or official game wordmarks are bundled with the release. See [Artwork](Artwork.md) for the original replacement art.
