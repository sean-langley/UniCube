# UniCube v0.2.2-r63 test firmware

On airCube AC, the OpenWrt boot defaults disable PoE passthrough and retire the stock WAN switch assignment and WAN interfaces. This runs on clean installs and on upgrades with retained settings. The management VLAN, uplink, and two LAN switch mappings are preserved. The controller can request tagged VLAN 2 on Port 2 only when the WAN switch assignment and interfaces are gone and the PoE GPIO is off.

The isolated wired Pi test passed tagged VLAN 2 traffic after the equivalent WAN change on r59. Controller provisioning and the packaged boot migration still need hardware validation.

OpenWrt on the test AP accepted the exact image with its non-flashing compatibility check. The image checksum computed on-device matched SHA256SUMS.

The startup migration also passed against disposable configuration files using the test AP's OpenWrt UCI. It removed the stock WAN VLAN and interfaces, set PoE output to off, preserved the static LAN address and VLAN 1 membership, retained VLAN 99, and refreshed the protected network checksum. A second execution made no further network changes.

With a deliberately mismatched protected checksum, the migration rejected the network change, preserved the saved network file byte-for-byte, and cleared its pending network edits. Restoring the expected checksum allowed the retry to succeed.

## the test AP live results

The settings-preserving wired upgrade booted r63. Static network, Dropbear and the enrollment session matched their pre-upgrade checksums. UniFi showed the same the test AP Online with a GbE uplink to the upstream switch. The production WLAN attestation passed. WAN had no switch membership or WAN interfaces, and the PoE output GPIO and saved setting both read zero.

UniFi applied the existing GUEST VLAN 2 as the sole tagged override on LAN 2 while keeping native VLAN 1. The AP reported VID 2 with tagged CPU and LAN 2 membership. The wired Pi completed three tagged ping round trips with zero loss while keeping wired management on the native VLAN. Restoring the original UniFi LAN 2 setting removed the membership. The Port VLAN toggle was returned to its original off state. The AP passed the wired and WLAN checks after removal, with 1,184 KiB agent RSS and a 1,804 KiB peak.
