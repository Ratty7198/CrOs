# Changelog

## v0.1.0-beta — first public beta

- Established a separate ESP32-P4/LVGL desktop project with system utilities and external CSP application support.
- Added package-specific data storage, native Lua application views and optional custom application icons.
- Field Library 1.1: touch catalogue, search, paged reader and favourites.
- To Do 1.1 (development V5.9.85): independent completion circles, editable notes, direct-tap named lists and separate persistent SD files.
- Added release-preparation documentation and application source packages.

- Imported the owner-supplied development sketch and its real partition configuration.
- Tested alternate original replacement artwork; restored the owner-approved original CrOs boot screen and native icons following owner review, maintaining all engine and app functionality.

- Automatic battery status after the desktop is ready: read-only LVGL monitor, charging/in-use icons from valid controller readings, low icon below 15% and blinking at 10% or lower; fitted confirmation remains necessary for alert notifications.

The owner confirmed the automatic icon on hardware. The clean rebuilt image passed offline verification and contains no home-directory compiler paths. Installation on blank flash and wider hardware testing remain beta tasks.
