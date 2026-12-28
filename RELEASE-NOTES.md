# UniCube v0.3.34-r3

The airCube AC can now apply a UniFi SSID to a preconfigured static VLAN bridge. The agent validates the controller's tagged Ethernet records, checks the live CPU and uplink tags, installs the VLAN ingress filters, and verifies the wireless interface joined the requested bridge before acknowledging the change.

Configure the OpenWrt network `ucv<VID>` with protocol `none` on `br-ucv<VID>` and a tagged `eth0.<VID>` member. On the supported airCube AC layout, switch ports 0 and 2 carry the tag. The upstream switch must carry the same VLAN. See the [compatibility matrix](docs/compatibility.md).

The release targets the **Ubiquiti airCube AC running OpenWrt 25.12.6**. The published image retains the v0.3.34 kernel and drivers and includes the r3 package. Use a wired connection and a settings-preserving sysupgrade after backing up the device.

## Hardware validation

A live airCube AC received a settings-preserving r2 flash followed by the signed r3 package update. UniFi Network 11.1.65 provisioned a 2.4 GHz SSID on VLAN 6 and reported the AP Online. A wireless client associated and received a continuous stream across the tagged uplink. The agent and VLAN guard files in the consolidated r3 image matched the running files. A separate flash and boot of the consolidated image remain untested.
