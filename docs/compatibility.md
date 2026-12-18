# UniCube compatibility and hardware validation

IP addresses shown below are documentation examples.

Target: the test AP, airCube AC, OpenWrt 25.12.6, ath79/generic. Each row identifies the tested revision or scope and any remaining coverage gaps. Earlier results are carried forward as historical evidence.

| Setting or feature | Status | Evidence or remaining work |
| --- | --- | --- |
| Adoption, enrollment and wired SSH | Verified on installed r70 | the test AP returned Online at the original management IP after the wired upgrade. The existing key and enrollment files matched the pre-flash hashes, and a fresh SSH connection succeeded. |
| UniFi SSH public-key provisioning | Verified with authenticated replay on installed v0.3.1 | An on-device harness using isolated key files verified default add and removal, opt-out, and re-enable. A local regression verified that restricted local keys take precedence over duplicates sent by UniFi. The live SSH key and enrollment checksums matched the pre-flash values. |
| Live controller SSH key updates | Implemented, unverified | The controller key list is site-wide. Replay left that list unchanged. Live delivery and combined key and WLAN edits remain unverified. |
| UniFi firmware installation | Unsupported | The advertised firmware version is handled for controller compatibility. Install UniCube firmware through OpenWrt sysupgrade. |
| airCube ISP | Unverified | The r70 firmware image targets airCube AC. |
| LED and Locate | Fully supported | Previously verified on hardware, including the controller off switch. |
| Wired uplink and Port Manager | Fully supported for the mapped ports | Negotiated GbE and read-only uplink verified. The physical WAN port is outside the emulated port map. |
| SSID rename | Partially supported | the options test WLAN verified from UniFi. Shared native helper verified locally on the test AP. |
| Single-band, dual-band, and batch creation | Partially supported | The full r36 image created and paused the test WLAN on both radios from UniFi. A direct helper test created and removed two distinct SSIDs across three BSSes. A temporary r37 diagnostic agent on the r36 firmware confirmed one UniFi push created two distinct SSIDs and a second push removed both. |
| WLAN Pause and Resume | Partially supported | r35 resumed and paused the single-AP the test WLAN WLAN from UniFi, removing its OpenWrt section on Pause. Removal is guarded against surviving BSS renumbering and saved client-lock conflicts. |
| WPA2 Personal | Verified on both bands | Earlier 2.4 GHz association passed. On installed r59 a wired Pi completed WPA2-PSK with CCMP on a locally provisioned 5 GHz WPA2-only BSS. |
| WPA3 Personal only | Verified on both bands | Fresh SAE with required PMF passed on the 2.4 GHz the options test WLAN on r56 and on a locally provisioned 5 GHz test BSS on r59. |
| Mixed WPA2/WPA3 Personal | Both authentication paths verified on both bands | Earlier 2.4 GHz tests observed WPA2-PSK and SAE. Installed r59 verified SAE and WPA2-PSK in separate 5 GHz trials on locally provisioned mixed BSSes. The explicit WPA2 supplicant profile passed with optional PMF and with PMF disabled. |
| PMF, hidden SSID, DTIM and U-APSD | Partially supported | the options test WLAN live verification exists. Shared creation maps fields and checks generated hostapd configuration. |
| 802.11k and BSS Transition | Partially supported | Shared creation maps and validates both. r28 enables missing BSS Transition support in basic wpad. r30 accepted the controller push for the test WLAN with the shared helper’s hostapd option verification. Independent client roaming tests remain pending. |
| Radio channel, width and transmit power | Partially supported | Earlier hardware trials covered selected channel, width and 12 dBm cases. Firmware, regulatory and driver constraints limit coverage. |
| Radio-wide Minimum RSSI | Verified on installed r55 | Installed r54 acknowledged 5 GHz enable and disable. A temporary r54 candidate acknowledged a 2.4 GHz-only push. Installed r55 acknowledged combined-band enable and disable and restored the options test WLAN. Local hardware trials verified client rejection on both radios and 5 GHz recovery. A forced dual-radio failure restored both saved and live thresholds. |
| Minimum data and beacon rates | Partly verified | The shared radio rate policy validates the requested preset. The 2.4 GHz the options test WLAN 12 Mbps beacon and replay were exercised in the r68/r69 work. Independent conflicting rates across BSSes are outside the verified support, including on 5 GHz. |
| Two-port tagged VLAN profiles | Tested, end-to-end verification incomplete | Installed r71 with a temporary VLAN trace accepted UniFi VLANs 2 and 5 on both LAN ports and reported the expected switch memberships. Tagged ICMP passed on both VLANs on LAN 2. LAN 1's existing speaker responded on native VLAN 1. Tagged LAN 1 traffic remains unverified without a VLAN-capable endpoint. The enabled-empty profile handoff correction is source-only. |
| VLAN handling | Verified for one tagged VLAN on Port 2 with native VLAN 1 | r59 passed UniFi VLAN 99 apply, tagged Pi traffic, reboot replay and removal. r63 passed UniFi VLAN 2 apply, tagged Pi traffic and removal with WAN and PoE output off. A follow-up on installed r63 passed apply, three tagged Pi round trips, and removal for VLAN 5. Wired management remained on native VLAN 1. VLAN 2 replay and IDs outside 2, 5 and 99 remain unverified. |
| AirCube AC WAN and PoE output | Default off, verified on r63 | After the settings-preserving upgrade, the WAN switch membership and interfaces were absent. The saved setting and live GPIO both read off. Wired SSH, the original enrollment, the three production SSIDs and GbE uplink passed. Jack voltage was not measured. |
| Band steering | Partially supported | Installed r49 accepted UniFi enable and disable on a single-AP dual-band WLAN. The daemon registered only that WLAN's two interfaces and used 1,072 KiB RSS. A disposable local trial with the installed r49 daemon observed a BSS transition request and the Raspberry Pi moving from 2412 to 5180 MHz. The client transition with UniFi-managed steering, reboot persistence, and sustained memory use remain unverified. |
| Client isolation | Functional | Stock r48 accepted and acknowledged UniFi enable and disable on the single-AP 5 GHz test WLAN. A temporary candidate also passed UniFi dual-band enable and disable. Hardware traffic tests verified same-BSS blocking on 2.4 GHz and cross-band blocking and rollback. The closer Pi associated on the isolated 5 GHz BSS. The farther Pi supports channel 36 but did not associate, so two-client same-BSS blocking on 5 GHz is presumed functional and remains unverified. Startup rule replay passed separately. Traffic after a full reboot with isolation active remains unverified. |
| Lock to AP | Multi-client batch and reboot verified | The patched agent applied one controller push with 21 lock removals for three clients. The test AP booted the full v0.3.2 image with identical saved lock files, and all 33 saved actions matched live hostapd and its generated deny lists. Combined lock and unrelated WLAN edits have limited coverage. |
| SSID removal with client locks | Verified on the test AP | One UniFi push removed both the legacy the options test WLAN and a managed 5 GHz SSID. The full v0.3.4 image returned Online after reboot with all five production radio interfaces, live client locks, and both deleted SSIDs still gone. Removals that would renumber surviving OpenWrt interfaces are still guarded. |
| Enterprise WLAN provisioning | Partially supported | Installed r45 accepted controller-driven creation and removal of all three Enterprise modes on 5 GHz. The installed r44 helper verified 5 GHz renames with unchanged security and a post-reload RADIUS check. Installed r45 also accepted and acknowledged a controller-driven WPA2 Enterprise rename and its reversal on 5 GHz. WPA3 and mixed Enterprise renames have local helper coverage. Stock r46 accepted in-place WPA2 Enterprise to WPA3 Enterprise and back from UniFi on 5 GHz. The r46 helper also verified switching through mixed mode. Installed r55 applied and acknowledged an in-place WPA2 Enterprise RADIUS port change on 5 GHz and the reversal. A fresh EAP-TLS exchange succeeded on each endpoint. A forced failure on an actual UniFi port edit restored the previous live RADIUS port. The rejected inform response and additional endpoint combinations remain unverified. |

