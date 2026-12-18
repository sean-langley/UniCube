# Hardware validation log

IP addresses shown below are documentation examples.

## December 9, 2026

- r29 AC test firmware was built with BSS Transition enabled in basic wpad and the shared batch WLAN transaction. SHA256SUMS covers the image, manifest, and build notes. The test AP remains on r26.
- A synthetic 44,721-byte batch ran through the standalone planner 20 times on the test AP and peaked at 984 KiB RSS. This excluded controller transport and radio reload.
- An on-device preflight with a valid first entry and invalid second entry exited 2. The saved wireless configuration, interface inventory, and boot identity matched their pretest state. UCI had no staged changes.
- A synthetic batch temporarily brought up two BSSes, one per band, with mixed and SAE-only security requested. The apply exited 1 before the injected failure point, so neither security mode was fully attested in this trial. The helper restored the saved wireless configuration and interface inventory. Existing WLAN checks, wired SSH, and enrollment checks passed. A sampled MemAvailable value during the transaction was 6,408 KiB. This is a sample, not a measured minimum.
- The last the test WLAN controller trial failed because r26 basic wpad rejected the generated `bss_transition` directive. The test WLAN is paused. The radio was restored to the original rates.

## Build and recovery evidence

The test image uses OpenWrt 25.12.6 for ath79/generic and carries the AC board profile. Apply the documented AC build configuration and the Minimum RSSI, MAC-list permission, and basic hostapd BSS Transition patches. The local r29 build log and manifest record the resulting package versions.

Keep the checksum-verified r26 image and an off-device settings backup with enrollment and SSH keys before deploying a candidate. Confirm a usable wired recovery route and the board's recovery procedure before flashing. Device-level validation still needs startup and idle memory samples, measurements during repeated UniFi provisioning and wireless traffic, and a 60-minute soak where practical.

### Recovery preflight

- Verified the known-working r26 sysupgrade image against its archived checksums.
- Generated a private 632,547-byte configuration backup off the test AP and verified the archive contains the network and wireless settings, Dropbear configuration and authorized keys, and UniCube enrollment state.
- Verified that the running board reports `ubnt,aircube-ac`. The r29 image is 6,750,479 bytes against a 16,121,856-byte firmware partition. This confirms image size headroom. Boot-time and runtime memory still require hardware validation.
- Wired SSH and protected checksum checks passed. Available memory was sampled at 8,768 KiB. Bootloader recovery access has yet to be exercised in this session.

### Batch creation regression and deployment readiness

- The source fixture `tests/wlan-create.c` checks 5 GHz-only creation, a shared SSID on both radios, and adding a separate SSID in the same push. It verifies stable interface section names and rejects invalid AutoIP and generated rule marks in later batch entries.
- Reproduce with `cc -std=c11 -Wall -Wextra -Werror src/wlan.c src/config-scope.c src/lock.c tests/wlan-create.c -o /tmp/unicube-wlan-create` from the source root, then run the executable.
- The board's r29 image compatibility test passed, but copied the image into RAM and temporarily stalled SSH and hostapd queries. Available RAM was sampled at 112 KiB during cleanup and 8,508 KiB after recovery. A future flash requires physical recovery access and the wired, radio-down staging procedure previously used for r26.

### r30 image preflight

- The OpenWrt build host's `fwtool` accepted the r30 metadata. It declares `ubnt,aircube-ac`, OpenWrt 25.12.6, `ath79/generic`, and compatibility version 1.0. The transferred image's SHA-256 matched its local manifest. The candidate is 6,750,479 bytes, the same size as r26 and r29.
- The r30 manifest contains `swconfig`, `kmod-ath9k`, `kmod-ath10k-ct-smallbuffers`, and `wpad-basic-mbedtls`. The build checked the compiled wpad for the BSS Transition and Minimum RSSI strings. These are image checks. Neither r30 boot nor runtime behavior has been verified.
- Both r30 and the known-working r26 recovery image passed their archived checksum checks. The protected settings backup remains off-device. The prior r26 flash procedure documents a wired link check, orderly radio shutdown, image and backup checksum checks, and a device-side compatibility check before writing.

### the test WLAN rate compatibility on r30

- The test AP's live 2.4 GHz hostapd reports supported rates starting at 6 Mbps and basic rates of 6, 12 and 24 Mbps. It has no explicit beacon-rate override. The test WLAN's saved UniFi preset requests a 12 Mbps minimum and advertises 12 Mbps beacons in the UI. The live the test WLAN creation attempt was rejected at `minrate_data`, before any change to the radio.
- Lowering the test WLAN minimum to 6 Mbps in the UniFi editor changes the advertised beacon rate to 11 Mbps. This still differs from the active radio profile. The trial edits were discarded, and the test WLAN remains paused. Matching a single rate field is insufficient to approve the controller push.
- The next rate trial should verify supported, basic, and beacon rates together. Retain the existing radio configuration unless all WLANs sharing the radio can use the requested profile, and validate the AP's supported beacon-rate behavior before acknowledging any push.

### r30 deployment and live provisioning

- The test AP booted r30 after a manual power cycle following the wired flash. The saved network, wireless, Dropbear and enrollment checksums matched. UniFi reported Online on the existing enrollment, the Ethernet uplink negotiated GbE, and all three production SSIDs returned.
- The test AP-only the options test WLAN accepted a UniFi rename and its reversal. A forced failure in the pilot helper restored its original configuration and enabled the runtime BSS.
- UniFi successfully provisioned the test WLAN on 2.4 GHz after a temporary change to 12 Mbps as the lowest supported and basic rate. The separate explicit beacon-rate trial failed during hostapd startup and was rolled back. The successful trial used the default beacon selection. A client association on the test WLAN was not measured.
- The test WLAN was paused and removed locally, the original rates and approved interface list were restored, and the pilot and production SSIDs returned. Pausing did not independently remove the test WLAN from the AP's approved inventory.

