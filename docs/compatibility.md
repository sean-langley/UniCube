# UniCube compatibility and hardware validation

Target: Bedroom AP, airCube AC, OpenWrt 25.12.6, ath79/generic. Each row identifies the tested revision or scope and any remaining coverage gaps. Earlier results are carried forward as historical evidence.

| Setting or feature | Status | Evidence or remaining work |
| --- | --- | --- |
| Adoption, enrollment and wired SSH | Existing enrollment verified on installed v0.3.34 | After a wired sysupgrade, Bedroom AP returned Online at its original static address. The saved enrollment and authorized keys matched their pre-flash hashes, and wired SSH succeeded. Fresh adoption was covered in earlier hardware trials. |
| UniFi SSH public-key provisioning | Verified with authenticated replay on installed v0.3.1 | An on-device harness using isolated key files verified default add and removal, opt-out, and re-enable. A local regression verified that restricted local keys take precedence over duplicates sent by UniFi. The live SSH key and enrollment checksums matched the pre-flash values. |
| Live controller SSH key updates | Add, removal and opt-out verified on v0.3.6 | Bedroom AP denied a disposable Ed25519 key sent by UniFi while the local opt-out was active. The same key authenticated over wired SSH after restoring the default setting. Removing the key from UniFi revoked access and restored the original authorized-keys checksum. The original SSH key still worked and enrollment matched its baseline. Combined key and WLAN edits remain unverified. |
| UniFi firmware installation | Unsupported | The advertised firmware version is handled for controller compatibility. Install UniCube firmware through OpenWrt sysupgrade. |
| airCube ISP | Unverified | The r70 firmware image targets airCube AC. |
| LED and Locate | Fully supported | Previously verified on hardware, including the controller off switch. |
| Wired uplink and Port Manager | Fully supported for the mapped ports | Negotiated GbE and read-only uplink verified. The physical WAN port is outside the emulated port map. |
| SSID rename | Partially supported | Options Pilot verified from UniFi. Shared native helper verified locally on Bedroom AP. |
| Single-band, dual-band, and batch creation | Partially supported | The full r36 image created and paused VASM on both radios from UniFi. A direct helper test created and removed two distinct SSIDs across three BSSes. A temporary r37 diagnostic agent on the r36 firmware confirmed one UniFi push created two distinct SSIDs and a second push removed both. |
| WLAN Pause and Resume | Verified on the Bedroom AP-only VASM test WLAN on v0.3.33 | UniFi resumed VASM for the restart test and later acknowledged its removal. All five production BSSs passed post-cleanup checks. Removal is guarded against surviving BSS renumbering and saved client-lock conflicts. |
| WPA2 Personal | Verified on both bands | Earlier 2.4 GHz association passed. On installed r59 a wired Pi completed WPA2-PSK with CCMP on a locally provisioned 5 GHz WPA2-only BSS. |
| WPA3 Personal only | Verified on both bands | Fresh SAE with required PMF passed on the 2.4 GHz Options Pilot on r56 and on a locally provisioned 5 GHz test BSS on r59. |
| Mixed WPA2/WPA3 Personal | Both authentication paths verified on both bands | Earlier 2.4 GHz tests observed WPA2-PSK and SAE. Installed r59 verified SAE and WPA2-PSK in separate 5 GHz trials on locally provisioned mixed BSSes. The explicit WPA2 supplicant profile passed with optional PMF and with PMF disabled. |
| PMF, hidden SSID, DTIM and U-APSD | Partially supported | Options Pilot live verification exists. Shared creation maps fields and checks generated hostapd configuration. |
| 802.11k and BSS Transition | Partially supported | Shared creation maps and validates both. r28 enables missing BSS Transition support in basic wpad. r30 accepted the controller push for VASM with the shared helper’s hostapd option verification. Independent client roaming tests remain pending. |
| Radio channel, width and transmit power | Partially supported | Earlier hardware trials covered selected channel, width and 12 dBm cases. Firmware, regulatory and driver constraints limit coverage. |
| Radio-wide Minimum RSSI | Verified on installed r55 | Installed r54 acknowledged 5 GHz enable and disable. A temporary r54 candidate acknowledged a 2.4 GHz-only push. Installed r55 acknowledged combined-band enable and disable and restored Options Pilot. Local hardware trials verified client rejection on both radios and 5 GHz recovery. A forced dual-radio failure restored both saved and live thresholds. |
| Minimum data, beacon and management rates | 5 GHz provisioning, reboot and rollback verified | UniFi 6 and 12 Mbps presets applied to the Bedroom AP-only pilot. Hostapd configured its per-BSS minimum and ath10k-ct accepted the per-interface management rate. The 12 Mbps setting replayed after reboot. An injected failure after the 12 Mbps driver write restored 6 Mbps and preserved the saved WLAN state. A passive scan verified simultaneous 6 and 12 Mbps advertised basic rates on separate SSIDs. Actual beacon PHY transmit rates remain unverified. Earlier 2.4 GHz tests measured independent 6 and 12 Mbps beacons. |
| Two-port tagged VLAN profiles | Tagged traffic verified on both LAN ports | On v0.3.6, VLANs 2 and 5 each passed three of three tagged ICMP round trips through physical LAN 1 with both tags active. The installed helper applied and removed the test profile. A separate UniFi test verified profile application and expected switch memberships on both ports. LAN 2 also passed tagged traffic with a UniFi-applied profile on v0.3.6. |
| VLAN handling | Verified for one tagged VLAN on Port 2 with native VLAN 1 | r59 passed UniFi VLAN 99 apply, tagged Pi traffic, reboot replay and removal. r63 passed UniFi VLAN 2 apply, tagged Pi traffic and removal with WAN and PoE output off. A follow-up on installed r63 passed apply, three tagged Pi round trips, and removal for VLAN 5. Wired management remained on native VLAN 1. VLAN 2 replay and IDs outside 2, 5 and 99 remain unverified. |
| AirCube AC WAN and PoE output | Default off, verified on r63 | After the settings-preserving upgrade, the WAN switch membership and interfaces were absent. The saved setting and live GPIO both read off. Wired SSH, the original enrollment, the three production SSIDs and GbE uplink passed. Jack voltage was not measured. |
| Band steering | UniFi policy and reboot replay verified on v0.3.6 | Installed r49 accepted UniFi enable and disable on a Bedroom AP-only dual-band WLAN. The daemon registered only that WLAN's two interfaces and used 1,072 KiB RSS. A disposable local trial with the installed r49 daemon observed a BSS transition request and the Raspberry Pi moving from 2412 to 5180 MHz. The v0.3.6 steering replay init service is installed and enabled, and its helper and daemon match the read-only firmware image. On v0.3.6, UniFi enabled steering and resumed the dual-band Controller Matrix pilot on Bedroom AP. The agent acknowledged creation and usteer registered only the pilot interfaces. The Pi associated at 2412 MHz and switched to 5180 MHz after an explicit client scan. Hostapd recorded zero BSS Transition requests and responses, so that move establishes client connectivity on both bands rather than AP-directed steering. A follow-up on v0.3.6 verified reboot replay with steering enabled and a targeted AP-issued 802.11v request before and after reboot. After reboot the Pi logged receipt of dialog token 37, selection of the AP’s 5 GHz candidate, transmission of status 0, and association at 5180 MHz. Those requests were explicitly triggered through hostapd. A separate trial enabled Band Steering through UniFi on the same pilot and let the installed policy run with its default interval. The Pi captured two automatic 802.11v requests, accepted both, and completed the move from 2412 to 5180 MHz on the second attempt. The first 5 GHz association fell back to 2.4 GHz before the WPA handshake completed. On v0.3.6, a local trial registered only the two temporary interfaces and used 1,036 KiB RSS with 9,736 KiB available on the AP. The first runs on wlan0 did not complete the initial association. A repeat on the Pi’s wlan1 with native AirCube BSSIDs associated on 2412 MHz and then moved to the second test BSSID on 5180 MHz. The bus monitor saw a transition request, but the generic monitor does not prove that frame caused the move. A separate temporary configuration request timed out. Teardown and production WLAN attestation passed. |
| Client isolation | Functional | Stock r48 accepted and acknowledged UniFi enable and disable on the Bedroom AP-only 5 GHz test WLAN. A temporary candidate also passed UniFi dual-band enable and disable. Hardware traffic tests verified same-BSS blocking on 2.4 GHz and cross-band blocking and rollback. The closer Pi associated on the isolated 5 GHz BSS. The farther Pi supports channel 36 but did not associate, so two-client same-BSS blocking on 5 GHz is presumed functional and remains unverified. Startup rule replay passed separately. On v0.3.6 a phone and Pi joined the same Bedroom AP-only 5 GHz BSSID. Peer probes were blocked before and after reboot while the Pi had DHCP and gateway access and the AP could reach the phone. After disabling isolation from UniFi, the Pi received three of three ICMP replies from the phone over Wi-Fi and resolved its Wi-Fi MAC in the neighbor table. |
| Multicast to Unicast and client locks | Combined push, rollback and reboot verified | Bedroom AP applied the multicast setting with five ACL changes. The IoT WLAN kept client isolation disabled, matching the Office In-Wall AC. A forced failure restored the previous multicast setting and ACLs. After flashing v0.3.8, multicast and client locks persisted through reboot. |
| Management DHCP/static IPv4 with Lock to AP | Live agent restart and static restore verified on v0.3.33 | UniFi sent DHCP and one disposable client lock in the same push. After the AP leased its temporary address, the agent restarted before confirmation. It resumed the same transaction, verified the unchanged switch profile, applied the lock across six BSSs, and UniFi acknowledged the exact version. A reverse push restored static IPv4 and removed the test lock. |
| Interrupted DHCP, tagged VLAN and Lock to AP transaction | First-attempt rollback verified on installed v0.3.34 | After a live push applied DHCP, tagged VLAN 99 on LAN 2, and six test deny entries, the agent was restarted before commit. The first startup recovery restored static IPv4, default LAN 2, and the original deny lists. The interrupted version received no acknowledgment and the kernel logged no OOM kill. |
| Lock to AP | Multi-client batch and reboot verified | The patched agent applied one controller push with 21 lock removals for three clients. Bedroom AP booted the full v0.3.2 image with identical saved lock files, and all 33 saved actions matched live hostapd and its generated deny lists. Combined lock and unrelated WLAN edits have limited coverage. |
| SSID removal with client locks | Verified on Bedroom AP | One UniFi push removed both the legacy Options Pilot and a managed 5 GHz SSID. The full v0.3.4 image returned Online after reboot with all five production radio interfaces, live client locks, and both deleted SSIDs still gone. Removals that would renumber surviving OpenWrt interfaces are still guarded. |
| Enterprise WLAN provisioning | Partially supported | Installed r45 accepted controller-driven creation and removal of all three Enterprise modes on 5 GHz. The installed r44 helper verified 5 GHz renames with unchanged security and a post-reload RADIUS check. Installed r45 also accepted and acknowledged a controller-driven WPA2 Enterprise rename and its reversal on 5 GHz. WPA3 and mixed Enterprise renames have local helper coverage. Stock r46 accepted in-place WPA2 Enterprise to WPA3 Enterprise and back from UniFi on 5 GHz. The r46 helper also verified switching through mixed mode. Installed r55 applied and acknowledged an in-place WPA2 Enterprise RADIUS port change on 5 GHz and the reversal. A fresh EAP-TLS exchange succeeded on each endpoint. A forced failure on an actual UniFi port edit restored the previous live RADIUS port. The rejected inform response and additional endpoint combinations remain unverified. |

