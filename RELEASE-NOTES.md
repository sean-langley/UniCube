# UniCube v0.3.2

Fixes a **Getting Ready** stall when UniFi sends Lock to AP changes for multiple clients in one push. UniCube now validates and applies those changes as a batch instead of requiring one client per push.

On the test AP, the patched agent applied UniFi's actual batch of 21 lock removals across three clients. After a wired upgrade to the full v0.3.2 image, the AP returned Online under the same enrollment. Both saved lock files matched their pre-upgrade checksums, and all 33 saved lock actions matched the live hostapd deny lists and generated files. Wired SSH with the existing key, the 1 Gbps full-duplex uplink, and all three production SSIDs passed.

Use the airCube AC sysupgrade image on a device already running OpenWrt. See the [compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.2/docs/compatibility.md) for tested scenarios and remaining gaps.
