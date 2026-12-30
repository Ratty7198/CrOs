# Third-party source and notices

The repository's top-level GPL-3.0 licence is retained. The vendored and externally installed components maintain their applicable upstream notices. This file records the source components identified during release preparation; the exact external dependency versions and their complete notices remain to be recorded. The beta source includes the vendored runtime and engine sources, configuration and build instructions; it does not claim a fully reproducible build.

| Component | Provenance / notice |
|---|---|
| Lua 5.4.9 | [Lua.org](https://www.lua.org/); original copyright and permission notice in [src/crowlua/LICENSE.txt](../Firmware/CrOs/src/crowlua/LICENSE.txt). |
| DOOM engine port | [ESP32P4DOOM](https://github.com/alexkid77/ESP32P4DOOM), based on the id Software engine and DoomGeneric/Chocolate Doom contributors. Existing GPL licence and attribution retained in [src/crowdoom/LICENSE.txt](../Firmware/CrOs/src/crowdoom/LICENSE.txt) and [UPSTREAM.txt](../Firmware/CrOs/src/crowdoom/UPSTREAM.txt). Individual source notices remain unchanged. No WAD/game data in the repository. |
| Espressif configuration headers | Supplied esp_panel_*_conf.h and esp_utils_conf.h files retain their Apache-2.0 identifiers and copyright headers. |
| Carbon battery icons | IBM Carbon Design System; the supplied battery SVGs were rasterised into native ARGB8888 sprites. [Apache-2.0 licence](licenses/Apache-2.0.txt), [upstream project](https://github.com/carbon-design-system/carbon). |
| Other owner-supplied graphics | Approved by the owner for project redistribution; individual upstream licences and trademarks retain their terms. Supplied material includes Boxicons-style package SVGs; consult the applicable [upstream Boxicons licence](https://github.com/atisawd/boxicons) for their particular version. |
| Arduino-ESP32 | [Espressif Arduino-ESP32 3.3.12](https://github.com/espressif/arduino-esp32/tree/3.3.12), containing the board core and ESP-IDF components; see upstream source and notices. Embedded IDF version v5.5.5. |
| ESP32_Display_Panel | [Espressif ESP32_Display_Panel](https://github.com/esp-arduino-libs/ESP32_Display_Panel), reported version 2.0.0; supplied board configuration retained. |
| LVGL | [LVGL](https://github.com/lvgl/lvgl); configuration identifies v9.1.0, exact installed version to confirm. |
| RadioLib | [RadioLib](https://github.com/jgromes/RadioLib), installed separately; installed version to confirm. |
| ESP8266Audio | [ESP8266Audio](https://github.com/earlephilhower/ESP8266Audio), installed separately for MP3 support; version to confirm. |
| JPEGDEC / PNGdec | [JPEGDEC](https://github.com/bitbank2/JPEGDEC) and [PNGdec](https://github.com/bitbank2/PNGdec), installed separately; versions to confirm. |
| LibSSH-ESP32 | Installed separately; the exact distribution, version and accompanying licence notices remain to be confirmed from the developer's library installation. |
| Field Library importer | Converts locally provided compatible reference collections. No reference articles are distributed. Consult the [upstream project](https://github.com/everyday3d/esp32-cyd-survival-wiki) and original publishers for the applicable terms. |

CroS is an independent project and is not an Apple or Elecrow product. No commercial game WADs, ROM or BIOS images are bundled with the release. The owner-approved launcher artwork, including the DOOM wordmark, retains any applicable third-party rights. See [Artwork](Artwork.md).