### v0.3.34 live rollback after an interrupted three-way push

The installed agent acquired a temporary DHCP lease, verified VLAN 99 tagged on the CPU and LAN 2 switch ports, and verified six deny entries for one disposable client. A temporary test hook interrupted confirmation before commit and restarted the agent. With the hook corrected to release the journal lock promptly, the first startup recovery restored the original static IPv4 settings, the default LAN 2 profile, and the original deny lists before controller cleanup. The interrupted version `b943d833a2aba900` received no acknowledgment and the kernel logged no out-of-memory kill. The initial run also withheld acknowledgment and logged no OOM kill, but required a retry after a Wi-Fi status timeout.

The wired upgrade and final cleanup checks verified the existing enrollment, wired SSH, full-duplex GbE, all three production SSIDs, and matching live and generated production deny lists. VLAN verification covered switch membership. The temporary lock and reservation were removed, VASM was paused, and VLAN 99 remained defined in UniFi.

### v0.3.33 live DHCP and client-lock restart

On the installed firmware, a single live UniFi push moved Bedroom AP to a reserved DHCP address and staged six deny entries for one disposable test client. The agent restarted after the lease arrived and before confirmation. The new process resumed the same journaled transaction and verified the requested switch profile without reprogramming it. UniFi accepted the exact configuration version, `c99b4b7a4d4ceac1`, after all six live deny entries were verified.

