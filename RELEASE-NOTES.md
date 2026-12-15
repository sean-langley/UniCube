# UniCube v0.3.7

UniCube now provisions UniFi's 6 and 12 Mbps rate presets per SSID on the airCube AC's 5 GHz radio. Hostapd sets the pilot WLAN's advertised minimum and basic rates, and ath10k-ct applies the management rate to that WLAN's virtual interface.

On Bedroom AP, both presets applied to a dedicated 5 GHz pilot. The 12 Mbps preset survived a reboot, and reverting to 6 Mbps in UniFi worked. In a separate test, an injected failure after the 12 Mbps driver write and before commit restored the 6 Mbps hostapd and driver settings. The saved configuration matched its pre-test checksums. The pilot was removed afterward, and Bedroom AP returned Online with its original enrollment, wired SSH, GbE uplink, client locks and all three production SSIDs.

On the published v0.3.7 image, two Bedroom AP-only SSIDs ran simultaneously on 5 GHz channel 36. The installed provisioning helper applied 6 and 12 Mbps independently. A passive Raspberry Pi scan verified over the air that each SSID advertised its requested rate as its only basic rate. The actual PHY transmit rates of the beacons remain unverified. Both pilots were removed, and wired SSH, enrollment, the GbE uplink and all three production SSIDs passed their checks.

The published v0.3.7 sysupgrade image passed a wired SSH flash and reboot on Bedroom AP. After reboot, UniFi showed Bedroom AP Online under its original enrollment. Wired SSH worked with the original key, the uplink negotiated 1 GbE full duplex, and all five Wi-Fi interfaces for the three production SSIDs passed their checks.

Use the airCube AC sysupgrade image on an airCube AC already running OpenWrt. See the [compatibility matrix](https://github.com/sean-langley/UniCube/blob/main/docs/compatibility.md#v037-5-ghz-per-ssid-rates) for verification details and limitations.
