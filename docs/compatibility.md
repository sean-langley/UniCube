# UniCube compatibility and hardware validation

IP addresses shown below are documentation examples.

Target: the test AP, airCube AC, OpenWrt 25.12.6, ath79/generic. Status applies to the named evidence. All applicable controller fields will be classified as more pushes are tested.

| Setting or feature | Status | Evidence or remaining work |
| --- | --- | --- |
| Adoption and enrollment | Fully supported | the test AP returned Online after the r49 wired upgrade at the original management IP. The saved enrollment checksum matched and the controller returned HTTP 200 to inform. |
| LED and Locate | Fully supported | Previously verified on hardware, including the controller off switch. |
| Wired uplink and Port Manager | Fully supported for the mapped ports | Negotiated GbE and read-only uplink verified. The physical WAN port is outside the emulated port map. |
| SSID rename | Partially supported | the options test WLAN verified from UniFi. Shared native helper verified locally on the test AP. |
| Single-band, dual-band, and batch creation | Partially supported | The full r36 image created and paused the test WLAN on both radios from UniFi. A direct helper test created and removed two distinct SSIDs across three BSSes. A temporary r37 diagnostic agent on the r36 firmware confirmed one UniFi push created two distinct SSIDs and a second push removed both. |
| WLAN Pause and Resume | Partially supported | r35 resumed and paused the single-AP the test WLAN WLAN from UniFi, removing its OpenWrt section on Pause. Removal is guarded against surviving BSS renumbering and saved client-lock conflicts. |
| WPA2 Personal | Partially supported | Verified on the options test WLAN and production WLANs. Complete generic provisioning matrix still pending. |
| WPA3 Personal and mixed WPA2/WPA3 | Partially supported | SAE authentication and four-way handshake observed on the options test WLAN. Two-band client authentication and batch confirmation still pending. |
| PMF, hidden SSID, DTIM and U-APSD | Partially supported | the options test WLAN live verification exists. Shared creation maps fields and checks generated hostapd configuration. |
| 802.11k and BSS Transition | Partially supported | Shared creation maps and validates both. r28 enables missing BSS Transition support in basic wpad. r30 accepted the controller push for the test WLAN with the shared helper’s hostapd option verification. Independent client roaming tests remain pending. |
| Radio channel, width and transmit power | Partially supported | Earlier hardware trials covered selected channel, width and 12 dBm cases. Firmware, regulatory and driver constraints limit coverage. |
| Radio-wide Minimum RSSI | Verified on installed r55 | Installed r54 acknowledged 5 GHz enable and disable. A temporary r54 candidate acknowledged a 2.4 GHz-only push. Installed r55 acknowledged combined-band enable and disable and restored the options test WLAN. Local hardware trials verified client rejection on both radios and 5 GHz recovery. A forced dual-radio failure restored both saved and live thresholds. |
| Minimum data and beacon rates | Partially supported | Requests are compared against the live radio. the test WLAN and the AC were matched at 12 Mbps during a reversible trial. Independent conflicting per-WLAN rates cannot be applied through the current radio-wide settings. |
| VLAN handling | Verified for tagged VLAN 99 on Port 2 | Installed r59 applied and removed the explicit UniFi override after post-boot radio convergence. The wired Pi passed three tagged round trips with zero loss. Native VLAN 1, the read-only uplink, wired SSH, enrollment and production WLANs passed. A direct fault-injection trial on the test AP restored the previous slot. Reboot with an active profile restored tagged membership from UniFi and passed tagged traffic. Other VLAN combinations remain open. |
| Band steering | Partially supported | Installed r49 accepted UniFi enable and disable on a single-AP dual-band WLAN. The daemon registered only that WLAN's two interfaces and used 1,072 KiB RSS. A disposable local trial with the installed r49 daemon observed a BSS transition request and the Raspberry Pi moving from 2412 to 5180 MHz. The client transition with UniFi-managed steering, reboot persistence, and sustained memory use remain unverified. |
| Client isolation | Functional | Stock r48 accepted and acknowledged UniFi enable and disable on the single-AP 5 GHz test WLAN. A temporary candidate also passed UniFi dual-band enable and disable. Hardware traffic tests verified same-BSS blocking on 2.4 GHz and cross-band blocking and rollback. The closer Pi associated on the isolated 5 GHz BSS. The farther Pi supports channel 36 but did not associate, so two-client same-BSS blocking on 5 GHz is presumed functional and remains unverified. Startup rule replay passed separately. Traffic after a full reboot with isolation active remains unverified. |
| Lock to AP | Partially supported | Earlier lock and unlock tests passed. New creation parses deny lists and replays saved locks after a reload. Live batch preservation still needs verification. |
| Enterprise WLAN provisioning | Partially supported | Installed r45 accepted controller-driven creation and removal of all three Enterprise modes on 5 GHz. The installed r44 helper verified 5 GHz renames with unchanged security and a post-reload RADIUS check. Installed r45 also accepted and acknowledged a controller-driven WPA2 Enterprise rename and its reversal on 5 GHz. WPA3 and mixed Enterprise renames have local helper coverage. Stock r46 accepted in-place WPA2 Enterprise to WPA3 Enterprise and back from UniFi on 5 GHz. The r46 helper also verified switching through mixed mode. Installed r55 applied and acknowledged an in-place WPA2 Enterprise RADIUS port change on 5 GHz and the reversal. A fresh EAP-TLS exchange succeeded on each endpoint. A forced failure on an actual UniFi port edit restored the previous live RADIUS port. The rejected inform response and additional endpoint combinations remain unverified. |