The reverse push restored the original static address and removed the disposable lock. The temporary reservation and test client profile were removed, and VASM was paused in UniFi and disappeared from the AP. Bedroom AP ended Online with its original enrollment and SSH key, a full-duplex GbE uplink, all three production SSIDs, and matching live and generated deny lists on all five production BSSs. This test restarted the UniCube process during a pending push. A wired sysupgrade and full reboot were verified separately.

### v0.3.4 mixed-band batch hardware check

The installed WLAN helper added and removed three BSSes in one transaction: a mixed WPA2/WPA3 SSID on both bands and a WPA3-only SSID on 5 GHz. A wired Raspberry Pi completed SAE on the mixed BSS at 2462 and 5180 MHz and on the WPA3-only BSS at 5180 MHz. A follow-up confirmed that the Pi could see the mixed 5 GHz BSSID, but its forced WPA2 attempt repeatedly failed association while SAE succeeded. A standalone 5 GHz WPA2-only control completed WPA2-PSK. A subsequent single mixed-mode 5 GHz SSID passed WPA2-PSK with a dedicated supplicant profile allowing only WPA-PSK and optional PMF. An earlier NetworkManager profile negotiated SAE despite asking for WPA2, so negotiated AKM was checked directly. In a separate removal sequence the helper removed the 5 GHz-only WPA3 SSID first, verified both mixed-mode interfaces remained, then removed the dual-band SSID. The production WLAN inventory, wireless and network configuration, enrollment, client-lock ledger, and GbE link passed the post-removal checks. This test used the installed helper directly.

