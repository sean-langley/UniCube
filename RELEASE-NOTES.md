# UniCube v0.3.7

UniCube now provisions UniFi's 6 and 12 Mbps rate presets per SSID on the airCube AC's 5 GHz radio. Hostapd sets the pilot WLAN's advertised minimum and basic rates, and ath10k-ct applies the management rate to that WLAN's virtual interface.

On the test AP, both presets applied to a dedicated 5 GHz pilot. The 12 Mbps preset survived a reboot, and reverting to 6 Mbps in UniFi worked. In a separate test, an injected failure after the 12 Mbps driver write and before commit restored the 6 Mbps hostapd and driver settings. The saved configuration matched its pre-test checksums. The pilot was removed afterward, and the test AP returned Online with its original enrollment, wired SSH, GbE uplink, client locks and all three production SSIDs.

The AP's configuration and driver logs confirmed the 5 GHz settings. Over-the-air transmit rates and simultaneous conflicting 6/12 Mbps presets on two active 5 GHz SSIDs remain unverified.

Use the airCube AC sysupgrade image on an airCube AC already running OpenWrt. See the [compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.7/docs/compatibility.md) for verification details and limitations.