### r35 WLAN Pause and Resume

- r35 completed the wired upgrade with matching pre-upgrade checksums for management, wireless, Dropbear and enrollment settings. Wired SSH returned and the uplink negotiated 1000baseT.
- With the temporary 12 Mbps 2.4 GHz rate profile, UniFi Resume created the test WLAN. UniFi Pause removed its OpenWrt WLAN section and returned the approved interface inventory to the pre-test state. The controller push was verified by the agent.
- The radio trial was rolled back to the original rates. The test WLAN remained absent. All three production SSIDs and the options test WLAN were visible and the production WLAN attestation passed.

### r36 deployment and recovery

- The temporary r36 agent and helper applied and acknowledged one UniFi push for the test WLAN on channels 1 and 36. Pause removed both BSSes. The original rates and native interface inventory were restored.
- After flashing the full r36 image, wired SSH and all production SSIDs returned. The upgrade did not restore the enrollment file and native pilot startup link. Both existed in the verified backup. Restoring the saved UniCube state and enabling the service returned the same enrollment, with a controller inform result of 200.
- The running agent and helper match the installed image. A new stability run began after recovery. Its first sample reported 12,076 KiB available and 1,528 KiB UniCube RSS with WLAN health passing and zero logged OOM events.

### Installed r36 controller test

- UniFi Resume created both the test WLAN interfaces on the installed r36 image. The AP verified the push after channels 1 and 36 were serving the test SSID. Pause removed both instances and restored the approved native WLAN inventory.
- The test WLAN was returned to its paused, 2.4 GHz-only controller settings. The AP's original 2.4 GHz rates were restored. Network, wireless, Dropbear, and enrollment checksums match the pre-upgrade r36 capture. Production WLAN attestation, wired SSH, and the 1 Gb/s uplink passed.

### Installed r36 batch and memory test

- The installed helper created a hidden mixed WPA2/WPA3 SSID on both radios and a separate hidden WPA3-only SSID on 5 GHz in one transaction. A single removal transaction removed all three BSSes. Both operations used the 6 Mbps rate profile.
- Across 75 one-second samples during creation and removal, MemAvailable reached a minimum of 6,428 KiB. This is whole-system available memory during radio reload, distinct from the UniCube process RSS.
- Wireless, network, enrollment, and approved interface files matched their pre-test checksums. The production WLAN attestation and wired gigabit link passed. The helper was invoked directly, so the trial does not establish UniFi delivery and acknowledgment for two distinct SSIDs in one push.

### r37 compact-archive upgrade

- The wired r36-to-r37 upgrade restored the pre-upgrade network, wireless, Dropbear, and enrollment checksums, the saved WLAN snapshot, and the native-pilot startup link. The AP returned without a manual power cycle or file restoration. UniFi accepted its inform, all production SSIDs returned, and the uplink negotiated 1 Gb/s.
- The complete backup remained off-device. The archive staged for the upgrade excluded only historical test executables, which remain in that complete backup.

### Installed r37 security and stability observations

- On the hidden 2.4 GHz test AP-only the options test WLAN, the controller's WPA3-only push applied SAE with required PMF. Hostapd recorded a completed handshake in that SAE-only configuration. The station identity was not independently verified.
- Switching the options test WLAN to mixed mode through UniFi applied WPA-PSK and SAE with optional PMF. A Raspberry Pi forced to WPA2-PSK completed a fresh four-way handshake with the test AP BSSID. Hostapd first rejected the same station at −78 dBm against the −75 dBm minimum, then accepted a later attempt. The Pi's temporary profile was removed and its Wi-Fi was disabled again. The Pi's installed supplicant did not advertise SAE. A second WPA2 association on the Pi received a DHCPv4 ACK for 192.0.2.137 over the test BSS. The probe left the offered address unconfigured and verified that the route to the build host still used Ethernet. At 02:34:43 UTC during the iPhone mixed-mode trial, hostapd logged SAE authentication and a completed four-way handshake. The user reported that their iPhone could not connect in WPA3-only mode. The earlier WPA3-only handshake could not be attributed to the iPhone.
- The first ten soak samples span 9 minutes and 14 seconds on one boot. UniCube RSS was 1,560 KiB in each sample, system MemAvailable ranged from 10,488 to 14,372 KiB, and every production WLAN health check passed with zero OOM events in the sampled log. RSS measures resident memory and includes shared pages.
- The archived r37 sysupgrade image, source tarball, package manifest, and test notes passed all entries in SHA256SUMS.

### Enterprise package size experiment

- The OpenWrt 25.12.6 build tree cross-compiled the full mbedTLS wireless package for MIPS 24Kc. The resulting APK measured 839,881 bytes versus 485,154 bytes for the basic package from the same build, a difference of 354,727 bytes.
- The airCube AC target sets a 15,744 KiB image limit. APK sizes do not establish the size of a rebuilt SquashFS image or runtime memory use. The experiment restored the original build configuration and did not deploy the package on the test AP.

### Installed r38 upgrade and startup

- The test AP booted the 7,012,623-byte r38 image with full mbedTLS wpad. Wired SSH, the 1 Gb/s uplink, the options test WLAN, and all five production BSSes returned. Network, wireless, Dropbear, enrollment, and WLAN snapshot checksums matched the pre-upgrade capture.
- The boot log recorded 5 GHz enabled at 02:47:07 UTC and 2.4 GHz enabled at 02:47:24 UTC. The options test WLAN loaded at 02:47:39 UTC. Procd identifies the sole running UniCube PID as an instance of the boot-enabled native-pilot service. The generic service has no instance, so the manual start issued against that service did not launch the running agent. The native-pilot agent verified the scoped configuration and received controller HTTP 200 at 02:47:43 UTC.
- The options test WLAN came up in mixed mode with optional PMF and `sae_pwe=2`. A fresh iPhone WPA3-only association on r38 remains open.

