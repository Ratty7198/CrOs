# Firmware

The CrOs/ folder contains the actual Arduino sketch supplied by the project owner, with its hardware configuration and 16 MB partition CSV. It is based on development revision V5.9.85.

The original artwork supplied by the owner is restored following the owner’s confirmation of redistribution permission. The 342 firmware files match the supplied development snapshot except for the renamed sketch and the tested CrOs.ino / CrowBattery.h battery-status update.

See [Build](../Documentation/Build.md), [Artwork](../Documentation/Artwork.md), and [Third-party notices](../Documentation/Third-Party.md).

**Release status:** source reviewed and all 89 host regression groups passed. The restored-artwork build with automatic battery status compiled and was confirmed on the target panel. The final clean build removed the remaining compiler diagnostic path and passed offline image verification. See the [firmware verification](../Documentation/Firmware-Candidate.md) for the verified digest. Do not flash unknown binaries.
