# UniCube v0.3.34

This stable airCube AC release improves recovery when the UniCube agent restarts during a management change. The agent checks for interrupted confirmation at startup, and rollback waits for Wi-Fi readiness before restoring the switch profile. An airCube AC boot setting disables fragmentation-related memory watermark boosting and retains OpenWrt’s 8 MiB base reserve.

## Verified on airCube AC

- The release image passed a settings-preserving wired sysupgrade. The access point returned Online with its static management settings, enrollment, wired SSH, full-duplex GbE, existing SSIDs, and client locks.
- A live UniFi push acquired a temporary DHCP lease, applied a tagged LAN profile, and added deny entries for a disposable client. A temporary test hook restarted the installed agent before commit. On the corrected run, the first recovery attempt restored static IPv4, the default LAN 2 profile, and the original deny lists. UniFi never acknowledged the interrupted push. The kernel logged no out-of-memory kill.
- The initial installed run also withheld acknowledgment and logged no out-of-memory kill. It needed a rollback retry after a Wi-Fi status timeout. The successful rerun used the same firmware with a corrected test hook that released the journal lock promptly.

Use the sysupgrade image on an **airCube AC already running OpenWrt**. [Compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.34/docs/compatibility.md)