At 02:52:13 UTC on r38, hostapd logged fresh SAE authentication and a completed RSN four-way handshake while the options test WLAN offered SAE only. The associated client reported AKM 00-0f-ac-8. Client identity was not independently verified.

### r37 and r38 soak comparison

- r37 recorded 26 samples from 02:17:52 to 02:43:30 UTC. UniCube RSS ranged from 1,444 to 1,560 KiB and MemAvailable from 10,488 to 15,376 KiB. One WLAN health sample failed during the scheduled r38 flash preparation, which deliberately stopped the radios. There were zero sampled OOM events.
- The first six r38 samples at 02:48:02–02:53:08 UTC recorded 1,396–1,496 KiB UniCube RSS and 12,056–15,644 KiB MemAvailable. Every production WLAN health sample passed and no OOM events were recorded. These are live workload observations. They do not isolate the memory cost of full wpad.

### Enterprise generator and lab readiness

- On installed r38, the OpenWrt generator exposes WPA-EAP, WPA-EAP-SHA256, their mixed combination, and a Suite B 192-bit mapping. These are generator capabilities. They do not establish that every mode is compiled into the installed hostapd or works with clients.
- The installed generator emits each authentication address with the same configured port and shared secret. Preserve per-server settings through a lossless representation or reject settings that cannot be represented. The native parser retains each server tuple.
- The private Raspberry Pi FreeRADIUS sandbox passed the EAP-TLS configuration check and bound UDP 1812 on the Pi's wired address with the test AP as its only configured client. The dedicated UniFi test profile exists. The disposable secrets have not been synchronized and no Enterprise SSID is assigned.

At 03:03:43 UTC, UniFi Network 11.1.61 sent the test AP-only WPA2 Enterprise creation push on 2.4 GHz. The names-only trace recorded `aaa.5.radius.auth.1.ip`, `aaa.5.radius.auth.1.port` and `aaa.5.radius.auth.1.secret`. The current Personal-only apply path rejected the WLAN as expected. The test network was paused afterward. No RADIUS authentication was attempted. Production WLAN attestation, wired SSH and the 1 Gb/s uplink passed. The dedicated lab profile and temporary Pi listener were configured with the same user-authorized lab secret.

### WPA2 Enterprise apply and rollback on r38

- A checksum-verified RAM candidate inspected the actual test AP-only UniFi push. The WPA2, CCMP, FT-disabled, RADIUS MAC authentication-disabled and server-record checks passed. The controller supplied a non-empty Personal-key field on the WPA-EAP WLAN. The candidate withheld acknowledgment and the controller pilot was paused.
- The current common WLAN helper directly created and removed a hidden WPA-EAP BSS with synthetic RADIUS settings on 2.4 GHz and on 5 GHz channel 36 at 80 MHz. The helper checked that hostapd enabled 802.1X, installed the ordered server tuples, and omitted Personal-key directives. Each trial restored the original wireless and inventory checksums.
- A separate 2.4 GHz trial forced a failure at the live RADIUS verification stage. Rollback removed the test BSS and restored the original wireless configuration and inventory. Production WLAN health, wired SSH and the gigabit uplink passed after the trial.
- The Pi completed an EAP-TLS exchange against the loopback lab RADIUS server with the expected certificate name and rejected it with a deliberate name mismatch. Both were wired/loopback tests. No client authenticated to a the test AP Enterprise BSS over Wi-Fi.
- The installed r38 agent was restored and matched the firmware copy. After the trials it reported 988 KiB RSS and the AP reported 11,020 KiB available memory. No synthetic test sections remained.

The Pi completed over-the-air EAP-TLS on a separate hidden 2.4 GHz WPA2 Enterprise trial BSS. The Pi reported WPA2/IEEE 802.1X/EAP and COMPLETED, and the test AP independently reported AKM 00-0f-ac-1 for an associated station. The Pi retained its Ethernet route, removed the temporary profile, and disabled Wi-Fi again. The helper removed the temporary BSS and restored the wireless, inventory, and enrollment checksums. This trial used a local helper plan and did not test a UniFi push.

The extended r38 soak captured two kernel OOM kills of hostapd at 03:18:50 and 03:20:06 UTC during the Enterprise trial period. Later production WLAN attestation passed. These events invalidate a conclusion that the full wireless package is stable under repeated WLAN changes.

### Slim external-RADIUS wpad trial

- The 512,506-byte MIPS package retains external RADIUS authentication and accounting, SAE, BSS Transition, and per-BSS Minimum RSSI. The wireless executable was staged in RAM on r38 with an automatic restore timer.
- Once the executable mode matched the stock binary, both radios returned and the five production BSSes passed attestation. The saved the options test WLAN had to be re-added after restarting wpad.
- A 5 GHz synthetic Enterprise add/remove cycle reached WPA-EAP and returned the production WLANs and pilot. Across 31 one-second samples, MemAvailable reached a minimum of 7,536 KiB. There were zero newly logged OOM kills and the uplink stayed at 1 Gb/s. This trial did not exercise EAP-TLS with the slim build.

### r39 controller-driven 5 GHz WPA2 Enterprise trial