### v0.3.8 multicast and client-lock provisioning

A live UniFi push on Bedroom AP applied Multicast to Unicast and five client ACL changes together. Hostapd showed multicast conversion enabled with client isolation disabled on the IoT WLAN, matching the Office In-Wall AC. In a separate helper test, an injected failure after applying a multicast change and adding a disposable ACL entry triggered rollback. The test verified the prior multicast setting, removal of the test entry from both live and generated deny lists, and matching checksums for the saved WLAN and lock files.

Shared multicast provisioning matches controller WLAN identity and band. The legacy pilot path takes the SSID from local configuration.

After a wired upgrade to v0.3.8, Bedroom AP returned Online with the original enrollment, wired SSH key, saved client locks, and a 1 GbE full-duplex uplink. All five interfaces for the three production SSIDs passed their checks, and the multicast setting survived reboot.

### v0.3.7 5 GHz per-SSID rates

The installed firmware candidate accepted UniFi's 6 and 12 Mbps presets on Controller Matrix, a 5 GHz WLAN assigned only to Bedroom AP. Each preset sent the same value for minimum data, beacon and management rates. Hostapd generated the pilot's per-BSS minimum and the ath10k-ct driver logged the matching management-rate command for its virtual interface. The 12 Mbps preset survived reboot and the controller-driven revert to 6 Mbps passed.

A one-shot test fault stopped a separate 12 Mbps apply after the driver write and before commit. The rollback restored the hostapd minimum and replayed the 6 Mbps driver setting 11 seconds later. The saved wireless state, enrollment, SSH keys and client locks matched their pre-test checksums. The pilot was paused and removed from the AP. Wired SSH, UniFi Online status, the full-duplex GbE uplink and all three production SSIDs passed after cleanup.

