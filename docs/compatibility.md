# UniCube compatibility matrix

This matrix covers UniCube on the airCube AC. **Verified** means the listed behavior passed testing. **Partial** indicates limits on supported settings or test coverage. **Unverified** indicates an open test. **Unsupported** indicates functionality outside the current implementation.

## Management and Ethernet

| Feature | Status | Scope and caveats |
| --- | --- | --- |
| UniFi adoption, device name, reboot and wired SSH | Verified | Enrollment, device name and SSH access persist across settings-preserving upgrades. |
| Management DHCP and static IPv4 | Verified | Supports switching between DHCP and static IPv4, including rollback. DHCP is the intended default for new deployments. |
| DHCP, tagged VLAN and Lock to AP in one push | Verified | A restart before confirmation can resume the same push. An interruption after the settings take effect and before commit rolls back the address, LAN profile and client locks. A first-attempt recovery passed without an out-of-memory kill or acknowledgment of the interrupted push. |
| UniFi SSH public keys | Verified | Live add, removal and local opt-out are verified. Controller-managed keys are enabled by default. Combined key and WLAN edits remain unverified. |
| LED and Locate | Verified | Supports the status LED, Locate blink and the UniFi LED off setting. |
| Port Manager, uplink and wired clients | Verified | Reports negotiated speeds, parent switch and port, and downstream clients for mapped ports. The uplink is read-only. |
| Tagged VLAN profiles | Verified | Multiple tags and tagged forwarding were verified on both LAN ports. LAN 2 forwarding used a UniFi-applied profile. LAN 1 forwarding and UniFi profile application were tested separately. Native management stays on VLAN 1. |
| Native VLAN changes and other port modes | Unsupported | Access VLAN reassignment, uplink profile edits and unrestricted trunk modes are outside the supported profile path. |
| WAN jack and PoE output | Disabled by default | The physical WAN jack and its PoE output controls are outside the emulated port map. The PoE GPIO was checked. Jack voltage remains unmeasured. |
| UniFi firmware installation | Unsupported | UniCube handles the advertised compatibility version. Install firmware through OpenWrt sysupgrade. |
| Custom UniFi model and icon | Unsupported | The controller displays the AC In-Wall model and icon. |
| airCube ISP | Unverified | The release image targets the airCube AC. The ISP requires a separate build and hardware validation. |

## Wireless and clients

| Feature | Status | Scope and caveats |
| --- | --- | --- |
| Static tagged WLAN bridges (airCube AC) | Partial | A controller bridge named `br0.<VID>` or `br<VID>` with a matching enabled `eth0.<VID>` uplink can back a new SSID. Preconfigure the OpenWrt unmanaged network `ucv<VID>` on bridge `br-ucv<VID>` and tag the CPU and designated uplink (switch ports 0 and 2). The WLAN transaction checks this path before applying and verifies the new BSS on that bridge after reload. UniFi’s paired Ethernet rows describe the emulated AC In-Wall. The airCube carries the tag over its designated uplink and installs the controller’s VLAN admission filters before enabling the BSS. VLAN 6 on 2.4 GHz passed live association and forwarding on Network 11.1.65. |
| WLAN creation, rename, pause, resume and removal | Partial | Single-band, dual-band and multi-SSID pushes passed. Some combinations remain unverified. Removal is guarded when it would renumber surviving interfaces or conflict with saved client locks. |
| WPA2 Personal, WPA3 Personal and mixed WPA2/WPA3 | Verified | WPA2-PSK and SAE handshakes passed on both bands, including both authentication paths in mixed mode. WPA3-only uses required PMF. |
| Enterprise and external RADIUS | Partial | EAP-TLS passed on both bands. UniFi-driven creation, removal, security changes and in-place RADIUS endpoint edits have selected coverage. Broader endpoint and accounting combinations remain unverified. |
| Dynamic RADIUS VLAN assignment | Unsupported | Disable Wi-Fi Client VLAN Assignment on the UniFi RADIUS profile for the supported Enterprise provisioning path. |
| Hidden SSID, DTIM, U-APSD and PMF | Verified | Supports UniFi provisioning of these WLAN options. |
| Radio channel, width and transmit power | Partial | Selected channel, Auto, width and transmit-power settings passed. Available settings depend on regulatory limits and driver capabilities. |
| Minimum RSSI | Verified | Per-SSID and radio-wide controls were exercised, including association rejection and rollback. |
| Minimum data, beacon and management rates | Partial | Separate 6 and 12 Mbps 2.4 GHz beacons were measured over the air. On 5 GHz, separate advertised basic rates were verified. Actual 5 GHz beacon transmit rates remain unverified. |
| 802.11k/v and band steering | Partial | UniFi band steering policy and reboot replay passed, including an automatic transition from 2.4 to 5 GHz. Broader roaming behavior remains unverified. |
| Client isolation | Verified | Same-band and cross-band peer blocking passed. Disabling isolation restored peer traffic. |
| Multicast to Unicast | Verified | Can apply in the same push as client locks and preserves the WLAN’s client isolation setting. Rollback and reboot persistence passed. |
| Lock to AP | Verified | Supports multi-client updates and reboot persistence. SSID removal combined with a lock change on surviving WLANs passed. Broader mixed WLAN changes remain unverified. |
| Wireless clients and Wi-Fi Experience | Verified | Reports associated clients and estimates Wi-Fi Experience from link quality. |