- The RAM candidate reconciled the options test WLAN's attested SAE settings and created one WPA-EAP BSS from a test AP-only UniFi push. The AP reported channel 36 at 80 MHz and acknowledged the update after validating hostapd configuration.
- UniFi Pause removed one BSS and the agent acknowledged that push. Management network, wireless configuration, and enrollment checksums matched the r39 post-flash baseline. Wired SSH, gigabit link, and five production BSSes passed. MemAvailable after removal was 10,880 KiB.
- The Pi remained in scanning and did not authenticate on channel 36. The 2.4 GHz controller push reached preflight but requested a 1 Mbps minimum rate against the radio's configured 6 Mbps.

### Installed r40

- The wired upgrade preserved the network, wireless, Dropbear, and enrollment checksums. Both radios and three production SSIDs returned, the options test WLAN came back, and UniFi accepted the inform.
- The installed agent created and removed the test AP-only WPA-EAP pilot on 5 GHz from UniFi and acknowledged both transactions. The production WLAN attestation and wired link passed after cleanup. The first 87 one-second samples through cleanup reached 7,240 KiB minimum MemAvailable with zero logged OOM kills.
- After the test, UniFi Port Manager showed the test AP port 3 connected to the upstream switch at GbE with its selection control disabled. The controller-provisioned EAP-TLS client handshake still needs validation.

### WPA3 Enterprise candidate on r40

- The RAM-staged WLAN helper created and removed WPA3-only and mixed WPA2/WPA3 Enterprise BSSes on each band with the expected hostapd AKMs and PMF policy. The installed r40 firmware did not contain this candidate. These trials bypassed the controller.
- On a visible mixed Enterprise BSS at 2412 MHz, the Pi completed EAP-TLS using WPA2/IEEE 802.1X/EAP through its standard WPA-EAP profile. The Pi retained its wired route and the AP passed production WLAN attestation after removing the temporary BSS.
- With the client profile requiring `WPA-EAP-SHA256`, the Pi stayed in scanning with WPA3-only and mixed Enterprise. The Pi uses the `brcmfmac` driver and wpa_supplicant 2.10. Its capability query reported `WPA-EAP` and `AES-128-CMAC` but did not list `WPA-EAP-SHA256`. That query does not establish why selection failed. WPA3 Enterprise association and UniFi-driven end-to-end EAP-TLS remain unverified.

### Installed r45

- The test AP booted r45 with its existing network, SSH and enrollment. All five production BSSes returned, the uplink negotiated 1 Gb/s full duplex, and the WPA3-only the options test WLAN's deny list matched its saved snapshot.
- UniFi created and removed the scoped 5 GHz WPA2 Enterprise pilot. The agent verified both transactions.
- Across 18 production WLAN checks, the UniCube PID stayed constant with 1,384 KiB RSS. MemAvailable ranged from 9,464 to 13,604 KiB, and the kernel reported no OOM events.
- A corrected full scan matched the Pi's results against the AP's live BSSIDs. The test AP was visible at −69 dBm on 2.4 GHz and −83 to −84 dBm on 5 GHz.
- With a full scan and a fresh profile for each trial, the Pi completed 2.4 GHz EAP-TLS on WPA2 Enterprise, WPA3 Enterprise with required PMF, and mixed Enterprise with each of the two AKMs forced in turn. The supplicant reported COMPLETED and the lab server reported EAP Success and Access-Accept in all four cases. The helper removed the test BSS after each trial and verified production Wi-Fi and saved state. The Pi kept its wired route. These four BSSes used local provisioning.
- A full-scan retry on the UniFi-provisioned 5 GHz WPA2 Enterprise pilot remained in scanning. UniFi Pause removed the pilot and the production BSSes, the options test WLAN, and GbE link passed the final checks.

- Installed r45 accepted UniFi creation and removal of the test AP-only WPA3 Enterprise and mixed WPA2/WPA3 Enterprise pilots on 5 GHz. Hostapd reported WPA-EAP-SHA256 for WPA3-only and both AKMs for mixed mode. The test pilot was restored to paused WPA2 Enterprise. Wired SSH, the options test WLAN, all five production BSSes and the GbE uplink passed afterward. Fresh 5 GHz EAP-TLS remains unverified.

- In a negative 2.4 GHz EAP-TLS test with the wrong expected server certificate name, the listener received 10 requests, sent two Access-Reject responses and issued no Access-Accept. Production WLAN checks passed after cleanup.
- The locally provisioned 5 GHz WPA2 Enterprise control used the same RADIUS fixture as successful 2.4 GHz tests. The Pi saw the beacon at −83 dBm and remained in scanning. The listener was ready with zero requests. Cleanup restored the production WLANs and saved configuration.
- Installed r45 accepted a UniFi rename of the active 5 GHz WPA2 Enterprise pilot and the reverse rename. Both were reported as edits and acknowledged. Hostapd retained WPA-EAP. UniFi Pause removed the pilot and acknowledged removal. The network, wireless, Dropbear and enrollment files matched their pre-flash hashes. Available RAM was 10,452 KiB after cleanup, with no kernel OOM event.
- An r45 hardware trial injected an explicit failure after a temporary 5 GHz WPA2 Enterprise rename reloaded Wi-Fi. The unchanged rollback code restored the original test SSID, WPA-EAP, wireless file and interface inventory. The stock helper remained identical to the firmware copy. Cleanup removed the pilot and the RAM-only fault helper. Production WLANs, the options test WLAN, wired SSH and the gigabit uplink passed. Available RAM after removal was 12,840 KiB.
- The closer Pi at 192.0.2.124 completed fresh EAP-TLS on the UniFi-provisioned r45 WPA2 Enterprise pilot, at 5180 MHz and −43 dBm. The lab server logged EAP Success and Access-Accept after its shared secret was synchronized. The Pi retained the Ethernet route to the test AP throughout.
- The closer wired Pi completed EAP-TLS at 5180 MHz on an r45 WPA3 Enterprise BSS with required PMF and on a mixed Enterprise BSS using each AKM in turn. The supplicant reported SHA-256 in the protected mixed trial and WPA2/IEEE 802.1X/EAP in the explicitly configured legacy trial. RADIUS logged EAP Success and Access-Accept on all three attempts. These BSSes were created by the local helper. The Pi retained Ethernet access, the test BSSes were removed, and production WLAN attestation passed.

