# UniCube v0.2.2-r26

UniCube runs on the airCube AC and presents it to UniFi as an AC In-Wall for the closest switch-port match.

- Fixed a mixed WPA2/WPA3 provisioning rejection when UniFi reorders WLAN records and renumbers generated QoS marks. The validator still checks the rule contents and rejects unexpected changes.
- Flashed the full r26 image over wired SSH with settings preserved. The test AP returned Online with its existing UniFi enrollment and static management IP. Wired SSH, the GbE uplink, and all three production SSIDs passed post-reboot checks.
- On installed r26, UniFi switched the options test WLAN to mixed WPA2/WPA3. Hostapd logged a fresh SAE authentication and a completed four-way handshake. UniFi then restored WPA2 with optional PMF, and the test AP applied and acknowledged the change.

## Installation

Use the sysupgrade image on an **airCube AC already running OpenWrt**. Back up settings and verify SHA256SUMS before upgrading. The airCube ISP requires a separate build.