## Security evidence by radio

Hostapd reported CCMP for every active BSS in this read-only audit. An active configuration establishes the offered authentication methods. A fresh client authentication is a separate test.

| Mode | 2.4 GHz | 5 GHz |
| --- | --- | --- |
| WPA2 Personal, PMF disabled | Active on a production SSID. | No r30 BSS in this mode sampled. |
| WPA2 Personal, PMF optional | Active on the options test WLAN, offering WPA-PSK and WPA-PSK-SHA256. | No r30 BSS in this mode sampled. |
| Mixed WPA2/WPA3 | Active on both main and guest production SSIDs. the test WLAN creation also succeeded from UniFi. r37 applied mixed mode to the options test WLAN with optional PMF. The Raspberry Pi completed WPA2-PSK and received a DHCPv4 ACK. Hostapd logged SAE and a completed four-way handshake during the iPhone mixed-mode trial. | Active on both main and guest production SSIDs. A dual-band UniFi push created the test WLAN with mixed security on the full r36 image. On r38, hostapd reported an active station using SAE (AKM 00-0f-ac-8) on the 5 GHz production BSS after reboot. On r59, the local helper provisioned a scoped WLAN and fresh SAE and explicit WPA2-PSK associations passed. |
| WPA3 Personal only | r37 applied SAE-only and required PMF from UniFi on the options test WLAN. On r38, hostapd logged a fresh SAE authentication and completed four-way handshake on the SAE-only pilot, with the active station reporting SAE (AKM 00-0f-ac-8). | r36 installed helper created a live SAE/CCMP BSS with required PMF in the same transaction. Fresh SAE with required PMF passed with a locally provisioned WLAN on r59. |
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
after removal. Installed r58 and r59 fixed the live production BSSID duplication.