### Installed r46

- The wired flash preserved network, WLAN, Dropbear and enrollment hashes. The stock agent and helper booted, the options test WLAN recovered its WPA3-only configuration and deny list, and the uplink negotiated 1 Gb/s full duplex.
- On installed r46, UniFi changed the active test AP-only 5 GHz Enterprise pilot from WPA2 to WPA3 and back. Both were acknowledged as edits. Hostapd offered the expected AKM after each edit. Pause removed the pilot and the agent acknowledged removal.
- The installed helper also completed WPA2 → WPA3 → mixed → WPA2 on a temporary 5 GHz BSS. One hundred available-memory samples ranged from 8,456 to 15,640 KiB, with zero kernel OOM events. The final post-controller audit measured 11,132 KiB available and 1,016 KiB UniCube RSS. Production configuration and enrollment matched the pre-flash hashes.

### Scoped client isolation probe

- Two clients on the same 2.4 GHz BSS exchanged 2 of 2 IPv4 pings with isolation disabled. Hostapd returned OK for a runtime `SET ap_isolate 1`, but forwarding continued (2 of 2 replies). Creating the BSS with `ap_isolate=1` blocked forwarding (0 of 2 replies) after both clients completed association. A provisioning transaction must verify forwarding or re-create the BSS with the requested flag before acknowledging. The 5 GHz same-BSS trial did not reach a two-client baseline because the farther Pi failed to associate. Production attestation passed after cleanup.

- Installed r46 accepted an `nft --check` transaction for a bridge forward chain matching a named pair of test interfaces. The transaction was discarded and `nft list tables` still showed only the existing `inet fw4` table. This proves the running kernel accepts the scoped rule, but does not establish that the rule sees traffic between associated clients.
- Both Raspberry Pi test clients reached the test AP through Ethernet. The Pi at 192.0.2.16 exposed one soft-blocked Wi-Fi interface. The closer Pi at 192.0.2.124 exposed two unblocked Wi-Fi interfaces. No Pi network settings were changed by this check.
- On r46, the two Raspberry Pis associated to temporary BSSes on 2412 MHz and 5180 MHz on a dedicated bridge. Both retained Ethernet routes to the test AP. The 2.4 GHz client received 2 of 2 IPv4 ping replies from the 5 GHz client before the rule, 0 of 2 with the rule active, and 2 of 2 after rule removal. Counters increased in both directions. The AP removed the temporary BSSes and bridge, preserved network, wireless, and enrollment file hashes, and passed production WLAN attestation. Available memory was 9,260 KiB after cleanup. This was a local rule test, separate from UniFi provisioning.

### r47 controller isolation and shared-radio rates

- With the temporary diagnostic agent, saving Manual mode with Band Steering off allowed UniFi to enable isolation on the test AP-only 5 GHz Batch WLAN. The transaction was acknowledged and its generated BSS reported `ap_isolate=1`. Restoring Auto returned that BSS to `ap_isolate=0`. The stock agent was restored.
- A subsequent dual-band Batch push with Band Steering saved off passed the field that previously rejected `no2ghz_oui`. It was rejected in preflight because the requested 2.4 GHz data rate was 1 Mbps and the live supported rate floor was 6 Mbps. The 6 Mbps per-WLAN preset in UniFi still indicated 11 Mbps beacons. Those edits were discarded.
- The local candidate helper created an isolated test BSS on each band. Two Pi clients associated and received 0 of 2 cross-band ping replies with isolation active. Clearing both BSS settings and the bridge rules returned 2 of 2 replies after reassociation. The installed startup service also recreated both bridge rules after they were removed in a separate replay test. These results do not establish UniFi dual-band provisioning or actual reboot persistence.

### Dual-band controller isolation with live rate validation

- A temporary MIPS candidate on r47 checked newly explicit rates on the existing 5 GHz BSS against live radio settings. With Band Steering off and a guarded 12 Mbps profile on the test AP's 2.4 GHz radio, UniFi added the second Batch BSS and the agent acknowledged the push.
- UniFi enabled and then disabled isolation on both BSSes. The agent acknowledged each two-BSS edit. Enable installed a bridge rule for each direction between the two BSSes. Disable set both isolation flags to zero and removed the rules before the rate watchdog ran.
- Restoring the 5 GHz-only controller profile and rolling back the temporary radio profile returned the test AP to the original 6 Mbps rate floor with the stock r47 agent. Production WLAN attestation and the wired gigabit link passed. Client traffic was measured in the separate local helper trial. Actual reboot persistence of an active dual-band controller policy remains open.

### r49 steering prerequisite

UniFi scoped the batch test SSID to the test AP. Enabling its second band with
Band Steering off generated a 2.4 GHz creation request with a 1 Mbps data
rate floor. The r49 preflight rejected that request because the live radio
has a 6 Mbps floor. The original 5 GHz BSS remained live and the controller
setting was then restored to 5 GHz only.

With a temporary, guarded 12 Mbps 2.4 GHz profile and matching UniFi
preset, r49 brought up the test AP-only Batch WLAN on channels 1 and 36.
Enabling Band Steering in UniFi registered exactly phy1-ap3 and phy0-ap2
in the packaged daemon. Daemon RSS was 1,072 KiB, peak RSS 1,088 KiB, and
system MemAvailable 6,812 KiB at that check. Disabling steering from UniFi
removed the daemon and its ubus object. No live client transition or boot
replay was attempted in this controller-driven trial.

