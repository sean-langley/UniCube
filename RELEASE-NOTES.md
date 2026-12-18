# UniCube v0.2.2-r70 prerelease

UniCube lets an OpenWrt airCube AC join UniFi as an AC In-Wall (AC IW), the closest match for its usable port layout. This prerelease targets the airCube AC on OpenWrt 25.12.6, ath79/generic. Back up your settings before using the sysupgrade image on an existing OpenWrt installation.

## What changed

- **Opt-in UniFi SSH public keys.** UniCube validates key-only configuration pushes and updates its managed block in Dropbear. Existing local keys are preserved. The UniFi key list is site-wide, and acceptance is enabled locally per UniCube device.
- **Verified after flashing r70.** the test AP returned Online with the same enrollment, wired SSH, all three production SSIDs, and a full-duplex GbE uplink. Replayed UniFi pushes then added and removed a disposable Ed25519 key on the test AP. Dropbear accepted it after the add and denied it after removal. The original key file matched byte-for-byte, and wired SSH with the existing key still worked. Site-wide settings were untouched.

## Compatibility matrix

| Feature | Status | Tested scope |
| --- | --- | --- |
| Adoption, existing enrollment, wired SSH and GbE uplink | Verified on r70 | the test AP returned Online at its existing IP with the original key and enrollment. UniFi reported GbE. |
| SSH public-key add and remove | Verified on r70 with replay | Authenticated UniFi-format pushes, a fresh login with the disposable key, and denial after removal. |
| Live controller delivery of SSH key changes | Implemented, unverified | The site-wide key list stayed unchanged during the hardware replay. |
| Production SSIDs after reboot | Verified on r70 | All three production SSIDs passed live WLAN checks. |
| Lock to AP | Verified in earlier trials | Lock, reboot replay, and unlock. Preservation across arbitrary WLAN batches has partial coverage. |
| Personal Wi-Fi security | Verified on both bands in earlier trials | WPA2, WPA3 SAE, and both authentication paths in mixed mode. Some 5 GHz checks used a locally provisioned test WLAN. |
| Enterprise Wi-Fi and external RADIUS | Partly verified | Earlier EAP-TLS trials passed on both bands. UniFi provisioning and in-place RADIUS changes have selected 5 GHz coverage. |
| Port VLAN profiles | Verified for selected profiles | One tagged VLAN on Port 2 with native VLAN 1. IDs 2, 5 and 99 passed tagged traffic. VLAN 99 also passed reboot replay. |
| WAN and PoE output | Verified off on r63 | Switch and GPIO checks passed. The physical WAN jack is outside the emulated port map. |
| Radio settings, WLAN options, band steering and client isolation | Partly verified | Individual controller and client tests cover selected settings and band combinations. |
| Independent, conflicting per-SSID radio rates | Limited | Use a compatible shared radio rate plan. Independent conflicting rates are outside verified support. |
| UniFi firmware flashing | Unsupported | Actual UniCube upgrades use OpenWrt sysupgrade. |
| airCube ISP | Unverified | This firmware image targets airCube AC. |

See the [full compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.2.2-r70/docs/compatibility.md) for per-feature test evidence and remaining gaps.