On the published v0.3.7 image, the installed provisioning helper brought up two test WLANs concurrently on 5 GHz channel 36. Hostapd and ath10k-ct applied the separate settings. A passive Raspberry Pi scan received beacons from both BSSIDs and verified that each advertised its configured rate as its only basic rate, 6 Mbps on one SSID and 12 Mbps on the other. The scan did not report the PHY transmit rate for individual beacons. Actual beacon transmit rates and other 5 GHz preset combinations remain unverified. Both pilots were removed and the production checks passed.

The published v0.3.7 sysupgrade image passed a wired SSH flash and reboot on Bedroom AP. After reboot, UniFi showed Bedroom AP Online under its original enrollment. Wired SSH worked with the original key, the uplink negotiated 1 GbE full duplex, and all five Wi-Fi interfaces for the three production SSIDs passed their checks.

### v0.3.4 live controller rate coverage

UniFi resumed and paused a disposable mixed-security 5 GHz SSID assigned only to Bedroom AP. The installed agent committed one interface creation and one removal. The same controller's dual-band Auto profile requested legacy rates on 2.4 GHz, while the AP was running OFDM-only with a 6 Mbps minimum. A RAM candidate passed the creation field comparison for Band Steering, then rejected the 1 Mbps minimum before changing Wi-Fi. The controller's manual 6 Mbps preset still specifies 11 Mbps legacy beacons, and the first observed OFDM-only preset specifies 12 Mbps. The running radio accepted a 6 Mbps OFDM-only probe and rejected the 11 Mbps legacy beacon request. A RAM candidate later applied the uniform 1 Mbps legacy policy after verifying that every requested 2.4 GHz WLAN explicitly used it. UniFi Resume created both bands of the mixed-security test SSID, and Pause removed both. On installed v0.3.4 with the radio aligned to the controller, a combined Resume added VASM and the dual-band test SSID in one three-interface transaction, and a combined Pause removed all three. A push with the older conflicting 12 Mbps VASM override rejected before changing Wi-Fi.

The installed v0.3.4 helper also accepted a two-interface 2.4 GHz creation batch with WPA2 and WPA3-only security, a shared 6 Mbps OFDM minimum, and 6 and 12 Mbps per-interface beacon overrides. The helper verified both overrides in hostapd before committing, and an independent read showed both values and the unchanged radio rate set. A follow-up matched both SSIDs to their running interfaces with iw and confirmed the 6 and 12 Mbps values in the corresponding hostapd blocks. No over-the-air capture was taken in this run. The cleanup removed both test interfaces and verified the original configuration and live client locks.

A temporary helper on v0.3.4 assigned persistent interface names to disposable 5 GHz WLANs. Removing the earlier WPA2 WLAN preserved the WPA3 WLAN on phy0-ap3 and its live deny entry. Creating a mixed-security WLAN reused phy0-ap2, and the survivor retained its name and deny entry after the second reload. Removing both restored the initial Wi-Fi configuration and client-lock ledger exactly. The helper test verified slot reuse and the deny list directly. A subsequent UniFi test with the temporary helper paused VASM on phy1-ap3 and verified the dual-band test SSID held phy1-ap4, then removed both of its interfaces. The installed helper was restored afterward.

### Installed v0.3.5 retest

Bedroom AP returned Online after the wired upgrade with the same enrollment, SSH key, client-lock ledger, and all three production SSIDs. UniFi resumed both test SSIDs in one three-interface transaction, removed the earlier VASM slot while the surviving 2.4 GHz interface stayed at phy1-ap4, then removed the two remaining test interfaces. With the installed helper, the Pi captured 125 beacons at 6 Mbps and 128 at 12 Mbps on channel 1, matched to the two temporary BSSIDs. Both WLANs were removed and the pre-test configuration and lock ledger matched afterward.