In a separate disposable isolated-BSS trial using the installed r49 daemon,
the AP registered only the two temporary interfaces and emitted a BSS
transition request. The test Pi did not reach a confirmed initial 2.4 GHz
association in this run, so the request cannot be counted as a successful
client transition. Cleanup and production WLAN attestation passed.

Repeating the isolated trial with the Pi initially pinned to the 2.4 GHz
test BSSID passed with the packaged r49 daemon. The Pi reported COMPLETED
at 2412 MHz and then at 5180 MHz after the pin was cleared. The AP observed
a BSS transition request and logged the Pi leaving the 2.4 GHz test node.
These temporary BSSes were locally created. Cleanup and production WLAN
attestation passed.

After restoring the original test WLAN and Port VLAN toggle, stock r49
continued rejecting the controller push. A temporary cross-compiled agent
recognized the equivalent configuration after verifying live ACLs, logged
scoped configuration verified, and received HTTP 200 on inform. The trial
then restored both stock files. This verifies recovery with the temporary
candidate and does not verify a port-profile push.

On the full r50 image, the first post-boot pushes reached UniFi but were
rejected while the temporary the options test WLAN was absent. After restoring
the pilot from its saved configuration, r50 verified the equivalent
configuration and live ACLs. A refreshed UniFi Devices view showed the test AP Online at 192.0.2.240, with its GbE uplink on the upstream switch.
Port Manager showed the wired Pi on the test AP port 2 at GbE and the
uplink selection disabled. No VLAN policy was changed in this check.

A switch-only trace on r50 showed that enabling the test AP's Port VLAN
toggle alone emitted the site VLAN catalog (1, 2, 5, and 99), along with
the two port names and switch operation modes. The emitted VLAN 99 catalog
entry alone therefore cannot authorize tagged membership on Port 2. The
toggle was restored. The separately saved per-port override still needs a
complete trace to establish whether it contains a distinguishable assignment.

The follow-up trace compared 20 switch records byte for byte for the
enabled toggle before and after saving the Port 2 custom VLAN 99
override. All 20 matched. This establishes that the captured switch
records do not distinguish the override. It does not rule out signaling
elsewhere in inform metadata or another record family. Port 2 and the
device toggle were restored. VLAN 99 membership stayed empty and
production WLAN attestation passed.

The follow-up r50 diagnostic compared complete system_cfg strings in
memory. The enabled-toggle push and the subsequent Port 2 override push
were byte-identical. Both carried only the same six outer JSON field
names: _type, cfgversion, system_cfg, blocked_sta, mgmt_cfg, and
server_time_in_utc. The diagnostic did not yet compare the values inside
mgmt_cfg, so it cannot rule out an assignment there. The controller's
original port settings were restored after the comparison.

With outer values compared in memory, the Port 2 override kept cfgversion,
system_cfg, blocked_sta, and mgmt_cfg unchanged in the observed r50 inform
exchange. Only the server timestamp changed. The original port settings
were restored, VLAN 99 membership stayed empty, and production WLAN
attestation passed. The temporary diagnostic was removed from the source.

The r51 station-management trace captured two adjacent 5 GHz Minimum RSSI
settings. UniFi displayed −80 dBm when the enabled `na` record encoded
15, and −79 dBm when it encoded 16. Load balancing was false. These
samples agree with subtracting 95 from the encoded value. The −80 dBm
controller setting was restored after capture. This diagnostic did not
change hostapd or exercise radio apply.

A temporary r52 candidate applied the requested −80 dBm radio-wide
threshold on 5 GHz. The 2.4 GHz value remained zero. Disabling the option
from UniFi restored zero on 5 GHz and the agent verified the push. A
separate direct helper test forced failure after −79 dBm became live.
Rollback restored the saved configuration checksums and live zero
threshold. Wired SSH, the options test WLAN, five production BSSes, and the GbE
uplink passed. Client acceptance and rejection at the radio-wide
threshold were not measured in this trial.

Installed r53 accepted fresh UniFi 5 GHz Minimum RSSI enable and
disable pushes. UCI and the generated hostapd configuration showed
−80 dBm and then zero. The 2.4 GHz setting stayed at zero. UniFi showed
The test AP Online at its original address, with its GbE uplink on the upstream switch. Production WLAN attestation passed. After disable,
agent RSS was 1,588 KiB, peak RSS 1,800 KiB, and available system RAM
13,440 KiB. This test verified configuration and acknowledgment.

A 111-second r53 observation after the RSSI test sampled 12 points.
The agent stayed at 1,532 KiB RSS with a 1,800 KiB peak. Available system
memory ranged from 7,672 to 9,872 KiB. The agent PID and boot ID stayed
constant, the wired uplink stayed at 1 GbE, and the options test WLAN and
production WLAN attestation passed at the end. No kernel OOM events
were observed. This was a short observation under the current WLAN
configuration.

The extended r53 run sampled 31 points over 303 seconds. Agent RSS
ranged from 1,532 to 1,540 KiB with a 1,800 KiB peak. Available system
memory ranged from 7,132 to 12,100 KiB. The agent PID and boot ID remained
constant and the wired uplink negotiated 1 GbE in every sample. Options
Pilot and production WLAN attestation passed at the end, and the kernel
log showed no OOM events.

On corrected r54, the closer Pi associated to a visible disposable
5 GHz BSS at both −90 and −30 dBm when the threshold was passed only
in the dynamic BSS file. The global radio configuration was still at
zero. This test does not exercise a threshold set on the parent radio.
A hidden-BSS run did not associate at −30, but supplied no hostapd
RSSI rejection record and is inconclusive. The test BSS was removed.