Installed r59 repeated the disposable 5 GHz mixed-mode test using its
automatic, unique BSSID. The wired Pi completed SAE at 5180 MHz with PMF
active. The WPA2-only profile still timed out against the same BSS, so
the r56 duplicate BSSID does not account for that remaining failure.
Cleanup matched the original wireless, management and enrollment
checksums. Production WLAN attestation and GbE link checks passed.

The same Pi and 5 GHz BSSID completed WPA2-PSK on a disposable WPA2-only
r59 WLAN at 5180 MHz with CCMP. The Pi retained its wired route.
This isolates the observed WPA2 failure to the mixed-mode test setup.
The disposable WLAN was removed and the original configuration,
production WLAN attestation and GbE checks passed.

Installed r59 also passed a fresh WPA3-only Personal authentication on
a disposable 5 GHz BSS. The wired Pi reported SAE, required PMF and
COMPLETED at 5180 MHz. Hostapd advertised SAE and CCMP. The local
helper provisioned this BSS. Cleanup restored the saved configuration
and verified production WLANs and the GbE uplink.

A later r59 retest bypassed NetworkManager's security selection by
creating a temporary supplicant profile containing only WPA-PSK, RSN,
and optional PMF. The wired Pi completed WPA2-PSK in mixed mode at
5180 MHz on the expected BSSID. The earlier NetworkManager profile
with optional PMF had selected SAE instead. This verifies both
authentication paths on the 5 GHz mixed configuration across separate
r59 trials. The WPA2 test used a locally provisioned disposable WLAN.
Cleanup preserved the original configuration and production WLANs.

Installed r59 also passed an explicit WPA-PSK association on the
5 GHz mixed-mode lab BSS with client PMF disabled. The Pi reported
WPA2-PSK and COMPLETED at 5180 MHz on the expected BSSID, with no PMF
flag. Its management route remained on eth0. The local test helper
removed the BSS, restored the initial configuration checksums, and
passed production WLAN and GbE verification.

### Installed v0.3.0 radio and runtime audit

The test AP was queried over wired SSH on December 11, 2026. This audit
checked live hostapd advertisements on seven active BSSes, independent
of the older association trials.

| Live security configuration | 2.4 GHz | 5 GHz |
| --- | --- | --- |
| WPA2 Personal | One BSS advertised WPA-PSK and CCMP. | One BSS advertised WPA-PSK and CCMP. |
| Mixed WPA2/WPA3 Personal | Two BSSes advertised WPA-PSK, WPA-PSK-SHA256, SAE and CCMP. | Two BSSes advertised the same authentication suites and CCMP. |
| WPA3 Personal only | the options test WLAN advertised SAE and CCMP. | No SAE-only BSS was active in this sample. |
| Enterprise | No active Enterprise BSS sampled. | No active Enterprise BSS sampled. |

At about two hours of system uptime, seven samples taken ten seconds
apart showed the same agent PID, 1,608–1,612 KiB RSS, 1,876 KiB peak
RSS, and 10,860–14,920 KiB system MemAvailable. This measures resident
memory under the running configuration. A separate reading immediately
before the sample series showed 10,440 KiB MemAvailable. The kernel log
contained no OOM entries at inspection. The production WLAN
attestation and 1 Gbps full-duplex uplink checks passed after sampling.
Fresh association and a longer provisioning-load soak remain separate
tests.

Fresh client tests on installed v0.3.0 used temporary local WLANs and a
wired Pi with the Wi-Fi client pinned to the test BSSID.

| Authentication tested | 2.4 GHz, 2412 MHz | 5 GHz, 5180 MHz |
| --- | --- | --- |
| WPA2-only, WPA2-PSK | Completed | Completed |
| WPA3-only, SAE with required PMF | Completed | Completed |
| Mixed WPA2/WPA3, forced WPA2-PSK with optional PMF | Completed | Completed |
| Mixed WPA2/WPA3, SAE with optional PMF | Completed | Completed |


The temporary WLANs were removed. The network, wireless and enrollment
checksums matched after cleanup. Production WLAN attestation, wired
SSH, and the GbE uplink passed.

A later v0.3.0 check at 2 hours 34 minutes of uptime found the same
agent PID, 1,316 KiB RSS, 1,944 KiB peak RSS, and 14,260 KiB system
MemAvailable. The retained log had no OOM entries. Wired SSH,
production WLAN attestation, and the full-duplex GbE uplink still
passed. These observations cover the deployed v0.3.0 image only.