## Security evidence by radio

Hostapd reported CCMP for every active BSS in this read-only audit. An active configuration establishes the offered authentication methods. A fresh client authentication is a separate test.

| Mode | 2.4 GHz | 5 GHz |
| --- | --- | --- |
| WPA2 Personal, PMF disabled | Active on a production SSID. | No r30 BSS in this mode sampled. |
| WPA2 Personal, PMF optional | Active on the options test WLAN, offering WPA-PSK and WPA-PSK-SHA256. | No r30 BSS in this mode sampled. |
| Mixed WPA2/WPA3 | Active on both main and guest production SSIDs. the test WLAN creation also succeeded from UniFi. r37 applied mixed mode to the options test WLAN with optional PMF. The Raspberry Pi completed WPA2-PSK and received a DHCPv4 ACK. Hostapd logged SAE and a completed four-way handshake during the iPhone mixed-mode trial. | Active on both main and guest production SSIDs. A dual-band UniFi push created the test WLAN with mixed security on the full r36 image. On r38, hostapd reported an active station using SAE (AKM 00-0f-ac-8) on the 5 GHz production BSS after reboot. A controlled association on a scoped 5 GHz test WLAN remains open. |
| WPA3 Personal only | r37 applied SAE-only and required PMF from UniFi on the options test WLAN. On r38, hostapd logged a fresh SAE authentication and completed four-way handshake on the SAE-only pilot, with the active station reporting SAE (AKM 00-0f-ac-8). | r36 installed helper created a live SAE/CCMP BSS with required PMF in the same transaction. Fresh r36 association remains unverified. |
| WPA2 Enterprise | Fresh EAP-TLS passed on installed r45 using the local helper. | Installed r45 accepted UniFi create and remove pushes on channel 36 at 80 MHz. A closer wired Pi completed fresh EAP-TLS at 5180 MHz after the lab RADIUS secret was synchronized. |
| WPA3 Enterprise and WPA2/WPA3 Enterprise transition | Fresh r45 EAP-TLS passed on WPA3-only with required PMF and on mixed mode with each AKM forced in turn. The tests used the local helper. UniFi provisioning remains unverified. | The installed r44 helper created, renamed and removed WPA3-only and mixed BSSes and verified the offered AKMs. Installed r45 accepted and acknowledged UniFi creation and removal of both modes on the test AP. Hostapd reported WPA-EAP-SHA256 in WPA3-only and both AKMs in mixed mode. Fresh EAP-TLS passed on r45 with WPA3-only and with each mixed-mode AKM. Those handshakes used local helper-provisioned BSSes. |

### Installed r56 security advertisements

These were read from live hostapd after r56 booted. CCMP was reported
for all seven active BSSes. The audit collected no client handshake
evidence.

| Mode | 2.4 GHz, channel 1 | 5 GHz, channel 36 |
| --- | --- | --- |
| WPA2 Personal | Production IoT BSS advertised WPA-PSK. | Batch test BSS advertised WPA-PSK. |
| Mixed WPA2/WPA3 Personal | Main and guest BSSes advertised WPA-PSK, WPA-PSK-SHA256 and SAE with optional PMF. | Main and guest BSSes advertised the same three methods with optional PMF. |
| WPA3 Personal only | the options test WLAN advertised SAE. | No SAE-only BSS active in this sample. |
| Enterprise | No Enterprise BSS active in this sample. | No Enterprise BSS active in this sample. See the r55 port change, EAP-TLS and forced rollback evidence. |

A fresh r56 the options test WLAN association from the wired Raspberry Pi at
192.0.2.124 completed at 2412 MHz. The supplicant reported SAE, required
PMF and COMPLETED, with the BSSID matching the test AP's pilot. Management
remained on eth0 and production WLAN attestation passed. This adds a
client authentication result for WPA3-only Personal on 2.4 GHz.

On r56, a disposable 5 GHz mixed-mode WLAN was first assigned a BSSID
that duplicated the 2.4 GHz IoT BSS. The Pi's WPA2 and SAE attempts
timed out. A separate retry set a unique locally administered BSSID
on the disposable WLAN. The Pi then completed SAE at 5180 MHz with PMF
active. Its WPA2-only attempt still timed out. The original wireless,
management and enrollment checksums and production WLANs were verified
after removal. Live production BSSID duplication remains open.
