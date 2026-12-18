# UniCube v0.3.0

The first stable UniCube release for the airCube AC combines the tested Wi-Fi, wired management, LED, client reporting, and provisioning work from the prerelease series.

- Two downstream LAN ports can be provisioned together with explicit tagged VLAN lists while preserving native VLAN 1 and the read-only uplink. LAN 2 passed tagged traffic on VLANs 2 and 5 in the r71 trial. LAN 1 passed controller provisioning and switch readback, with tagged endpoint traffic still unverified.
- The port VLAN handoff includes the enabled state before the first tagged profile is assigned.
- Opt-in SSH public-key provisioning preserves locally installed keys. Add, login, remove, and denial after removal passed using authenticated replay on installed r70. Live controller delivery remains unverified.

**Hardware verified before release.** the test AP booted the full v0.3.0 image after a wired, settings-preserving upgrade. Its existing SSH key, enrollment, network and wireless configuration matched the pre-flash checksums. UniFi accepted the inform, VLAN 1 management and the full-duplex GbE uplink passed, and all three production SSIDs passed live checks. The tagged traffic evidence comes from the earlier r71 trial.

Use the airCube AC sysupgrade image on a device already running OpenWrt. See the [README and full compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.0/README.md) before upgrading.
