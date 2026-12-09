# UniCube v0.2.2-r20 beta

- Fixes permission errors when hostapd reloads a radio with generated MAC access lists. The files are readable by the network service group, with their existing entries preserved.
- Treats retained numeric transmit power as inactive when UniFi requests Auto. This lets UniCube acknowledge the approved channel 36 configuration after a channel trial.
- Adds guarded 5 GHz channel 44 and 12 dBm trials for explicitly approved AirCube AC configurations. These trials revert automatically and do not commit wireless settings.

## Verified on hardware

- In the live channel trial, UniFi showed the AP Online on channel 44 at 80 MHz. The watchdog restored channel 36, and the corrected agent acknowledged the rollback configuration. This channel trial used a temporary agent before flashing the full image.
- After a settings-preserving flash to r20, wired SSH and all three SSIDs came back. UniFi required re-adoption even though the prior session file was preserved. After re-adoption and correcting the local launcher to use the persistent session path, the AP returned Online. Port Manager showed the uplink as read-only at GbE.
- On the installed r20 image, an approved 12 dBm push set both 5 GHz interfaces to 12 dBm. Automatic rollback restored Auto and both interfaces returned to 23 dBm on the test unit. UniFi remained Online on channel 36 at 80 MHz.

## Installing

Use the sysupgrade image over wired SSH on an airCube AC already running OpenWrt. Back up the configuration and verify `SHA256SUMS` before upgrading. The radio trials are scoped and temporary. They require a matching locally approved controller profile. See the [project README](https://github.com/sean-langley/UniCube#installing-from-openwrt) for installation details.
