# UniCube v0.3.6

Fixes port-profile provisioning on enrolled airCube AC units whose production WLANs have replaced the original adoption WLAN. The agent checks the saved WLAN snapshot against the running interface inventory before applying a profile. It also accepts a validated default VLAN catalog after Port VLAN is disabled.

On Bedroom AP, the RAM candidate accepted a UniFi LAN 2 profile for tagged VLANs 2 and 5. The wired Raspberry Pi returned three of three test pings on each tag. UniFi also replaced the active list with VLANs 5 and 99, and the switch reported the expected memberships. For removal, set LAN 2 to Allow All and wait for the AP to apply the empty profile before turning Port VLAN off. In a staged test, that sequence cleared both saved and runtime profile state. An earlier back-to-back change required local cleanup.

The full image also includes the v0.3.5 WLAN fixes. Tests on installed v0.3.5 verified UniFi creation and staged removal of two SSIDs across three interfaces, preserving a surviving interface name. A wired Pi measured 6 and 12 Mbps beacon rates over the air on separate 2.4 GHz BSSes. The port helper accepted eight tags on LAN 2, preserved them when a ninth was rejected, and restored the original switch state on removal. Tagged VLAN 4094 passed three test pings on LAN 2.

The full v0.3.6 image was flashed over wired SSH. Bedroom AP returned Online with its original enrollment, SSH key, client locks, all three production SSIDs, and GbE uplink. On the installed build, UniFi applied tagged VLANs 2 and 5 on LAN 2, and the Pi returned three of three pings on each tag. UniFi Allow All cleared the profile and switch memberships before Port VLAN was turned off. Management remained on native VLAN 1.

Tagged LAN 1 membership was verified. End-to-end tagged traffic on LAN 1 still needs a VLAN-capable endpoint on that port.

The installed build also passed a Bedroom AP-only 2.4 GHz Enterprise test from UniFi. The Pi completed EAP-TLS using each authentication method in mixed mode and completed another handshake after UniFi changed the WLAN to WPA3 Enterprise with PMF required. The agent acknowledged creation, the security edit, and removal when the test WLAN was paused. Wired SSH, the GbE uplink, and all three production SSIDs were verified afterward. Wi-Fi Client VLAN Assignment must be disabled on the external RADIUS profile. Dynamic RADIUS VLAN assignment remains unsupported.

A Bedroom AP-only UniFi pilot restored its scoped steering daemon automatically after reboot. A targeted 802.11v request from hostapd moved the Raspberry Pi from 2.4 to 5 GHz before and after reboot. After reboot, the Pi logged the request, an accepted response, and association to the requested BSSID. This verified AP-directed transition and service replay. A separate UniFi-enabled policy trial generated two requests automatically. The Pi accepted both and completed the move to 5 GHz on the second attempt after the first attempt fell back to 2.4 GHz.

UniFi-managed client isolation blocked peer traffic between a phone and Pi on the same 5 GHz BSSID before and after reboot. DHCP and gateway access passed on the Pi. All three Wi-Fi peer pings passed after disabling isolation in UniFi.

Use the airCube AC sysupgrade image on a device already running OpenWrt. See the [compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.6/docs/compatibility.md) for test scope and limitations.
