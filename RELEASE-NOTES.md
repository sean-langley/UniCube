# UniCube v0.2.2-r25 prerelease

UniCube runs on the airCube AC and presents it to UniFi as an AC In-Wall for the closest switch-port match.

- the options test WLAN can be renamed and switched between WPA2, WPA3-Personal (SAE), and mixed WPA2/WPA3 from UniFi within its approved WLAN configuration. The agent verifies the live SSID, radio, bridge, and authentication before acknowledging the push.
- A forced failure during a UniFi-triggered WPA3 apply restored WPA2 with optional PMF and withheld acknowledgment. This rollback was tested before flashing the final image.
- A single UniFi push changed both radio channels with the options test WLAN active. The agent checked the pilot's applied options, and the original channels were restored through UniFi. A separate forced radio transaction verified rollback on both bands.
- The full r25 image was flashed over wired SSH. The test AP returned Online with its existing enrollment, three production SSIDs, and the read-only GbE uplink. On installed r25, the options test WLAN applied and acknowledged WPA3-only and mixed WPA2/WPA3 from UniFi, then returned to WPA2 with optional PMF. Fresh client handshakes in both modes were outside the post-flash test.

## Current limits

The approved site baseline still guards unrelated settings. the options test WLAN and its credentials are site-specific. Per-SSID Minimum RSSI remains local. General SSID creation, guest VLAN isolation, and broader port profiles remain limited. Physical tagged forwarding on Port 2 is unverified.

Use the sysupgrade image on an **airCube AC already running OpenWrt**. Back up the settings, verify `SHA256SUMS`, and upgrade over wired SSH with settings preserved. The airCube ISP requires a separate build. See the [project README](https://github.com/sean-langley/UniCube#installing-from-openwrt).
