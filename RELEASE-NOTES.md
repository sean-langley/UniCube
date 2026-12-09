# UniCube v0.2.2-r19 beta

## UniFi firmware offers

UniCube records the offered AC In-Wall version from an authenticated UniFi update or Revert request and reports it as the emulated device version. If UniFi sends `unknown`, UniCube reads the version from the AC In-Wall firmware filename. It does not download or install the offered firmware, and it resets only the uptime shown to UniFi. The installed OpenWrt and UniCube versions are independent of the version shown in UniFi. Use an airCube AC UniCube sysupgrade image for actual firmware updates.

Verified with r19 running from RAM on an enrolled airCube AC. Revert changed the version shown in UniFi to 6.7.35. The subsequent update offer changed it to 6.8.2, cleared Update Available, and returned the AP to Online. No retry was observed during the test. Scheduled auto-update retries were outside the test.

## Full image verification

After a settings-preserving wired upgrade to r19, the airCube AC returned Online under its existing UniFi enrollment. Wired SSH returned at the same static address and all three production SSIDs were up across the expected five interfaces. Network, wireless, SSH, and enrollment files matched their pre-flash checksums.

## Upgrading

Use the sysupgrade image with settings preserved over wired SSH on an airCube AC already running OpenWrt. Verify the image against `SHA256SUMS` and back up the configuration before upgrading. See the [project README](https://github.com/sean-langley/UniCube#installing-from-openwrt) for installation details and feature limits.
