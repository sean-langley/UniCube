# UniCube v0.3.4

Fixes a **Getting Ready** stall after deleting SSIDs in UniFi. UniCube can use the newer Lock to AP snapshot to validate a removal, checks the surviving WLAN deny lists against hostapd, and removes both controller-created WLANs and the legacy the options test WLAN through the same rollback guard. It leaves locks on surviving interfaces in place. Removal still refuses layouts that would renumber surviving interfaces.

The live candidate processed one UniFi push that deleted both test SSIDs on the test AP. It returned Online with all three production SSIDs broadcasting, a GbE uplink, wired SSH, and verified client locks.

After a wired upgrade to the full v0.3.4 image, the test AP returned Online under the same enrollment. All five production radio interfaces came back, both deleted SSIDs stayed gone, and the existing SSH key, client-lock ledger, and GbE uplink passed post-reboot checks.

This release also updates the Wi-Fi Experience calculation to use recent transmit retries and failures instead of lifetime totals.

Use the airCube AC sysupgrade image on a device already running OpenWrt. See the [compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.4/docs/compatibility.md) for verified scenarios and remaining gaps.
