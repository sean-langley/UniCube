# UniCube v0.3.33

Configuration version labels shown below are anonymized.

This stable airCube AC release fixes a provisioning failure after the UniCube agent restarts during a combined management IP and Lock to AP update. The agent resumes the journaled port write plan, verifies the requested switch profile, and acknowledges the UniFi push only after the transaction passes verification.

## Verified on airCube AC

- Installed v0.3.33 accepted a single live UniFi push for DHCP and a disposable client lock. The test AP obtained the reserved DHCP address, then only the agent was restarted before confirmation. The new process verified all six test deny entries and the unchanged switch profile. UniFi acknowledged the exact pending version, `T01`.
- The reverse push restored the original static address and removed the test lock. The temporary reservation was removed and the test WLAN was paused. The test AP ended Online with wired SSH, its existing enrollment, a full-duplex GbE uplink, all three production SSIDs, and the original production client locks.
- The exact release image also passed a settings-preserving wired sysupgrade and reboot. The running agent and installed rollback helper matched the audited image.

Use the sysupgrade image on an **airCube AC already running OpenWrt**. See the [compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.33/docs/compatibility.md) for the tested scope and remaining limitations.