Installed v0.3.5 passed tagged traffic on VLANs 2 and 5 simultaneously on LAN 2, with three successful round trips per VLAN. The local helper then verified an in-place replacement with VLANs 5 and 99, rejection of an invalid replacement, and exact restoration of the switch configuration. UniFi Port Manager showed the Pi on LAN 2 at GbE, the speaker on LAN 1 at FE, and the uplink at GbE with its selection disabled. Tagged controller controls were disabled until the AP's Port VLAN option is enabled. A separate installed-helper transaction verified distinct lists on both LAN ports: VLAN 2 on LAN 1, VLAN 5 on both, and VLAN 99 on LAN 2. Native VLAN 1 was preserved and removal restored the original switch state. The v0.3.6 retest below covers physical LAN 1 traffic.

The v0.3.5 RAM agent accepted UniFi LAN 2 tags 2 and 5 with the production WLAN inventory attested, and the Pi returned three tagged pings on each VLAN. UniFi also replaced the active profile with tags 5 and 99, and the switch membership matched. One removal cleared the profile from UniFi. During a later run, restoring Allow All and turning off Port VLAN back-to-back left the local profile active despite Online status. The helper cleared it locally and the original membership passed verification. A staged follow-up logged the controller applying LAN 2 tag 5, then an empty profile after Allow All while Port VLAN remained enabled. The saved and runtime state stayed clear after Port VLAN was disabled and Bedroom AP remained Online.

### Installed v0.3.6 retest

Following a wired upgrade, Bedroom AP returned Online with the original enrollment, SSH access, client locks, all three production SSIDs, and a GbE uplink. The running agent and WLAN helper matched the firmware image. On LAN 2, UniFi applied tags 2 and 5 and the wired Pi returned three of three tagged pings on each VLAN. Allow All cleared both switch memberships and the saved profile before Port VLAN was returned to off. Native VLAN 1 remained in place. In a separate test on the same build, the installed helper applied VLANs 2 and 5 to LAN 1 only. The wired Pi returned three of three tagged pings on each VLAN. Removing the profile cleared both tags and restored the original untagged VLAN 1 configuration. UniFi profile application on LAN 1 was verified separately by checking switch membership.

On installed v0.3.6, an isolated Raspberry Pi supplicant profile allowing only WPA-PSK completed fresh WPA2-PSK handshakes against temporary mixed WPA2/WPA3 WLANs at 2412 MHz and 5180 MHz. Both negotiated PMF and matched the requested BSSID. The helper removed each WLAN and verified the production configuration afterward.

Installed v0.3.6 passed fresh 2.4 GHz WPA3 Enterprise EAP-TLS with required PMF. A separate mixed Enterprise test at 2412 MHz completed EAP-TLS with standard WPA2 Enterprise and SHA-256 Enterprise in separate associations to the same BSSID. FreeRADIUS confirmed Access-Accept for both. These WLANs were provisioned by the installed helper and removed afterward. UniFi subsequently created a Bedroom AP-only mixed Enterprise WLAN on 2.4 GHz. The wired Pi completed fresh EAP-TLS with each AKM on the same 2412 MHz BSSID. Switching the same WLAN to WPA3 Enterprise from UniFi yielded a fresh SHA-256 EAP-TLS handshake with PMF required. FreeRADIUS logged Access-Accept for all three associations. Wi-Fi Client VLAN Assignment had to be disabled on the temporary external RADIUS profile. With the default enabled, UniCube rejected the configuration before changing the running WLANs. Dynamic RADIUS VLAN assignment remains unsupported. Pausing the WPA3 Enterprise test SSID in UniFi removed exactly one BSS and the agent acknowledged the push. The five production BSSes, SSH and the 1 Gb/s uplink were verified afterward.

## Security evidence by radio

Hostapd reported CCMP for every active BSS in this read-only audit. An active configuration establishes the offered authentication methods. A fresh client authentication is a separate test.