The corrected r54 parent-radio test passed. The closer wired Pi completed
WPA2 association on the disposable BSS at 5180 MHz with the parent radio
set to −90 dBm. At −30 dBm hostapd logged rejected associations with
measured RSSI between −44 and −33 dBm, and the Pi did not connect.
Returning to −90 dBm allowed a fresh association. The guarded local
radio helper then restored disabled (zero), removed the disposable
network, and passed the production WLAN, the options test WLAN and GbE checks.
This hardware enforcement trial used the local radio helper. UniFi
apply and disable were tested separately on installed r53.

Corrected r54 also accepted the Pi on the 2.4 GHz test BSS at −90 dBm.
At −10 dBm hostapd rejected it at measured −26 to −27 dBm. The subsequent
client reassociation did not complete. The live disabled threshold and
production Wi-Fi were restored, and temporary UCI staging was reverted.
A separate UniFi 2.4 GHz capture at −80 dBm emitted the enabled
`stamgr.1` record, radio `ng`, encoded RSSI 15 and load balancing false.
The controller setting was restored to disabled after capture.

The temporary dual-band agent on r54 processed a UniFi 2.4 GHz-only
Minimum RSSI request. The live 2.4 GHz threshold reached −80 dBm
while 5 GHz stayed at zero. The options test WLAN was temporarily absent during
the 2.4 GHz reload. After disabling the threshold in UniFi, both radios
reported zero, the configuration was verified, the options test WLAN was live
and production WLAN and GbE checks passed. A combined push across both
radios has not yet been validated on hardware.

The temporary r54 dual-radio candidate also accepted one UniFi push
setting both bands to −80 dBm, and a second push disabling both. After
the reload, the wired uplink and
production WLAN checks passed on the test AP. A separate helper fault
test verified that both distinct thresholds (−79 dBm on 5 GHz and
−78 dBm on 2.4 GHz) became live before the injected failure. Rollback
restored both thresholds to zero and preserved the saved wireless,
network and enrollment checksums. The options test WLAN returned after the
2.4 GHz readiness retry.

Installed r55 resumed the test AP-only WPA2 Enterprise pilot on
5180 MHz. The first test reached the primary lab server but received
invalid Message-Authenticator diagnostics. After a private synchronization
of the dedicated lab secret, a fresh EAP-TLS exchange passed. UniFi
changed the authentication port from 1812 to 18122 and back without
removing the BSS. r55 verified and acknowledged both edits and the Pi
completed fresh EAP-TLS on each tested port while retaining its wired
route. The primary listener logged two Access-Accept and EAP Success
records and the alternate listener logged one of each. The original
profile was restored, UniFi paused the pilot, and production WLAN
attestation and the GbE uplink passed.

A separate forced-failure test on r55 used a disposable Enterprise WLAN
and a synthetic credential. The edit helper verified port 18122 in live
hostapd configuration, then an injected failure aborted before commit.
Rollback restored the previous port 18121 and matched the saved wireless,
candidate, inventory, network and enrollment checksums. Removing the test
WLAN returned the original inventory and production WLAN attestation
passed. This used the local transaction helper and did not test failure
acknowledgment from UniFi.

### r55 tagged VLAN 99 retest

The wired Raspberry Pi at 192.0.2.124 was learned on hardware switch port
5 (UniFi Port 2). Temporary local VLAN 99 membership for the CPU and Pi
port passed three tagged ICMP round trips with zero loss. The Pi kept its
untagged management route on eth0. A separate Pi-initiated probe received
ICMP Destination Port Unreachable from the AP, confirming the tagged
request reached it. Cleanup restored the original switch membership and
PVID. The production WLAN attestation passed and the uplink remained at
1000baseT. This test used local switch configuration. UniFi-driven port
profile apply and removal remain unverified.

### r55 runtime sample

The 6,816,015-byte sysupgrade image, source archive, manifest and test
notes matched the local SHA256SUMS. At about 26 minutes after boot, five
samples over 16 seconds showed the same UniCube PID and steady 1,608 KiB
RSS. The process high-water RSS was 1,940 KiB. Available system memory
ranged from 6,088 to 7,168 KiB during the five samples, compared with
9,460 KiB in the post-boot check. This kernel exposed neither smaps nor
smaps_rollup, so proportional and private memory could not be measured.
The production WLAN attestation exited zero and the current log buffer
contained no OOM entries. This is a short runtime sample.

The later controller fault trial armed a temporary RAM-only helper but
did not produce a fault-fired marker. The temporary bind mount was still
present when checked. Under the management lock, it was removed and the
active helper matched the r55 ROM copy byte for byte. No reboot or
wireless reload was needed. The production WLAN attestation and GbE link
check passed after cleanup. The controller failure path is still
unverified.

A subsequent UniFi-driven r55 trial resumed the test AP-only Enterprise
Pilot and changed the lab authentication port from 1812 to 18122.
Hostapd reported 18122 live and the instrumented helper logged the
injected failure after live verification. The next check found live
hostapd configuration back at 1812 while the controller still showed
18122. The controller was then restored to 1812 and the pilot paused.
Production WLAN attestation initially encountered transient hostapd
timeouts during recovery and passed on retry. Wired SSH and the GbE
uplink passed. The temporary mount was removed manually and the helper
matched the firmware copy. The trial established local rollback of a
UniFi-originated edit. It did not capture the rejected inform response.

