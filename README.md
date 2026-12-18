# UniCube v0.3.34

UniCube brings UniFi management to the Ubiquiti airCube AC running OpenWrt. It uses a small native C agent and presents the device to UniFi Network as an **AC In-Wall (UAP-AC-IW)**. That model gives the closest match to the usable Ethernet layout and lets the airCube sit alongside genuine UniFi APs in the same site.

This release targets **airCube AC**, OpenWrt **25.12.6**, and **ath79/generic**. The firmware keeps wired SSH and uses a read-only GbE uplink with two downstream LAN ports. The physical WAN jack and 24 V PoE output default to off. Powering the airCube itself and configuring PoE output are separate functions.

## Install or upgrade

1. Confirm the device is an airCube AC already running OpenWrt. Use the airCube AC **sysupgrade** image. Initial conversion from stock Ubiquiti firmware requires the OpenWrt installation procedure.
2. Download the firmware and `SHA256SUMS` from the release. Compare the image's SHA-256 hash with the listed value.
3. Back up the running configuration and connect over wired Ethernet. For an existing UniCube installation, verify the backup includes the SSH keys and `/etc/unicube` enrollment and provisioning state.
4. Upgrade from OpenWrt using LuCI or `sysupgrade` with settings preservation enabled. Give the AP at least three minutes before checking wired SSH, Wi-Fi, and UniFi. An enrolled device should return under its existing device record. Fresh installations require enrollment and local UniCube configuration.

Use OpenWrt sysupgrade for future UniCube upgrades. UniFi can display an AC In-Wall compatibility version that differs from the installed UniCube firmware version.

## Compatibility matrix

**Verified** means the listed scenario passed on airCube AC hardware. **Partial** identifies the tested scope and what's left. **Unverified** means the path exists or is expected to work, with the missing evidence stated. Earlier revision results describe those specific tests.