| Mode | 2.4 GHz | 5 GHz |
| --- | --- | --- |
| WPA2 Personal, PMF disabled | Active on Planet Express Ship IOT. | No r30 BSS in this mode sampled. |
| WPA2 Personal, PMF optional | Active on Options Pilot, offering WPA-PSK and WPA-PSK-SHA256. | No r30 BSS in this mode sampled. |
| Mixed WPA2/WPA3 | Active on both main and guest production SSIDs. VASM creation also succeeded from UniFi. r37 applied mixed mode to Options Pilot with optional PMF. The Raspberry Pi completed WPA2-PSK and received a DHCPv4 ACK. Hostapd logged SAE and a completed four-way handshake during the iPhone mixed-mode trial. | Active on both main and guest production SSIDs. A dual-band UniFi push created VASM with mixed security on the full r36 image. On r38, hostapd reported an active station using SAE (AKM 00-0f-ac-8) on the 5 GHz production BSS after reboot. On r59, the local helper provisioned a scoped WLAN and fresh SAE and explicit WPA2-PSK associations passed. |
| WPA3 Personal only | r37 applied SAE-only and required PMF from UniFi on Options Pilot. On r38, hostapd logged a fresh SAE authentication and completed four-way handshake on the SAE-only pilot, with the active station reporting SAE (AKM 00-0f-ac-8). | r36 installed helper created a live SAE/CCMP BSS with required PMF in the same transaction. Fresh SAE with required PMF passed with a locally provisioned WLAN on r59. |
| WPA2 Enterprise | Fresh EAP-TLS passed on installed r45 using the local helper. | Installed r45 accepted UniFi create and remove pushes on channel 36 at 80 MHz. A closer wired Pi completed fresh EAP-TLS at 5180 MHz after the lab RADIUS secret was synchronized. |
| WPA3 Enterprise and WPA2/WPA3 Enterprise transition | Fresh r45 EAP-TLS passed on WPA3-only with required PMF and on mixed mode with each AKM forced in turn. The tests used the local helper. Installed v0.3.6 also verified UniFi creation in mixed mode, an in-place edit to WPA3 Enterprise, and fresh EAP-TLS as detailed above. | The installed r44 helper created, renamed and removed WPA3-only and mixed BSSes and verified the offered AKMs. Installed r45 accepted and acknowledged UniFi creation and removal of both modes on Bedroom AP. Hostapd reported WPA-EAP-SHA256 in WPA3-only and both AKMs in mixed mode. Fresh EAP-TLS passed on r45 with WPA3-only and with each mixed-mode AKM. Those handshakes used local helper-provisioned BSSes. |

### Installed r56 security advertisements

These were read from live hostapd after r56 booted. CCMP was reported
for all seven active BSSes. The audit collected no client handshake
evidence.

| Mode | 2.4 GHz, channel 1 | 5 GHz, channel 36 |
| --- | --- | --- |
| WPA2 Personal | Production IoT BSS advertised WPA-PSK. | Batch test BSS advertised WPA-PSK. |
| Mixed WPA2/WPA3 Personal | Main and guest BSSes advertised WPA-PSK, WPA-PSK-SHA256 and SAE with optional PMF. | Main and guest BSSes advertised the same three methods with optional PMF. |
| WPA3 Personal only | Options Pilot advertised SAE. | No SAE-only BSS active in this sample. |
| Enterprise | No Enterprise BSS active in this sample. | No Enterprise BSS active in this sample. See the r55 port change, EAP-TLS and forced rollback evidence. |

A fresh r56 Options Pilot association from the wired Raspberry Pi at
192.168.1.124 completed at 2412 MHz. The supplicant reported SAE, required
PMF and COMPLETED, with the BSSID matching Bedroom AP's pilot. Management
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

Bedroom AP was queried over wired SSH on December 11, 2026. This audit
checked live hostapd advertisements on seven active BSSes, independent
of the older association trials.

| Live security configuration | 2.4 GHz | 5 GHz |
| --- | --- | --- |
| WPA2 Personal | One BSS advertised WPA-PSK and CCMP. | One BSS advertised WPA-PSK and CCMP. |
| Mixed WPA2/WPA3 Personal | Two BSSes advertised WPA-PSK, WPA-PSK-SHA256, SAE and CCMP. | Two BSSes advertised the same authentication suites and CCMP. |
| WPA3 Personal only | Options Pilot advertised SAE and CCMP. | No SAE-only BSS was active in this sample. |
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
