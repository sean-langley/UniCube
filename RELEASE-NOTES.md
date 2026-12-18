# UniCube v0.3.34

This stable airCube AC release improves recovery when the UniCube agent restarts during a management change. The agent checks for interrupted confirmation at startup, and rollback waits for Wi-Fi readiness before restoring the switch profile. An airCube AC boot setting disables fragmentation-related memory watermark boosting and retains OpenWrt’s 8 MiB base reserve.

## Verified on airCube AC

- The release image passed a settings-preserving wired sysupgrade. Bedroom AP returned Online at its original static address with the same enrollment, wired SSH, full-duplex GbE, all three production SSIDs, and the original client locks.
- A live UniFi push acquired the temporary DHCP lease, tagged VLAN 99 on LAN 2, and applied six deny entries for one disposable client. A temporary test hook restarted the installed agent before commit. On the corrected run, the first recovery attempt restored static IPv4, the default LAN 2 profile, and the original deny lists. UniFi never acknowledged the interrupted push `b943d833a2aba900`. The kernel logged no out-of-memory kill.
- The initial installed run also withheld acknowledgment and logged no out-of-memory kill. It needed a rollback retry after a Wi-Fi status timeout. The successful rerun used the same firmware with a corrected test hook that released the journal lock promptly.

Use the sysupgrade image on an **airCube AC already running OpenWrt**. [Compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.34/docs/compatibility.md)
