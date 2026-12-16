# UniCube v0.3.8

Fixes a Getting Ready loop when UniFi sends Multicast to Unicast and client-lock changes in the same push. UniCube applies both in one transaction and preserves each SSID’s client isolation setting.

Bedroom AP accepted a live push with five ACL changes. Its IoT SSID enabled multicast conversion with isolation disabled, matching the Office In-Wall AC. A separate fault-injection test stopped the apply after a disposable lock and multicast change had taken effect. Rollback restored the prior multicast setting, removed the disposable lock from both deny lists, and restored the saved wireless and lock files byte for byte.

The shared multicast path identifies WLANs from the controller configuration and radio band. The legacy pilot path reads the SSID from local configuration instead of requiring a fixed SSID name.

The v0.3.8 image passed a wired SSH flash and reboot on Bedroom AP. UniFi returned to Online with the original enrollment, wired SSH worked with the original key, the uplink negotiated 1 GbE full duplex, and all three production SSIDs and saved client locks passed their checks. The multicast setting survived reboot.

Use the sysupgrade image on an airCube AC already running OpenWrt. See the [compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.8/docs/compatibility.md) for verification details.