At 36 minutes of r55 uptime after the controller rollback trial, UniCube
still had its post-boot PID 1906. RSS was 1,652 KiB, high-water RSS
1,940 KiB, and system MemAvailable 8,652 KiB. The current log buffer had
no OOM entries. The management network, Dropbear configuration and
enrollment file matched the pre-flash checksums. The active helper
matched the firmware copy, the production WLAN attestation passed and
the wired uplink negotiated GbE.

### r56 settings-preserving upgrade

The test AP booted the r56 sysupgrade image after a wired SSH flash.
The management network, Dropbear configuration and enrollment file
matched pre-flash checksums. The running dispatcher matched the ROM
copy and lacked the retired VLAN trial entry points. Five production
BSSes across three SSIDs passed live attestation. The agent logged a
verified scope and HTTP 200, and UniFi showed the test AP Online at
192.0.2.240 with GbE on the upstream switch and both radio channels.
Post-boot agent RSS was 964 KiB, peak RSS 1,152 KiB, and available
system memory 10,036 KiB at the time of the check.

Installed r56 repeated the local Port 2 tagged VLAN 99 trial with the
wired Pi. Three ICMP round trips passed with zero loss. Cleanup restored
the empty switch VLAN 99 slot and native PVID 1. The Pi's untagged
management route stayed on eth0, production WLAN attestation passed, and
the uplink continued to report 1000baseT.

Installed r57 returned Online after a wired settings-preserving flash.
Management, Dropbear and enrollment matched the pre-flash checksums.
All five production BSSes and the GbE uplink passed. The new allocator
generated unique addresses in the hostapd configuration files, but
hostapd's restart path replaced them via phydev.macaddr_next() because
the BSSes still carried the default-address marker. Both hostapd's live
control interface and iw reported the old duplicates. A Pi scan also
confirmed the old Batch 5G BSSID over the air. This build does not fix
the live address collision.

### Port profile protocol comparison

The r58 Port 2 trial saved Custom with tagged VLAN 99 in UniFi while
leaving native VLAN 1 selected. r58 rejected the push. VLAN 99 switch
membership stayed empty and hardware port 5 stayed at PVID 1. Returning
Port 2 to Allow All and disabling the device Port VLAN toggle restored
verified provisioning. The original enrollment, management configuration,
production WLANs and GbE uplink passed afterward. The VLAN 99 network
was retained in UniFi.

The public openUF protocol capture at commit
461eb73aac09ceaef01f4bd0fae24b36b6bf30a2 demonstrates that the controller
can send an explicit switch matrix to the U6-IW identity in setparam.
It records switch.port.N.pvid and switch.vlan.S.port.N.mode, with the
actual VLAN ID in switch.vlan.S.id. In that capture, returning the
port to its default removed the override rows. This does not establish
that the AC IW identity emits that matrix for the tested tagged-only
override. A scoped comparison of the default, tagged-only and native-VLAN
cases on the test AP would distinguish a model restriction from a
difference in what triggers the controller to emit an explicit matrix.

A temporary r58 agent adding fw_caps 0x100 while retaining U7IW and
the existing port mapping received the explicit Port 2 VLAN matrix.
Native 1 was untagged, VLANs 2 and 5 were excluded, and VLAN 99 was
tagged. Returning Port 2 to Allow All removed all four explicit
Port 2 rows while retaining the VLAN catalog. The trial then disabled
the device Port VLAN toggle, restored the stock agent, and verified
native PVID 1 and empty VLAN 99 membership. The diagnostic did not
apply switch changes. This confirms assignment and removal signaling.

The temporary r58 apply candidate subsequently accepted a UniFi Custom
tagged VLAN 99 override on Port 2. It verified CPU and hardware port 5
tagged membership and retained native VLAN 1. The wired Raspberry Pi
completed three tagged ICMP round trips with zero loss. Returning Port 2
to Allow All removed the hardware VLAN 99 membership. The device VLAN
toggle and stock agent were restored. Network, Dropbear and enrollment
checksums matched and the production WLAN and GbE checks passed.

A separate on-device helper trial injected exit 77 after live tagged
membership was verified. The rollback restored the original slot VID
and empty membership, retained PVID 1, and left no trial marker. Saved
network, wireless, Dropbear and enrollment checksums matched, and the
production WLAN and GbE checks passed. The fault was injected directly
into the helper, outside a controller push.

Installed r59 initially rejected the Port 2 transaction during
post-upgrade convergence. At that point live radio thresholds were
zero; after the controller returned Online, the saved 5 GHz threshold
was again -80 dBm. A subsequent tagged-only Port 2 push passed, and
the wired Pi completed three VLAN 99 round trips with zero loss.
Removing the override cleared hardware membership and retained PVID 1.
The device Port VLAN toggle was returned to off and the test AP showed
Online. Network, Dropbear and enrollment checksums matched and all
three production SSIDs and the GbE uplink passed. Replay after reboot
with a profile already active was not exercised.

With VLAN 99 active from UniFi, the test AP was rebooted once on r59.
After the boot ID changed, the controller push recreated the runtime
marker and hardware membership 0t 5t, with hardware port 5 still at
PVID 1. The wired Pi completed three tagged round trips with zero loss.
Removing the override cleared the switch membership and the marker.
The Port VLAN toggle returned to off and the test AP showed Online.
Management, SSH and enrollment checksums, production WLANs and GbE
were verified again. Agent RSS during the replay check was 1,592 KiB,
with a 1,860 KiB peak and 10,328 KiB available system memory.

At 16 minutes after the r59 VLAN replay reboot, the same agent PID
observed at seven minutes remained active through the disposable
5 GHz security trials. RSS was 1,612 KiB with a 1,864 KiB peak.
The kernel log contained no OOM events. The original network,
Dropbear and enrollment checksums matched, the test VLAN slot was
empty, and production WLAN and GbE checks passed.