| Feature | Status | Scope and caveats |
| --- | --- | --- |
| UniFi adoption, enrollment, device name, reboot | Verified | Existing enrollment and rename persistence verified on Bedroom AP. Controller-requested reboot tested. |
| Management DHCP and static IPv4 | Verified | UniFi switching and rollback passed. Existing static settings were preserved during the v0.3.34 upgrade. DHCP is the intended default for new deployments. |
| LED and Locate | Verified | Solid white, Locate blink, and controller LED off tested on hardware. |
| Port Manager, uplink and wired clients | Verified | Negotiated speeds, read-only GbE uplink, parent switch/port and downstream clients verified on the mapped ports. |
| One or several tagged VLANs | Verified on LAN 2, partial on LAN 1 | Controller-driven VLANs 2 and 5 passed tagged Pi traffic on LAN 2 in the r71 trial. LAN 1 showed expected tagged switch membership and retained untagged speaker traffic. Tagged LAN 1 forwarding needs a VLAN-capable client. Local two-port apply, forced rollback, removal and boot replay passed. |
| Native VLAN changes and other port modes | Unsupported | Keep management on native VLAN 1. The supported profile path handles explicit tagged lists on the two downstream ports with a read-only uplink. Access-port reassignment, uplink profile edits and unrestricted trunk behavior are outside that path. |
| WAN jack and PoE output | Disabled by default | WAN switch membership and PoE GPIO off were verified. The jack and its PoE controls are outside the emulated UniFi port map. Jack voltage was not measured. |
| Wireless clients and Wi-Fi Experience | Verified in earlier hardware tests | Associated clients and a link-quality-based experience score were reported to UniFi. The score is UniCube's estimate. |
| WLAN creation, rename, pause, removal and batch provisioning | Partial | Selected 2.4 GHz, 5 GHz, dual-band and multi-SSID controller pushes passed. The agent guards unexpected fields and checks apply results before acknowledging configuration. Arbitrary combinations have limited coverage. |
| WPA2 Personal, WPA3 SAE and WPA2/WPA3 mixed | Verified in tested cases on both bands | Both mixed-mode authentication paths passed. Some 5 GHz cases used a locally created test WLAN. |
| Enterprise and external RADIUS | Partial | EAP-TLS passed on both bands. Controller provisioning and in-place endpoint changes have selected 5 GHz coverage. Broader controller-driven 2.4 GHz, endpoint and accounting combinations are unverified. |
| Hidden SSID, DTIM, U-APSD and PMF | Verified in pilot trials | Tested controller changes and live hostapd settings. |
| Channel, width and transmit power | Partial | Selected channel, Auto, width and transmit power cases passed. Available settings depend on local regulatory constraints and driver behavior. |
| Minimum RSSI | Verified in tested cases | Association acceptance, rejection, and rollback tested. Radio-wide controls were exercised on both bands. |
| Minimum data, beacon and management rates | 5 GHz provisioning, reboot and rollback verified | UniFi 6 and 12 Mbps presets passed on a Bedroom AP-only 5 GHz WLAN. The 12 Mbps preset survived reboot, and a forced failure restored 6 Mbps. Actual 5 GHz transmit rates remain unverified over the air. Earlier 2.4 GHz tests measured separate 6 and 12 Mbps beacons over the air. |
| 802.11k/v and band steering | Partial | UniFi policy automatically moved the Pi from 2.4 to 5 GHz on the second attempt. Reboot replay and a targeted post-reboot transition also passed. |
| Client isolation | Partial | Same-BSS 2.4 GHz and cross-band traffic blocking passed. A phone and Pi on the same 5 GHz BSSID were isolated before and after reboot. Peer traffic returned when isolation was disabled in UniFi. |
| Multicast to Unicast and client locks | Combined push, rollback and reboot verified | Bedroom AP applied the multicast setting with five ACL changes. The IoT WLAN kept client isolation disabled, matching the Office In-Wall AC. A forced failure restored the previous multicast setting and ACLs. After flashing v0.3.8, multicast and client locks persisted through reboot. |
| DHCP and Lock to AP in one push | Live agent restart verified on v0.3.33 | After obtaining the DHCP lease, Bedroom AP resumed the pending transaction across an agent restart. UniFi acknowledged the exact original push after the client lock and switch profile passed verification. The reverse push restored static IPv4 and removed the test lock. |
| Interrupted DHCP, tagged VLAN and Lock to AP transaction | First-attempt rollback verified on v0.3.34 | A pre-commit agent restart restored static IPv4, the default LAN 2 profile, and the original client locks. UniFi received no acknowledgment for the interrupted version and the kernel logged no OOM kill. |
| Lock to AP | Multi-client batch and reboot verified | The patched agent applied one controller push with 21 lock removals for three clients. Bedroom AP booted the full v0.3.2 image with identical saved lock files, and all 33 saved actions matched live hostapd and its generated deny lists. Combined lock and unrelated WLAN edits have limited coverage. |
| SSID removal with client locks | Verified on Bedroom AP | One UniFi push removed both the legacy Options Pilot and a managed 5 GHz SSID. The full v0.3.4 image returned Online after reboot with all five production radio interfaces, live client locks, and both deleted SSIDs still gone. Removals that would renumber surviving OpenWrt interfaces are still guarded. |
| UniFi SSH public keys | Verified with replay | Enabled by default. On Bedroom AP running v0.3.1, authenticated replay with an isolated key file verified default add and removal, the local opt-out, and re-enabling after removing the opt-out marker. Live controller delivery remains unverified. |
| UniFi firmware installation | Unsupported | UniCube can record the offered compatibility version. Firmware installation uses OpenWrt sysupgrade. |
| Custom UniFi product model and icon | Unsupported | The controller uses the AC In-Wall model name and icon. |
| airCube ISP | Unverified, separate target | This release image is for airCube AC. An ISP test would need a suitable build, serial console and recovery image. |

See [detailed compatibility evidence](docs/compatibility.md), [hardware validation](docs/hardware-validation.md), and [provisioning behavior](docs/provisioning.md).

## Source and builds

| Path | Purpose |
| --- | --- |
| `src/` | Inform, enrollment, telemetry, and provisioning validation |
| `lab/` | OpenWrt apply, verification, and rollback helpers |
| `openwrt/` | Package and service integration |
| `firmware/aircube-ac/` | OpenWrt target configuration and hardware patches |
| `tests/` | Protocol and provisioning regression tests |
| `docs/upstream.md` | Upstream projects and license review |

Build against an OpenWrt 25.12.6 ath79/generic tree with the MIPS 24Kc toolchain and target mbedTLS, json-c, and zlib development files. The package staging entry point is `firmware/aircube-ac/stage-package.sh`. A full firmware build also uses the airCube AC patches under that directory. UniCube source is distributed under GPL-2.0-or-later. See [LICENSE](LICENSE).
