# UniCube v0.2.2-r21 beta

Lock to AP is enabled by default on the airCube AC. The legacy opt-in file is no longer required. Applying controller locks still requires the approved five-interface configuration. Configuration validation, handling of pending operations, and replay of saved locks at startup remain in place.

## Verified on hardware

- After a settings-preserving r21 upgrade over wired SSH, the AirCube returned Online under its existing UniFi enrollment. Wired SSH worked at the same management address, all three production SSIDs came back across five interfaces, and Port Manager showed the read-only GbE uplink.
- With the legacy opt-in file absent, locking a client to another AP added a deny entry to all five AirCube interfaces. Unlocking removed all five live deny entries and updated the saved lock state. The AirCube remained Online. This test verified the deny lists directly. Client association after unlock and reboot with an active r21 lock were outside this test.

## Upgrading

Use the sysupgrade image on an airCube AC already running OpenWrt. Back up the settings, verify the image against the attached `SHA256SUMS`, and upgrade over wired SSH with settings preserved. See the [project README](https://github.com/sean-langley/UniCube#installing-from-openwrt).
