# UniCube v0.2.2-r18 beta

## New in r18

- UniCube listens for LLDP and reports the upstream switch and port when the AirCube's forwarding table places the sender on the designated uplink. This adds no package dependencies or network configuration changes.
- Verified after a settings-preserving wired upgrade on an enrolled airCube AC. UniFi Port Manager displayed the upstream switch and physical switch port in the Connection column for UniFi Port 3. The port showed GbE and remained read-only.
- After reboot, wired SSH returned at the existing static address, the existing UniFi enrollment was retained, and all three production SSIDs were up across five interfaces. The network, Wi-Fi, SSH and enrollment files matched the pre-flash copies. This test checked the interfaces on the AP. It did not test a fresh client association or DHCP lease on each SSID.

## Upgrading

This prerelease targets the airCube AC already running OpenWrt. Use the sysupgrade image over wired SSH with settings preserved. On a fresh setup, the agent starts disabled and requires controller setup. See the [project README](https://github.com/sean-langley/UniCube#installing-from-openwrt) for installation steps and feature limits.

The APK is available separately for testing the agent on compatible OpenWrt firmware. Verify downloads using the attached `SHA256SUMS`.
