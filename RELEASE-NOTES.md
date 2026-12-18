# UniCube v0.2.2-r59 prerelease

UniCube lets an OpenWrt airCube AC join UniFi as an AC In-Wall (AC IW), the closest match for its usable port layout. This build targets the airCube AC on OpenWrt 25.12.6, ath79/generic. Upgrade from an existing OpenWrt installation using the airCube AC sysupgrade image. Back up settings first. The initial conversion from stock Ubiquiti firmware is outside this release.

## What changed

- **UniFi Port 2 now supports tagged VLAN 99 with native VLAN 1.** On installed r59, UniFi applied the override, replayed it automatically after reboot, and removed it on request. A wired Raspberry Pi completed three tagged round trips with zero loss before and after reboot. Removing the override cleared hardware membership and left VLAN 99 defined in UniFi.
- The initial post-flash push was rejected while the radios were still converging. It passed once the test AP returned Online. Wired SSH, the original enrollment, all three production SSIDs, and the read-only 1 Gbps uplink survived the upgrade and replay test.
- Retains the r58 fix for overlapping BSSIDs. On installed r59, hostapd and the kernel agreed on seven unique BSSIDs, and a client scan confirmed five across both bands.
- UniCube used 1,592 KiB RSS during the replay check, with a 1,860 KiB peak. This was a short hardware sample.

## Compatibility matrix

**Verified** describes the specific test listed, including earlier builds where noted. **Implemented, unverified** identifies an available path or configuration with a missing end-to-end test. **Unsupported or failed** identifies either an implementation limit or a specific test that did not pass.

| Feature | Status | Scope and evidence |
| --- | --- | --- |
| Adoption, enrollment and SSH | Verified | the test AP returned Online on r59 with the original enrollment, management address and SSH configuration. |
| Static IPv4 and DHCP | Verified | Earlier controller-driven switching and rollback passed. The r59 upgrade preserved the existing static settings. |
| Rename, reboot, LED and Locate | Verified | Earlier hardware trials covered rename persistence, controller reboot, solid white LED, Locate and LED off. |
| Port Manager and wired client reporting | Verified | Negotiated link speeds, wired client visibility and the read-only GbE uplink passed on the mapped ports. |
| Port 2 tagged VLAN 99 | Verified | UniFi apply, reboot replay, tagged traffic from the wired Pi and removal passed on installed r59. Native VLAN 1 was preserved. |
| Port 2 forced rollback | Verified | A direct on-device helper fault restored the previous slot after tagged membership became live. |
| Controller-triggered forced rollback | Implemented, unverified | Normal controller-driven removal and direct helper fault rollback passed separately. |
| Other port or VLAN profiles | Unsupported | The current controller apply path handles tagged VLAN 99 on Port 2 with native VLAN 1. It rejects other ports, native VLAN changes and broader tagged VLAN combinations. |
| Physical WAN/PoE port in UniFi | Unsupported | The port is outside the AC In-Wall port map and does not appear in Port Manager. |
| WLAN creation, rename and removal | Verified | Earlier hardware trials covered single-band, dual-band and multi-SSID pushes, and both radio bands are active on r59. |
| WPA2 Personal | Verified | WPA2 client authentication passed in earlier 2.4 GHz testing. Production WPA2 and a 5 GHz WPA2 test BSS were also observed on r56. |
| WPA3-only Personal | Verified on 2.4 GHz | Fresh SAE with required PMF completed on r56 the options test WLAN. A forced WPA2-only profile could not associate. |
| WPA3-only Personal on 5 GHz | Implemented, unverified | The helper created a live SAE-only BSS with required PMF. A fresh association in that exact mode still needs verification. |
| Mixed WPA2/WPA3 Personal | Verified in part | Earlier 2.4 GHz tests observed WPA2-PSK and SAE. The Pi completed 5 GHz SAE on r56 after the test BSS received a unique BSSID. |
| 5 GHz mixed-mode WPA2 leg | Failed in the tested setup | The wired Pi’s WPA2-only profile timed out even with a unique test BSSID. Retest on r59 is open. |
| Enterprise WLANs and external RADIUS | Verified in part | Earlier builds exercised EAP-TLS on both bands, controller-driven Enterprise provisioning on 5 GHz, and r55 RADIUS port editing and rollback. |
| Additional Enterprise combinations | Implemented, unverified | Controller-driven 2.4 GHz Enterprise provisioning and broader endpoint, accounting and client combinations need hardware verification. |
| Hidden SSID, DTIM, U-APSD and PMF | Verified | the options test WLAN trials covered provisioning and hostapd verification. |
| 802.11k/v and band steering | Implemented, partly verified | Controller toggles and a local 2.4-to-5 GHz client transition passed separately. Controller-driven transition and reboot persistence are unverified. |
| Client isolation | Verified in part | 2.4 GHz same-band and cross-band blocking passed in hardware trials. Two-client 5 GHz same-band traffic and traffic after reboot remain unverified. |
| Minimum RSSI | Verified | Earlier hardware trials covered per-SSID acceptance and rejection, radio-wide control on both bands, and rollback. |
| Channel, width and transmit power | Verified in part | Earlier trials covered selected channels, widths and 12 dBm. Wider combinations depend on regulatory and hardware support. |
| Independent, conflicting per-SSID radio rates | Unsupported | The current rate settings apply at radio level. |
| Lock to AP | Verified | Earlier hardware trials covered locking, reboot replay and unlocking. Preservation across arbitrary WLAN batches remains unverified. |
| UniFi-delivered firmware flashing | Unsupported | UniCube tracks the offered AC In-Wall version for controller compatibility. Actual UniCube firmware updates use OpenWrt sysupgrade. |
| airCube ISP | Unverified | This image is built for the airCube AC. |

See `docs/compatibility.md` and `docs/hardware-validation.md` in the source archive for detailed evidence and revision history.
