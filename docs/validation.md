# Validation on December 7, 2026

Configuration version labels shown below are anonymized.

IP addresses shown below are documentation examples.

## Delivered package

- OpenWrt 25.12.6 ath79/generic release tree, GCC 14.3.0, big-endian MIPS32r2, 24Kc, o32, soft float, musl. The program is a stripped position-independent ELF.
- ELF **67,384 bytes**. Unsigned APK **12,156 bytes**. The APK records **68,643 bytes** of installed files, excluding filesystem overhead and existing shared libraries.
- A 64 MiB OpenWrt 25.12.6 Malta guest installed the APK. `unicube.main.enabled` was zero and procd registered no running instance until explicit launch.
- QEMU 24Kc user mode with the ath79 filesystem passed seven independent wire exchanges. These covered pending HTTP 404, enrollment disabled by default, CBC enrollment, a private saved key, GCM reconnect, malformed GCM tag rejection, compressed GCM, CBC downgrade rejection and no acknowledgment of a full network configuration. Fixture runs used loopback.

## Real UniFi Network

| Version | Device environment | Observed result |
| --- | --- | --- |
| **10.4.57** | Disposable UniFi Network Application and database on an isolated Docker network. The shipped MIPS ELF ran under QEMU 24Kc against it using a synthetic MAC. | Controller discovered the device in state 2. The adopt request was accepted. The device stored the per-device GCM key in a mode-0600 file. The controller reported adopted with successive states 7 and 5. The restarted executable used the same key and received HTTP 200. |
| **10.6.109** | Documented Go upstream reference | UniCube compatibility is untested. The upstream describes an additional SSH-based path. |

At state 5 the 10.4.57 controller kept pushing `system_cfg`. UniCube skipped applying it, so the test did not reach **Connected**. The disposable controller and database were removed after the test.

## Hardware and resource baseline

| Measurement | Result |
| --- | --- |
| AirCube AC target, as supplied | AR9342 rev 3, MIPS 24Kc, 64 MiB physical RAM, 16 MiB flash, OpenWrt 25.12.6, Linux 6.12.112 |
| Live configuration, as supplied | Both radios, five BSS, about 7.6 MiB writable overlay |
| Prior live `MemAvailable` after stopping dnsmasq, odhcpd, uhttpd and rpcd | Minimum 8,168 KiB, mean about 9.0 MiB, maximum 11,016 KiB across ten samples |
| Agent, OpenWrt 25.12.6 Malta guest with 64 MiB RAM | 1,108 KiB RSS high-water mark after startup and one failed connection. This is a process sample from emulation. Malta's kernel did not expose `smaps_rollup`. |
| Agent, loaded OpenWrt 25.12.6 Malta guest with 96 MiB RAM | **1,380 KiB RSS high-water mark**, 1,364 KiB current RSS after CBC enrollment and an authenticated GCM reply containing 59,419 bytes of JSON before compression. Process RSS includes shared mappings. |
| Agent, physical AirCube peak incremental RAM | Pending. The two-radio workload, driver allocations, and baseline sharing on the AirCube are absent from Malta. |

## Recovered base-light implementation

Source: earlier hardware notes and the original OpenWrt build tree on the Ubuntu builder. The prior hardware test sent brightness zero at the stock timing and the user confirmed the light went dark. A prior test of the initial untimed sysfs driver had not visibly changed the LED. Full brightness and the timer behavior on the corrected firmware remain physical test items.

The recovered board patch uses GPIO 14 for active-low chip select, GPIO 15 for MOSI, and GPIO 11 for clock. It sets 100 kHz SPI and 50 µs setup and hold. The recovered kernel patch adds a 5 µs half-period for `ubnt,acb-spi-led`. The compiled LED firmware was independently inspected offline. Its embedded device tree carries the SPI values, its kernel includes the SPI GPIO and SPI-byte LED drivers and the LED timer trigger, and its manifest retains Dropbear, swconfig, ath9k, ath10k-ct-smallbuffers and QCA988x CT firmware. The existing LED candidate is distinct from the eventual stripped AP-only UniCube firmware. No image was flashed in this work.

Stock AirCube AC OpenWrt 25.12.6 lacks the LED node. The recovered patches are needed for sysfs LED control unless the installed firmware already carries them. UniCube's package does not unbind a driver or manipulate GPIO directly.

## Physical controller-driven LED test

An isolated peer enrolled the AirCube through inform and sent authenticated locate, stop locate, disable, and enable commands. The AirCube's base LED sysfs values moved from 0 of 63 to 63, to the kernel timer, back to steady 63, off at 0, and back to 63. The kernel timer showed 500 ms on and 500 ms off. The peer also verified that the agent reported `locating` during locate and cleared it afterward. The one-second brightness sampler did not resolve both phases of the blink, and there was no visual observation in this run. The test restored the original `none` trigger and brightness 0 and verified the five original BSS and channels.

### Opt-in live radio inform fields in 0.2.1-r3

`-R` or `unicube.main.radio_stats=1` opts into a bounded read-only
`iw dev` query on the AirCube. It aggregates AP interfaces by band and
reports the observed channel, width, and consistent transmit power. It
omits an ambiguous per-band channel and does not collect SSID names or
station records. The option defaults to disabled.

A disposable authenticated peer decoded the physical AP inform and saw
2.4 GHz channel 1, 20 MHz, 22 dBm and 5 GHz channel 36, 80 MHz, 23 dBm.
The observed agent high-water RSS was 1,304 KiB before the connected trial,
excluding the short-lived iw process. The MIPS build passed 18 inform
interop cases, the continuous mode regression test, and the service model.

UniFi Network 10.4.57 produced two radio entries while the candidate was
Connected with the isolated test SSID, but their last channel stayed zero
and the API did not expose the reported transmit power. The decoded inform
is verified; controller display and BSS/client telemetry remain open.
The test restored the original five interfaces and matched the saved
network and Wi-Fi checksums. Only the temporary candidate ran. The AirCube
kept the installed r2 package. Physical tagged VLAN forwarding was deferred
at the owner's request.

### Isolated BSS inform in 0.2.1-r4

With radio telemetry enabled, r4 adds a VAP row only for the currently
attested managed SSID on `uc-test0`. It correlates the running SSID and
observed BSSID with the validated controller WLAN's device name. It
excludes the other SSIDs and does not send station records.

At UniFi Network 10.4.57 Connected state, the API changed the 2.4 GHz radio
from INIT to RUN and exposed channel 1, width 20 MHz, and transmit power
22 dBm. The 5 GHz radio remained INIT with last channel zero. No 5 GHz
test BSS was managed. The API's separate `vap_table` was still empty,
so the test did not establish controller-side BSS listing. The MIPS
candidate passed the 18 inform exchanges and the continuous
acknowledgment and withdrawal regression. Testing used a temporary
binary. The five original Wi-Fi interfaces and configuration hashes
were intact after cleanup, with r2 still installed.

### Controller WLAN association in 0.2.1-r5

The AirCube's captured controller push contained a `wireless.N.id` that
matched the disposable WLAN record. r5 reports that ID with the attested
managed BSS when the ID is a 24-character hexadecimal value. UniFi Network
10.4.57 then populated its VAP list with the isolated test SSID and exact
WLAN ID. The API reported channel 1, 20 MHz, and 22 dBm while Connected.
The 5 GHz entry still had no managed BSS in this trial.

The MIPS candidate passed all 18 inform interoperability cases and the
continuous acknowledgment and withdrawal test. After the temporary binary
and isolated BSS were removed, the five original interfaces and the saved
network and wireless checksums matched. r2 remains installed.

### Managed 5 GHz lab lease in 0.2.1-r6

The disposable controller was configured for a 5 GHz-only WPA2 WLAN and
sent the selected WLAN on `wifi1`. The lab helper added the isolated BSS
to the existing 5 GHz PHY only when it already ran on channel 36 with an
80 MHz width and 5210 MHz center. The confirmed lease supports band-specific
attestation and expires without committing persistent state. The lab agent
requires the unchanged captured push for this mode. The release service
does not enable this temporary mode.

UniFi Network 10.4.57 reported Connected, listed the isolated SSID, and
reported channel 36, 80 MHz, and 23 dBm. The five existing interfaces
retained their interface indices and carrier across 22 one-second samples.
Cleanup removed the test BSS and bridge, restored the disposable
controller's test band, and verified the original interfaces, channels,
and saved network and wireless hashes. The installed AirCube package
remained r2. The r6 candidate passed 18 inform interoperability cases,
continuous configuration acknowledgment and withdrawal, and the shell
model for 5 GHz lease validation and cleanup.

### r6 adoption candidate preflight

The physical AP simulated the r2-to-r6 APK upgrade using only installed
dependencies. The r6 executable ran from temporary storage and was
discovered as UAP-AC-IW by the disposable 10.4.57 controller. The adopted
identity stored its GCM session with mode 0600. After restarting the
agent with enrollment disabled, the same identity reported an advancing
heartbeat and its gigabit uplink. UniFi stayed in Provisioning while the
inform-only trial withheld acknowledgment of unapplied settings. All
three saved configuration hashes matched. This preflight leaves the
actual controller pilot as the next milestone.

### Extended telemetry in 0.2.2

The agent added controller-format CPU, memory and uptime statistics,
logical Ethernet traffic counters, BSS traffic and authorized Wi-Fi
station counters, and radio survey metrics. Collection uses bounded
read-only iw calls and limits reported station detail to 32 records.
BSS rows include WLAN IDs when they match an authenticated controller
configuration. Missing observations are omitted. No radio settings,
switch memberships, or site-wide configuration are applied.

The physical peer decoded two radios, five BSS, and two authorized
station records. Both radios supplied airtime survey samples, and
process high-water RSS was 1,456 KiB before accounting for short-lived
iw children. UniFi Network 10.4.57 displayed the isolated SSID's traffic
counters and radio channel as well as system CPU, memory and uptime
while Connected. The physical production agent remained running on r2.

On r12, VLAN 99 switch membership on Port 2 survived the full firmware
flash and reboot. On r48, a Raspberry Pi at 192.0.2.124 exchanged traffic
with the test AP over tagged VLAN 99 on Port 2 (three ICMP round trips, zero
loss). The temporary switch membership and VLAN interfaces were removed
afterward. Untagged VLAN 1 remained available for SSH, the GbE uplink stayed
up, and the production WLAN check passed after restoration. This test
configured the local switch directly. UniFi port-profile apply and rollback
still require an end-to-end traffic test.

The r15 management confirmation path requires a subsequent authenticated
UniFi push matching the pending candidate. The source address of the actual
inform TCP socket must be assigned to the LAN interface. For static
configuration it must also match the requested address. The existing
90-second watchdog retains the last working configuration until confirmation.
The r14 release notes describe the separately tested SSH confirmation path.

### the test AP 5 GHz rollback and WLAN audit

On the AirCube AC with the field-level candidate running from RAM, a temporary
copy of the 5 GHz apply helper deliberately exited at its first successful
live-radio check. Channel 44, 40 MHz and 12 dBm had taken effect at that
point. The normal error trap restored channel 36, 80 MHz and Auto power.
The restored settings passed the saved and live checks with no pending UCI
wireless changes. All five BSSs passed attestation. Wired SSH remained
available and the physical uplink negotiated 1 Gbps. The network, SSH and
enrollment files matched their pre-test checksums.

The running wpad-basic-mbedtls configuration exposed WPA2-Personal on one
BSS and WPA2/WPA3 transition mode with optional PMF on four BSSs. All five
used DTIM 2 and advertised their SSIDs. Two had hostapd client isolation set.
This audit measured active configuration. It did not exercise new controller
pushes for those WLAN fields or test client isolation across the bridge.

Candidate mappings for subsequent isolated provisioning tests are hidden SSID
to OpenWrt hidden, DTIM to dtim_period, U-APSD to uapsd, and PMF to ieee80211w.
Minimum RSSI needs a check of the emitted station-manager records and an
association test at the configured threshold. Driver and wpad capability
checks are needed before exposing 802.11k/v or enterprise authentication.

## December 16, 2026 · Combined provisioning on the test AP

UniFi Network 11.1.61 and an airCube AC running v0.3.12 were used for the full-image checks. The test kept the original enrollment and used wired SSH.

| Configuration | Evidence |
| --- | --- |
| Static management DNS and 5 GHz channel | One push applied alternate DNS and channel 44. The live settings and saved configuration matched. A second push restored the original DNS and channel 36. UniFi showed the AP Online after both. |
| Port VLAN mode and 5 GHz channel | One push enabled Port VLAN mode and set channel 44. A second push disabled Port VLAN mode and restored channel 36. |
| Tagged VLAN 99 on LAN 2 | UniFi assigned and removed VLAN 99. The switch table showed tagged membership on LAN 2 and the CPU. The test port had no client attached, so tagged packet forwarding was not measured. |
| the test WLAN with VLAN 99 already active | A temporary candidate accepted the test WLAN resume and pause pushes while the live switch retained VLAN 99. After the test, the test WLAN was paused, LAN 2 was back to default, and VLAN 99 remained in UniFi. |
| Fault recovery | Isolated management, radio, and switch test fixtures verified snapshot save failure and rollback. |

A later temporary candidate applied and reversed the test WLAN and LAN 2 VLAN 99 together. The device logs showed a verified WLAN transaction in each direction, and the switch and WLAN state matched the requests. A traced repeat confirmed authenticated UniFi acknowledgments for the exact combined apply and restore versions, `T01` and `T02`, respectively. The shared transaction's forced-save-failure test verified rollback using modeled hardware. Rename and security edits with an active tagged profile have not been verified live.

The full v0.3.13 image passed a settings-preserving wired SSH upgrade and reboot on the test AP. The installed agent, WLAN transaction helper, and port-profile helper matched the read-only firmware copies. Wired SSH, the original enrollment, the original client locks, default LAN port profiles, all three production SSIDs, and a full-duplex GbE uplink passed post-boot checks. The first two hostapd status calls timed out during recovery. Both passed on retry. The exact combined acknowledgment trace above came from the temporary candidate.

Installed v0.3.13 repeated the combined the test WLAN and LAN 2 VLAN 99 round trip. Authenticated UniFi informs accepted apply version `T03` and restore version `T04` after the respective transactions committed. Wired SSH, GbE, and the three production SSIDs passed the final check. the test WLAN and Port VLAN mode returned to off, and temporary tracing was removed.

A read-only hardware check ran the updated post-apply dispatcher on the test AP. It accepted the live default switch profile and channel 36 with healthy WLANs and ACLs. It rejected an expected LAN 2 VLAN 99 profile and an expected channel 44 while the AP remained at its baseline. The installed v0.3.13 daemon was left in place. This exercise verified the dispatcher against live hardware. Withdrawing an already advertised version in response to drift still needs an end-to-end test.

A temporary candidate exercised version withdrawal on the test AP with a one-time injected post-apply health failure. UniFi had accepted version `T05` with Port VLAN mode enabled and the default LAN profile. The agent withdrew that version, sent an authenticated inform with version `0`, then validated and reported the original version when UniFi resent it. UniFi accepted it again. The fault changed the check result only, so no physical switch or WLAN drift was induced. The test ended with Port VLAN mode off and the test AP Online on installed firmware, with wired SSH, GbE, and all three production SSIDs verified.

The DNS cancellation candidate handled a live UniFi replacement request on the test AP. The trial for version `T06` was observed pending at 20:14:16 UTC and rolled back on receipt of the baseline DNS request before the watchdog deadline. After restoration, UniFi authenticated an inform carrying replacement version `T07` at 20:14:54 UTC. The original DNS, wired SSH, full-duplex GbE, and all three production SSIDs were verified before removing the candidate.

Installed v0.3.15 passed the same live cancellation test after a settings-preserving wired upgrade. Trial `T08` was pending at 20:27:14 UTC. The replacement restored the original DNS by 20:27:33 UTC, ahead of the watchdog. UniFi authenticated replacement version `T09` at 20:27:51 UTC. The AP was Online with wired SSH, full-duplex GbE and all three production SSIDs. Enrollment and client-lock files matched the pre-flash checksums. Tracing was removed.

Installed v0.3.16 accepted a combined LED override and alternate DNS push on the test AP. The white LED driver stayed at brightness 0 throughout the pending DNS trial and reached 63 after confirmation. A second combined push restored both settings. The AP returned Online with wired SSH, full-duplex GbE, and all three production SSIDs broadcasting.

A second v0.3.16 hardware test canceled a pending combined DNS and LED push by restoring both settings in UniFi. The management guard reported rollback, the original DNS was restored with no staged network changes, and LED brightness was zero at each sampled check. The test AP returned Online with wired SSH, a full-duplex GbE uplink, and all three production SSIDs broadcasting.

A temporary candidate accepted a fresh DNS configuration version on the test AP even though the previous rollback record contained the same DNS values. After confirmation, the installed snapshot matched the SHA-256 digest recorded by the trial. A second UniFi push restored the original DNS. Wired SSH, full-duplex GbE and all three production SSIDs passed verification before removing the candidate.

Installed v0.3.17 confirmed both directions of a UniFi alternate DNS change on the test AP. The committed configuration snapshot matched the trial's SHA-256 digest for both the apply and the restore. The original DNS was restored with no staged network changes. The test AP returned Online in UniFi with wired SSH, full-duplex GbE, and all three production SSIDs broadcasting. The stale rollback retry was exercised separately on the temporary candidate, and the mismatched-snapshot rejection passed in simulation.

A temporary management-health candidate retained its verified configuration version during a subsequent live DNS trial. UniFi authenticated the previous version while the restore was pending and accepted the replacement after commit. There was no version withdrawal between those acknowledgments. The original DNS, wired SSH, GbE, and all three production SSIDs passed the final hardware check. Tracing and the candidate were removed.

A temporary candidate accepted channels 6 and 44 in one UniFi push on the test AP, then restored 2.4 GHz Auto and 5 GHz channel 36. The device-side helper also applied channel 6 with a synthetic client deny-list entry, and restored both settings. With a forced failure at the WLAN snapshot save, it restored the original radio settings, live ACL, lock list, and both snapshots. The wired GbE uplink and all three production SSIDs passed the final checks. UniFi disabled Lock to Access Point on the offline test Pi's saved client record, so one controller push containing both a 2.4 GHz channel edit and a client lock remains to be verified.

Installed v0.3.18 passed a settings-preserving wired upgrade on the test AP and then demonstrated dual-channel provisioning from UniFi. One push applied 2.4 GHz channel 6 and 5 GHz channel 44. The reverse push restored 2.4 GHz Auto and 5 GHz channel 36, with no staged wireless changes. The test AP returned Online with wired SSH, full-duplex GbE and all three production SSIDs. Enrollment and saved client locks matched their pre-flash checksums.

A temporary candidate accepted a combined 2.4 GHz channel 6 and tagged VLAN 99 assignment on the test AP LAN 2. The switch table showed tagged membership on the CPU and LAN 2, and the running 5 GHz channel stayed at 36. The reverse transaction restored 2.4 GHz Auto and removed the tagged assignment. Port VLAN was then disabled, and the test AP returned Online at GbE with wired SSH and all three production SSIDs. VLAN 99 remained defined in UniFi. LAN 2 was disconnected, so tagged packet forwarding was not measured.

The traced repeat tied the channel 6 and LAN 2 VLAN 99 apply to authenticated version `T10`, and the combined Auto/default-profile restore to `T11`. Tracing and the temporary candidate were removed after the baseline was restored.

Installed v0.3.19 passed the same traced combined transaction after the settings-preserving upgrade. UniFi accepted version `T12` for channel 6 and LAN 2 VLAN 99, and `T13` for the Auto and default-profile restore. The test AP returned Online with Port VLAN disabled, wired SSH, full-duplex GbE and all three production SSIDs. Temporary tracing was removed.

Before the v0.3.20 image build, the test AP ran the candidate agent and helpers from RAM on v0.3.19. UniFi accepted configuration version `T14` after the agent verified 5 GHz at 40 MHz on channel 36 and tagged VLAN 99 on LAN 2 in one transaction. It accepted `T15` after the agent verified the return to 80 MHz and the default LAN 2 profile in one transaction. The VLAN check covered switch programming. Port VLAN was then disabled, the candidate removed, and wired SSH, full-duplex GbE and all three production SSIDs were verified with the installed agent.

After the wired v0.3.20 upgrade, the test AP booted with the same enrollment, SSH key and client locks. The installed agent passed the combined test again. UniFi accepted `T16` after the agent verified 40 MHz on channel 36 and tagged VLAN 99 on LAN 2, and accepted `T17` after the agent verified 80 MHz and the original LAN 2 profile. After cleanup, UniFi showed the test AP Online with Port VLAN disabled. Wired SSH, full-duplex GbE and all three production SSIDs were verified.

A temporary candidate on v0.3.20 accepted 2.4 GHz channel 6, 5 GHz at 40 MHz on channel 36, and tagged VLAN 99 on LAN 2 in one UniFi transaction (`T18`). Live radio and switch state matched. A second transaction (`T19`) restored 2.4 GHz Auto, 5 GHz at 80 MHz and the original LAN 2 profile. UniFi authenticated both exact versions. Port VLAN and tracing were disabled, the candidate was removed, and wired SSH, GbE, all three production SSIDs, enrollment and saved client locks passed checks. The VLAN verification covered switch membership. A forced failure of this exact three-change transaction remains to be tested.

A direct hardware rollback test on the test AP injected a commit failure into the port helper after it verified tagged VLAN 99 on LAN 2 and live 2.4 GHz channel 6 and 5 GHz channel 36 at 40 MHz. The installed radio helper and the port helper restored 2.4 GHz Auto, 5 GHz at 80 MHz and the original switch membership. The saved configuration, rollback snapshot, client locks, enrollment and authorized key checksums matched the baseline. Wired SSH, GbE and all three production SSIDs passed. This test exercised the on-device transaction directly. The successful live controller apply and restore were verified separately.

The v0.3.21 image passed a settings-preserving wired upgrade on the test AP. UniFi showed it Online with a full-duplex GbE uplink. Wired SSH, enrollment, client-lock state and all three production SSIDs passed after the wireless services finished starting. The live three-change apply and restore were verified on the candidate before this upgrade.

Installed v0.3.21 passed the same live combined apply and restore. UniFi authenticated `T20` for channel 6, 40 MHz on channel 36, and tagged VLAN 99 on LAN 2, then `T21` for 2.4 GHz Auto, 80 MHz on channel 36, and the default LAN 2 profile. The test AP returned Online with Port VLAN and tracing disabled. Wired SSH, full-duplex GbE, all three production SSIDs, the original enrollment and saved client locks passed final checks.

A temporary candidate on v0.3.21 applied 5 GHz custom power and tagged VLAN 99 on LAN 2 in one live UniFi push. Both 5 GHz AP interfaces reported 12 dBm after reload, and the switch showed tagged membership on CPU and LAN 2. UniFi authenticated version `T22`. A second push restored Auto and the default port profile, acknowledged as `T23`. Tracing and the candidate were removed. Wired SSH, full-duplex GbE, all three production SSIDs, enrollment and client locks passed after cleanup. Power was verified through the driver, and VLAN verification covered switch programming.

A direct hardware test on the test AP injected a commit failure after both 5 GHz interfaces reported 12 dBm and the switch showed tagged VLAN 99 on LAN 2. The transaction restored Auto power and the original switch membership. The wireless files, saved WLAN snapshot, client locks, enrollment and authorized keys matched the baseline, and all three production SSIDs, wired SSH and full-duplex GbE passed. The fault was injected on the AP. The successful UniFi apply and restore had been verified separately.

The v0.3.22 image and manifest passed SHA-256 verification. A settings-preserving wired upgrade on the test AP retained enrollment, the SSH key, client locks and all three production SSIDs. UniFi showed the test AP Online with a full-duplex GbE uplink. The combined power and port transactions above were verified on the candidate before installing the full image.

Installed v0.3.22 passed the same combined power and port test. UniFi authenticated `T24` after the agent verified 12 dBm on both 5 GHz AP interfaces and tagged VLAN 99 on LAN 2. UniFi then authenticated `T25` after the agent restored Auto power and the default LAN 2 profile. After Port VLAN and tracing were turned off, the test AP showed Online with wired SSH, full-duplex GbE, the same enrollment and locks, and all three production SSIDs.

The consolidated radio planner candidate accepted a single live UniFi push with 2.4 GHz channel 6, 5 GHz channel 44 at 40 MHz and 12 dBm, and tagged VLAN 99 on LAN 2 (`T26`). The live channel, width, driver-reported power and switch table matched before acknowledgment. UniFi authenticated the reverse version `T27` after verifying 2.4 GHz Auto, 5 GHz channel 36 at 80 MHz and Auto, and the default LAN 2 profile. Port VLAN, tracing and the candidate were removed. All three SSIDs, SSH, GbE, enrollment and client locks passed final checks on installed v0.3.22.

On the test AP, a direct hardware rollback test forced a commit failure after verifying 2.4 GHz channel 6, 5 GHz channel 44 at 40 MHz and 12 dBm, and tagged VLAN 99 on LAN 2. Both radios and the switch returned to their original settings. The wireless files, saved WLAN snapshot, client locks, enrollment and authorized keys matched the baseline. Wired SSH, full-duplex GbE and all three production SSIDs passed. The successful controller apply and restore were tested separately.

The verified v0.3.23 image passed a settings-preserving wired flash on the test AP. The new boot retained the original SSH key, enrollment, client locks, network configuration and all three production SSIDs. UniFi showed the test AP Online and the uplink negotiated full-duplex GbE. Full five-change live provisioning was verified on the candidate before flashing this image.

Installed v0.3.23 applied all five settings in one acknowledged UniFi configuration (`T28`). The controller returned an error saving the default LAN profile on the first restore attempt, so it sent the radio restore with the VLAN profile still active (`T29`). Refreshing Port Manager and saving Allow All sent the default LAN profile, acknowledged as `T30`. Final checks verified the original radio and port settings, Online status, all three production SSIDs, SSH, GbE, enrollment and saved client locks. Port VLAN and trace logging were disabled.

The LAN profile dispatcher now routes a changed radio-level Minimum RSSI through the radio and switch transaction even when channels, width and power are unchanged. That transaction verifies the base BSS hostapd threshold and treats a disabled threshold as an absent option. Radio snapshot and port transaction model tests passed. On the test AP, the candidate radio helper accepted the existing 5 GHz −80 dBm and disabled 2.4 GHz thresholds and rejected a −79 dBm expectation in a read-only check. Live combined controller apply and rollback remain unverified.

A temporary candidate on v0.3.23 applied 5 GHz Minimum RSSI −81 dBm and tagged VLAN 99 on LAN 2 together. UCI and live hostapd both showed −81 dBm, and the switch table showed tagged membership on CPU and LAN 2. UniFi accepted version `T31`, then accepted `T32` after the combined restore to −80 dBm and the default LAN 2 profile. Port VLAN, tracing and the candidate were removed. The test AP was Online with wired SSH, GbE, all three production SSIDs and the original enrollment and client locks.

A separate rollback test on the test AP forced failure after live hostapd reached −81 dBm and the switch applied tagged VLAN 99. Both settings returned to the baseline, including hostapd at −80 dBm and the default LAN profile. Wireless and provisioning snapshots, SSH keys, enrollment, client locks, all three production SSIDs and full-duplex GbE passed afterward. This test called the on-device transaction with an injected commit failure. The successful UniFi apply and restore were verified separately.

The v0.3.24 image and manifest passed SHA-256 verification. The test AP completed the settings-preserving wired upgrade and showed Online. Wired SSH, the original enrollment and client locks, all three production SSIDs and full-duplex GbE passed after startup. The live Minimum RSSI and VLAN combination was verified on the candidate before this flash.

Installed v0.3.24 passed the live Minimum RSSI and LAN profile round trip. UniFi acknowledged `T33` for −81 dBm on 5 GHz and tagged VLAN 99 on LAN 2, then `T34` for the restore to −80 dBm and the default LAN 2 profile. The saved values, live hostapd threshold and switch membership matched both requests. The test AP showed Online with Port VLAN and tracing off, wired SSH, full-duplex GbE, all three production SSIDs and identical enrollment and client locks.

The client-lock and LAN profile candidate cross-compiled. A direct hardware test ran its transaction helper on the test AP with an unused locally administered MAC. The live hostapd deny list and saved lock ledger gained only the disposable entry while the switch tagged VLAN 99 on LAN 2. The reverse transaction removed the entry and restored the default profile. The final configuration and lock snapshots, ledger, wireless settings, enrollment and authorized-key checksums matched the baseline. Wired SSH, GbE and WLAN attestation passed. This test exercised the device helper directly. A live controller push containing both changes remains unverified.

The combined lock and LAN helper also passed a fault test on the test AP. The injected commit failure followed verification of the disposable deny entry in hostapd and the ledger and of VLAN 99 in the switch table. Rollback removed the test entry and tagged assignment, and the original wireless and lock snapshots, enrollment and SSH key matched their checksums. Wired SSH, full-duplex GbE and the production WLANs passed. The initial test left a busy temporary mount during cleanup. It was detached and the full test passed on rerun.

An authenticated setparam replay on the test AP exercised the candidate agent, not just its shell helper. The agent acknowledged the request only after installing one disposable lock on the WLAN resolved from the incoming ACL row and applying tagged VLAN 99 on LAN 2. A reverse setparam replay removed both and was acknowledged. After restoring the saved snapshots and restarting the installed agent, the WLAN and lock snapshots, ledger, wireless config, enrollment and authorized-key hashes matched the original state. Wired SSH, full-duplex GbE and WLAN attestation passed. No live UniFi controller push was used in this test.

The v0.3.25 image and manifest passed SHA-256 verification. The test AP completed the wired upgrade with its original network settings, enrollment, SSH key and client locks. UniFi showed Online, full-duplex GbE negotiated, and all three production SSIDs passed after startup. The combined lock and LAN transaction passed authenticated replay before the flash.

On installed v0.3.25, the authenticated replay through the provisioning agent passed with the on-image helpers. The apply and restore were both acknowledged and the disposable lock, tagged VLAN, snapshots, enrollment and SSH state were checked after cleanup. The UniFi client record for the test Pi was offline and its Lock to Access Point control was disabled. No live controller lock was sent and no other AP settings changed.

A v0.3.25 replay added a disposable lock and tagged VLAN 99 on LAN 2, then acknowledged a second request removing the lock while retaining VLAN 99. The subsequent separate default-port replay was rejected. The installed port helper restored the default profile directly, the disposable ledger row was removed, and the installed agent was restarted. SSH, full-duplex GbE and WLAN attestation passed, and authorized keys, enrollment and client-lock checksums matched the baseline. The separate default-port replay remains a regression to investigate.

The separate default-port replay failure was traced to the replay executable invoking the WLAN attestation script as its dispatcher. On v0.3.25 the corrected executable used the same management dispatcher as the installed agent. It acknowledged three successive requests: add the lock with tagged VLAN 99, remove the lock with VLAN 99 retained, and restore the default LAN profile. The script verified identical baseline snapshots, keys, enrollment and client locks after cleanup, plus working SSH, full-duplex GbE and WLAN attestation. No firmware change was required to correct the replay failure.

A candidate agent on the test AP acknowledged an authenticated replay applying 5 GHz width 40 MHz on channel 36, a disposable client lock, and tagged VLAN 99 on LAN 2. Both running 5 GHz interfaces reported 40 MHz, and the client-lock ledger and switch table matched. The reverse replay restored 80 MHz, removed the disposable lock and returned LAN 2 to its default profile. The original configuration, lock snapshots, keys and enrollment checksums matched after cleanup. Wired SSH, full-duplex GbE and WLAN attestation passed. This was a local replay and did not alter other APs or send a live controller push.

A hardware fault test forced a LAN commit failure after both 5 GHz interfaces reported 40 MHz, hostapd and the ledger showed the disposable lock, and the switch showed tagged VLAN 99 on LAN 2. The candidate helper restored both interfaces to 80 MHz, restored the default LAN profile, and removed the test lock. Original snapshots, settings, SSH keys and enrollment matched after rollback. Wired SSH, full-duplex GbE and WLAN attestation passed.

The v0.3.26 image passed SHA-256 verification and a settings-preserving wired flash on the test AP. UniFi returned to Online after startup, with the same enrollment, SSH key, client locks, full-duplex GbE and all three production SSIDs. The authenticated width, lock and VLAN replay then passed using the installed helpers. The agent acknowledged the apply and restore, both 5 GHz interfaces showed the expected 40 and 80 MHz widths, and the original snapshots, settings, enrollment and client locks matched after cleanup. No live UniFi lock was sent.

The power, lock and LAN profile candidate passed authenticated replay on the test AP. Both 5 GHz interfaces reported 12 dBm, the disposable deny entry was recorded, and the switch tagged VLAN 99 on LAN 2. The reverse request restored Auto, removed the deny entry and restored the default LAN profile. A separate fault test verified all three settings before forcing a LAN commit failure, then confirmed rollback, including the original snapshots and keys. Wired SSH, full-duplex GbE and WLAN attestation passed. Both tests were local to the test AP, and live controller batching remains unverified.

Installed v0.3.27 passed the settings-preserving wired flash on the test AP with the original enrollment, SSH key, client locks and production SSIDs. The authenticated replay using the installed helpers applied 12 dBm on both 5 GHz interfaces, a disposable deny entry and tagged VLAN 99 on LAN 2. The reverse request restored Auto power and the original LAN profile and removed the disposable entry. Both requests were acknowledged. The original state checksums, wired SSH, full-duplex GbE and WLAN attestation passed after cleanup. Live controller batching remains unverified.

The candidate accepted an authenticated replay for 5 GHz Minimum RSSI −81 dBm, one disposable client lock, and tagged VLAN 99 on LAN 2. The reverse replay restored −80 dBm and the default LAN profile and removed the lock. The initial fixture used the wrong sign direction for UniFi's RSSI encoding. It was corrected and the replay reran successfully. A direct forced LAN commit failure after the three settings were verified live also rolled them back. The test AP's SSH, GbE, WLAN attestation, settings, keys and enrollment checks passed. Live controller batching remains unverified.

Installed v0.3.28 passed the wired flash and returned Online with the original SSH key, enrollment and client locks, full-duplex GbE and all three production SSIDs. The authenticated replay then passed using the installed helpers: −81 dBm on 5 GHz, one disposable lock and tagged VLAN 99 on LAN 2 were acknowledged together, and the reverse request restored −80 dBm, removed the lock and restored the default profile. The original snapshots, settings, keys and enrollment matched after cleanup. Wired SSH, GbE and WLAN attestation passed. Live controller batching remains unverified.

Installed v0.3.28 accepted one authenticated replay carrying 2.4 GHz channel 6, 5 GHz channel 44 at 40 MHz and 12 dBm, 5 GHz Minimum RSSI −81 dBm, a disposable client lock, and tagged VLAN 99 on LAN 2. The test verified the running radio and switch settings. The reverse request restored 2.4 GHz Auto, 5 GHz channel 36 at 80 MHz and Auto power, the −80 dBm threshold and the default LAN profile, and removed the disposable lock. The agent acknowledged both requests. The original snapshots, settings, keys and enrollment matched after cleanup, and wired SSH, full-duplex GbE and WLAN attestation passed. The combined request was a local replay.

A forced commit-failure test on the test AP running v0.3.28 verified both channels, 40 MHz width, 12 dBm transmit power, −81 dBm Minimum RSSI, the disposable deny entry, and LAN 2 tagged VLAN 99 before injecting the failure. Rollback restored 2.4 GHz Auto, 5 GHz channel 36 at 80 MHz and Auto power, −80 dBm Minimum RSSI, the default LAN profile and original locks. Saved snapshots, enrollment and authorized-key checksums matched the baseline. Wired SSH, full-duplex GbE and production WLAN attestation passed. This was a direct hardware helper test separate from the successful authenticated agent replay.

Installed v0.3.28 accepted a live UniFi push with 2.4 GHz channel 6, 5 GHz channel 44 at 40 MHz and 12 dBm, 5 GHz Minimum RSSI −81 dBm, and tagged VLAN 99 on LAN 2 (`T35`). Live hostapd, radio driver and switch state matched. UniFi accepted the combined restore (`T36`), and final checks verified the original thresholds, radio settings, switch membership, enrollment, SSH key and client locks. The test AP showed Online with wired SSH, full-duplex GbE and all three production SSIDs. Port VLAN and temporary tracing were disabled. There was no client-lock change in this live push.

A live v0.3.28 UniFi test used the Pi on single-AP the test WLAN. UniFi sent one push adding six deny-list entries for that disposable wireless MAC and tagging VLAN 99 on LAN 2. The test AP verified both and UniFi authenticated `T37`. The reverse push removed the six entries and restored the LAN profile, acknowledged as `T38`. The Pi's temporary Wi-Fi profile was removed, the test WLAN was paused and acknowledged as `T39`, and tracing was disabled. Wired SSH, full-duplex GbE, enrollment, the authorized key and all three production SSIDs passed after the test WLAN radio reload completed.

The final live-test lock ledger matched the pre-test v0.3.28 SHA-256 checksum byte for byte. The Pi's existing removal records were preserved and no test deny entry remained. The apply and restore each had one shared configuration version for the ACL and switch changes, followed by an authenticated controller acceptance for that same version.

An authenticated replay on installed v0.3.28 included the otherwise supported seven-setting radio, lock and LAN transaction plus an unsupported 2.4 GHz width record. The agent withheld the requested version and rejected the entire request. No wireless changes were staged, the running radio and switch settings stayed at baseline, and the saved snapshots, locks, enrollment and authorized-key hashes matched. Wired SSH, full-duplex GbE and production WLAN attestation passed.

A same-session v0.3.28 replay rejected the combined request with an unsupported 2.4 GHz width record and left the acknowledged version unchanged. The same agent process then accepted the corrected seven-setting request and a third request restoring the baseline. The final hashes, radio settings, LAN profile, wired SSH, GbE and WLAN attestation matched the baseline. No service restart was needed between the three replay messages.

A same-session authenticated v0.3.28 test verified all seven settings and injected a one-time LAN commit failure. The agent withheld that configuration version, rolled back, and accepted a retry with the same desired settings in the same session. It then acknowledged the baseline restore. Final configuration and lock snapshots, keys, enrollment, wired SSH, GbE and the production WLANs matched the original state. The one-time fault and temporary mount were removed.

The same-session commit-fault replay also passed when the retry reused the identical configuration version and payload. The first attempt did not advance the acknowledged version. The retry and baseline restore were acknowledged, and final snapshots, settings, locks, keys, enrollment, wired SSH, full-duplex GbE and production WLAN attestation matched the baseline. Temporary fault files and mounts were removed.

A v0.3.28 same-session replay sent the seven-setting apply twice using the same version and payload, then restored the baseline. The duplicate was acknowledged and did not repeat the radio reload or client-lock write in the replay log. The restore ran the guarded transaction, and the final settings, snapshots, original keys and enrollment, SSH, GbE and production WLAN attestation matched.

Installed v0.3.28 rejected an authenticated replay containing an uplink VLAN edit alongside the otherwise supported seven-setting transaction. The agent withheld acknowledgment, staged no wireless or network changes, and preserved VLAN 1 membership and uplink PVID, the default LAN profile, radio settings, locks and enrollment. Wired SSH, full-duplex GbE and production WLAN attestation passed.

Installed v0.3.28 acknowledged a combined replay with both radio channels, 5 GHz width, transmit power and Minimum RSSI, a disposable client lock, tagged VLAN 5 on LAN 1 and tagged VLAN 99 on LAN 2. The switch table showed separate tagged memberships while retaining the original VLAN 1 membership and uplink PVID. The reverse request removed both tags and the test lock and restored the radio settings. Saved snapshots, enrollment, SSH keys, wired SSH, GbE and production WLAN attestation passed after cleanup. This test verified switch programming through authenticated replay.

Live UniFi provisioning on v0.3.28 applied separate tagged VLANs on both LAN ports in one configuration version (`T40`). The switch showed VLAN 5 on LAN 1 and VLAN 99 on LAN 2 with the original VLAN 1 membership and GbE uplink. Two stale Port Manager editors initially saved overlapping device configurations, leaving only LAN 2 set. Refreshing before adding LAN 1 produced the combined configuration. The default profile restore was acknowledged as `T41`. Port VLAN and tracing were disabled, and final WLAN attestation and SSH, enrollment and lock checks passed. Tagged client traffic was not part of this run.

A hardware fault test on the test AP verified both live tagged memberships (VLAN 5 on LAN 1 and VLAN 99 on LAN 2), the radio settings and the disposable deny entry before failing the final port commit. Rollback removed both tags and the test lock, restored both radios and the original snapshots, and preserved VLAN 1 and the uplink PVID. Wired SSH, full-duplex GbE, original keys and enrollment, client locks and WLAN attestation passed. No firmware change was needed.

A follow-up live test resumed the test WLAN on the test AP to prepare the disposable Pi lock. The first Pi association attempt ran before the WLAN creation finished and NetworkManager removed its temporary profile after the failure. Although the agent logged a rate-planning miss in the WLAN edit path, the creation transaction later applied and the test WLAN appeared in live radio state. The controller pause removed the test WLAN again. Wired SSH, full-duplex GbE and all five production interfaces were present after the pause. The next association attempt should wait for the test WLAN in live radio state before reading its key or starting the Pi connection. No combined radio, lock and port request was sent in this attempt.

A second live attempt waited for the test WLAN to appear before joining the Pi. The Pi obtained IPv4 and appeared under the test AP in UniFi. Three controller editors submitted radio, LAN 2 VLAN 99, and client-lock changes. Configuration `T42` was verified and authenticated, with the WLAN/port log confirming six ACL changes and profile `-:99`. The captured evidence did not establish the five requested radio values under that same configuration version. Configuration `T43` was authenticated after restoring baseline radio settings and LAN profile. An initial the test WLAN pause with residual test deny entries did not produce a WLAN plan. After the controller showed the Pi absent from the locked-clients list, the guarded local ACL helper removed only the Pi's residual deny entries. A separate pause then removed the test WLAN and the test AP returned Online. The Pi's temporary connection was deleted. Wired SSH, full-duplex GbE and all five production BSSs were observed, and enrollment and SSH key hashes matched. The lock ledger retained removal records for the Pi. Live batching of the full radio, lock and port request and combined WLAN removal with ACL changes need further validation.

A RAM-loaded survivor-ACL candidate on the test AP passed a live UniFi resume of the test WLAN (`T44`) and pause (`T45`). Both versions were authenticated after commit. The controller showed Online after restoring the installed agent. All five production BSSs, wired SSH and the full-duplex GbE uplink were present, and the client-lock ledger, enrollment and SSH key hashes matched the original baseline. This round trip exercised ordinary removal with the candidate; it did not issue a simultaneous change to live survivor ACLs.

A direct hardware fault test on the test AP staged a temporary 5 GHz WLAN, then requested its removal together with one disposable deny entry on a surviving BSS. A temporary copy of the helper exited with code 71 at the commit stage, after both live ACL and generated MAC-list verification. Rollback restored the pilot and its pre-test WLAN inventory, cleared the disposable deny entry, and matched the pre-failure hashes for wireless configuration, lock ledger, enrollment, and the authorized SSH key. The ordinary cleanup removed the temporary WLAN and restored the original hashes. Wired SSH, full-duplex GbE and all five production BSSs passed. The fault was injected in the local helper. UniFi acknowledgment of one push carrying both removal and an active survivor ACL change remains unverified.

The matching direct hardware success test on the test AP removed the temporary 5 GHz WLAN and committed one disposable deny entry on a surviving BSS. The test confirmed the WLAN was absent, hostapd and the generated MAC list contained the entry, and the persistent ledger recorded it. Cleanup cleared only that test entry and restored the baseline wireless, interface inventory, enrollment, lock ledger and SSH-key hashes. Wired SSH, full-duplex GbE and all five production BSSs passed. This verified helper commit on hardware. A live controller push containing both changes in one configuration version remains unverified.

The RAM-loaded combined candidate acknowledged the test WLAN resume and removal in separate live controller versions. The Pi association failed because the test WLAN inherited a still-active controller lock to a reference AP. The exact Pi record was located using the locked-client filter and its controller lock was cleared. The subsequent unlock version is still rejected despite the test MAC being absent from the AP's live production deny lists and the ledger matching baseline. Follow-up firmware checks already-applied ACL requests against hostapd, but the first live retry with that check still rejected the configuration. Firmware diagnostics now distinguish failure to resolve a deny row from a mismatch with the running deny list. Wired SSH, full-duplex GbE, and the production WLANs remained present.

The unlock recovery was confirmed after stopping an older UniCube process that had continued handling informs across RAM binary swaps. The candidate process hash matched the staged binary. It verified the requested deny lists against running hostapd and committed `T46`, which UniFi accepted. After removing the RAM overlay, the running process hash matched the installed binary and the controller showed Online. The test WLAN was off, all five production BSSs were present, wired SSH and full-duplex GbE remained available, and the enrollment, key and client-lock hashes matched baseline. The test verified recovery of an already-applied unlock.

The snapshot persistence candidate reconciled a repeated live unlock on the test AP. The WLAN snapshot went from five stale Pi ACL entries to zero before UniFi authenticated `T46`. The separate lock snapshot still contained historical entries. The RAM candidate was removed and the installed agent was restarted through `unicube-native-pilot`; that process authenticated the same version, UniFi showed Online, and the corrected WLAN snapshot persisted. Enrollment, authorized key, and live lock ledger hashes matched baseline; GbE and all five production BSSs remained available.

The RAM-loaded SSH-key acknowledgment guard passed a live standalone Lock to AP round trip. The test AP committed six disposable deny entries and UniFi authenticated the lock version `T47`. On unlock the guard detected that live ACLs differed from the requested ACLs, and the lock handler removed all six entries before committing `T48`. UniFi authenticated that version. Both the active ledger and the standalone configuration snapshot were clear of the test lock. The test WLAN was paused, the Pi profile and RAM overlay were removed, the installed agent checked in, and UniFi showed the test AP Online with wired SSH, full-duplex GbE, all production BSSs and original enrollment, authorized key, and lock-ledger hashes.

The v0.3.29 airCube AC candidate integrates the WLAN removal and survivor ACL transaction, snapshot recovery, and the SSH-key acknowledgment guard. The 6,816,015-byte sysupgrade image and package manifest passed SHA-256 verification. The manifest retained swconfig, ath9k and ath10k-ct-smallbuffers. The test AP accepted the image in the non-flashing sysupgrade check, and the settings backup and compact restore archive passed validation. Both radios returned after preflight, and the installed v0.3.28 agent, wired SSH, full-duplex GbE and all five production BSSs were observed. The v0.3.29 image has not been boot-tested.

The test AP booted the full v0.3.29 image after a settings-preserving wired upgrade. The new boot ID and running binaries matched the expected image, and the original settings, enrollment, SSH key and lock ledger matched their pre-upgrade hashes. UniFi showed Online with GbE and all three production SSIDs. A live combined push removed the test WLAN and added the disposable Pi's deny entries on all five surviving BSSs. The removal and ACL changes finished before UniFi accepted configuration version `T49`. The standalone cleanup removed all five test entries, and UniFi accepted `T50`. the test WLAN stayed paused, the temporary Pi Wi-Fi profile was removed, the ledger matched its baseline hash, and the test AP returned Online with wired SSH, full-duplex GbE and all five production BSSs.

After the v0.3.29 hardware test, the local management watchdog, LED trial, radio composition and snapshot, port profile, WLAN and lock snapshot rollback, SSH acknowledgment and standalone lock-planning tests passed together. The current static management planner can compose with a supported 5 GHz channel change when live WLAN ACLs and port profiles already match. A management-address change combined with an active WLAN inventory, ACL or port-profile change still needs a shared rollback transaction and hardware validation.

The first live management DNS and LAN 2 VLAN 99 attempt with a RAM candidate did not reach the management watchdog. The device rejected the push and kept its original DNS and switch state. The controller DNS and LAN settings were restored and the RAM overlays were removed. Wired SSH, full-duplex GbE, and all five production BSSs were present afterward. No management IP address was changed.

A second RAM candidate also rejected the live alternate DNS and VLAN 99 combination before staging either setting. Incoming and saved IPv4 fields passed, and the VLAN matrix and channel reached the projected comparison. The projected comparison still rejected the request despite allowing known controller row renumbering. Raw fallback diagnostics for another comparison included the expected DNS and switch changes, which do not identify the remaining projected mismatch. The test restored the original controller settings and removed both candidate overlays. Wired SSH, full-duplex GbE, original DNS, and WLAN and lock attestation passed.

The revised RAM candidate accepted the combined alternate-DNS and tagged VLAN 99 push on the test AP. It verified the five stale ACL differences against running hostapd, staged DNS, and applied and verified LAN 2 VLAN 99 before UniFi authenticated `T51`. The reverse push restored the original DNS and default LAN profile and was authenticated as `T52`. The management IP remained 192.0.2.240. Port VLAN mode was disabled after cleanup, the RAM overlays were removed, and the installed agent returned Online with wired SSH, full-duplex GbE, production WLAN and lock attestation, and original enrollment and SSH-key hashes. This was a live DNS change with a constant management IPv4 address; address migration and forced post-switch rollback were not exercised live.

A live UniFi fault test on the test AP used the RAM candidate and a temporary watchdog helper that failed immediately after verifying tagged VLAN 99 on LAN 2. The alternate DNS and LAN profile request reached that injection point. The watchdog recorded rollback and the AP withheld acknowledgment of `T53`. The live network returned to the original DNS, the persistent network hash matched baseline, and the switch passed default-profile health. The baseline WLAN snapshot changed during the test window before the rollback check, so this run does not establish byte-for-byte preservation of the pre-test WLAN snapshot. After restoring the controller inputs and waiting for clean network UCI state, the fault overlay was removed and the installed agent returned Online. Wired SSH, full-duplex GbE, production WLAN and client-lock attestation, and original enrollment and authorized-key hashes passed. The management IPv4 address remained fixed.

The v0.3.30 airCube AC candidate packages the management DNS and LAN profile transaction and its watchdog fixes. The 6,816,015-byte image and package manifest passed SHA-256 verification. The image preserves swconfig, ath9k, and ath10k-ct-smallbuffers and passed the test AP's non-flashing compatibility check. The test AP remained on v0.3.29 with wired SSH, full-duplex GbE and WLAN/lock attestation. The v0.3.30 image has not been boot-tested.

The full v0.3.30 image flashed over wired SSH and passed post-reboot checks on the test AP. A new boot ID, installed agent and helper hashes, original settings, enrollment, authorized key, client locks, all five production BSSs and full-duplex GbE were verified, and UniFi showed Online. Installed v0.3.30 then applied alternate DNS and VLAN 99 on LAN 2 in one confirmed transaction, authenticated as `T54`. The reverse transaction restored original DNS and default LAN membership and UniFi authenticated `T55`. The management IPv4 address stayed fixed. Port VLAN mode and tracing were turned off, and final wired SSH, GbE, WLAN and lock attestation passed.

Local DHCP plus LAN profile tests cover confirmation with an active DHCP interface, refusal while the source address still belongs to a static interface, and rollback if either DHCP state or the source address disappears after the profile applies. In the rollback cases the recorded network configuration, port profile and WLAN snapshot return to their prior values. These are local transaction tests. The combined DHCP transition still awaits a live UniFi test on the test AP.

The management planners now accept validated profile changes in both directions using the last applied snapshot. Local scope tests cover a static-to-DHCP request even when the port profile already matches, and a DHCP-to-static request combined with a port profile change. Both planners require the captured controller route and DHCP record shapes and retain unrelated fields for comparison.

The management round-trip candidate cross-compiled as a 198,980-byte MIPS 24Kc agent. On the test AP, the candidate and rollback helper matched their SHA-256 checksums, the helper passed shell syntax validation, and the candidate binary loaded and reached its argument validation. The temporary files were removed after the check. The installed agent, network settings, production WLANs, client locks and full-duplex GbE uplink stayed in service. This smoke test did not exercise a controller-driven DHCP transition.

The local watchdog suite also covers a DHCP and LAN profile trial that never receives confirmation. The watchdog restored the original network configuration and its integrity record, left the previous WLAN snapshot in place, and did not attempt to change the port profile. UniFi showed the test AP Online at its current static address with GbE. No the test AP reservation appeared in the controller's Fixed IP list.

The agent now recognizes a repeated DHCP request with an unchanged port profile. The dispatcher uses a read-only DHCP health check when the committed management settings already match. The check requires a settled DHCP interface and the address used for the authenticated inform. Local coverage accepted the ready interface and rejected pending DHCP and a mismatched source address. Controller replay after an agent restart remains to be verified on hardware.

DHCP planning now prefers the last applied WLAN snapshot. The migration profile is used only when a snapshot is unavailable. Local scope tests verify that a matching older DHCP profile cannot bypass a WLAN rename in the current snapshot or make a static-to-DHCP transition look like an already-applied DHCP request.

The test AP passed the repeated static-management health check using temporary copies of the dispatcher and rollback helper. The dispatcher accepted the installed IP, netmask, gateway and DNS when presented with the matching inform source. It rejected an incorrect source address, and the rollback helper rejected DHCP health while the AP was using static addressing. The network and WLAN snapshot checksums were identical before and after, UCI had no staged network changes, and wired SSH, WLAN/lock attestation and full-duplex GbE passed. This was a direct helper smoke test. The controller round trip remains pending.

Fifteen local provisioning suites passed after the management replay changes. Coverage includes management confirmation and rollback, combined LAN and ACL scope, WLAN creation and security migration, radio composition and rollback, port profiles, client-lock replay, SSH-key acknowledgment, LED handling, and simulated reboot recovery. These suites exercise the workspace source and helpers. Live UniFi management-address switching remains unverified for this candidate.

The DHCP watchdog checks for a default IPv4 gateway on the management bridge, since the controller can answer informs on the local subnet without one. Local tests reject DHCP replay with a missing gateway and roll back the network and LAN profile if the gateway disappears after the port apply. The route query also ran successfully on the test AP without altering its configuration.

A Linux network namespace test verified the rollback using kernel IPv4 addresses and routes. With a simulated DHCP lease and switch apply, removing the default route after the port profile changed withheld confirmation and restored the original static address, gateway, and port profile. The successful case kept the new address and gateway. This also caught an iproute2 output difference when the route query already filters by device.

The v0.3.31 test APK is 115,706 bytes and contains the 198,980-byte MIPS 24Kc agent and the updated dispatcher and rollback helper. The local and the test AP SHA-256 checks passed, and the AP package reader confirmed the version, architecture and helper entries from a temporary copy. The APK was inspected without installing it. Wired SSH, the production WLAN and lock check, and full-duplex GbE passed afterward.

The full v0.3.31 airCube AC image is 6,816,015 bytes. The manifest confirms UniCube 0.3.31-r1, swconfig, ath9k, and ath10k-ct-smallbuffers, and the build compared the included dispatcher and rollback helper to the current sources. The image and manifest passed SHA-256 verification locally and on the test AP. The device accepted the image with `sysupgrade -T`, then passed wired SSH, production WLAN and lock attestation, and full-duplex GbE checks. The image has yet to be flashed or boot-tested.

The test AP subsequently booted the full v0.3.31 image after a settings-preserving wired upgrade. The running agent matched the read-only firmware copy, the boot ID changed, and the network, wireless, enrollment, SSH key and client-lock checksums matched pre-upgrade values. All three production SSIDs returned. UniFi showed the test AP Online at 192.0.2.240 with a GbE uplink. UniFi refused to create the temporary DHCP reservation because that address was already assigned to the test AP. The AP stayed static and no reservation was created. The live management round trip remains untested.

The live v0.3.31 management round trip later passed with a temporary reservation at 192.0.2.239. UniFi showed the test AP Online at the leased address, and wired SSH verified DHCP mode, the default IPv4 route, and watchdog confirmation. The reverse push restored static 192.0.2.240/24 and the original gateway and DNS order. It also reached watchdog confirmation. The temporary reservation and alias were cleared in UniFi. Final checks verified Online status, wired SSH, full-duplex GbE, all three production SSIDs across five BSSs, and pre-flash checksums for the original enrollment, authorized keys, wireless configuration, and client locks.

Installed v0.3.31 received DHCP and tagged VLAN 99 on LAN 2 in the same live UniFi configuration version (`T56`). The management journal confirmed both changes, the switch passed profile health for `-:99`, and UniFi showed the test AP Online at 192.0.2.239. The reverse transaction (`T57`) confirmed static 192.0.2.240 and the default LAN profile. Port VLAN mode was turned off and the temporary reservation was removed. Final checks confirmed Online status, wired SSH, full-duplex GbE, all three production SSIDs, and matching enrollment, authorized-key, wireless configuration, and lock checksums. VLAN verification covered switch configuration.

A live v0.3.31 fault test stopped configuration `T58` after the watchdog verified the DHCP source at 192.0.2.239 and tagged VLAN 99 on LAN 2, immediately before snapshot commit. The journal recorded rollback. The AP restored static 192.0.2.240 and the default LAN profile, and the failed version appeared in neither commit nor authenticated acceptance logs. After restoring the controller settings, UniFi accepted `T59` and showed the test AP Online. The temporary reservation, fault helper, and trace flag were removed, and Port VLAN mode was turned off. Wired SSH, full-duplex GbE, all three production SSIDs, and baseline checksums for network, wireless, authorized keys, enrollment, and client locks passed.

On installed v0.3.31, restarting only the UniCube agent with DHCP at 192.0.2.239 and VLAN 99 tagged on LAN 2 preserved the DHCP process, increased management-interface uptime, and retained the confirmed watchdog token and configuration checksums. The new agent acknowledged the same UniFi version (`T60`), and the test AP showed Online. Static 192.0.2.240 and default LAN 2 were restored, Port VLAN mode was disabled, and the temporary reservation and trace flag were removed. Wired SSH, full-duplex GbE, the original enrollment and client locks, and all three production SSIDs passed final checks.

The v0.3.31 management watchdog can compose DHCP with a LAN profile and verify already-applied client ACLs. It cannot stage a new client lock with the DHCP trial. The scope regression test now rejects an unapplied lock and accepts the same request once the ACL matches live state. The management watchdog and standalone lock planning suites also passed. The test AP's static management, default LAN profile, GbE, WLANs, enrollment, SSH key and lock ledger were checked without sending a combined controller push or creating a test lock or reservation.

The DHCP and client-lock candidate stages a lock plan alongside the management snapshot, checks that the confirmation carries the same plan, and journals the prior live ACL entries and saved ledger before applying it. The local confirmation suite verified the combined commit and restoration of the address configuration, ACL, ledger and WLAN snapshot after a forced final-marker failure. The MIPS agent loaded in a read-only smoke test on the test AP. UniFi disabled Lock to AP for the offline test Pi, and the installed v0.3.31 agent rejected the test WLAN resume before the Pi could associate. The test WLAN returned to paused and the test AP returned Online at its original static address with GbE and matching production WLAN, enrollment, key and lock checksums. The combined live push remains unverified.

The shared management transaction also covers the reverse operation. A return from DHCP to static can remove a client lock in the same request when the saved DHCP snapshot matches the live ACLs. The planner rejects the combined restore if the saved ACL cannot be verified. Local tests committed the static address and unlock together, and a forced failure after applying the unlock restored the prior network state, live deny entry, lock ledger and WLAN snapshot. This reverse path has yet to run against UniFi on the test AP.

The DHCP and static client-lock tests now run the watchdog's trial entry point before confirmation. They verify that it journals the prior ACL and ledger before making either live lock change. Both directions passed successful commit and forced final-marker rollback in a Linux network namespace with real IPv4 addresses and simulated netifd and hostapd. The updated MIPS candidate and both helpers were built and checksummed. The live controller push still requires a disposable associated client.

The combined management transaction handles a first client lock on devices that have no existing lock ledger. The watchdog journals the ledger's absence before applying a lock and verifies it stays absent until commit. Local tests confirmed that success creates the ledger and that a forced final-marker failure restores its absence along with the previous ACL and address configuration.

The watchdog rejects a confirmation that reuses a configuration version with a different lock plan and restores the old management state before attempting any ACL writes. It also rechecks the original live ACL immediately before applying a lock. If the ACL changed during the trial, rollback restores management settings and preserves the changed ACL. Both regression cases passed locally.

The DHCP lock suite also forced a two-BSS lock batch to fail after the first deny entry changed. The watchdog withheld confirmation and restored the original address, the first live deny entry, and the saved ledger and WLAN snapshot. The second deny entry stayed at its prior value. This passed locally and in a Linux network namespace using real IPv4 addresses and simulated ACL helpers.

The test AP passed a direct hardware check of the updated lock batch helper under the existing management lock. With a temporary ledger, the helper added a disposable deny entry on one BSS, confirmed both hostapd and the generated MAC list, then removed it. The persistent management, wireless, client-lock, enrollment and authorized-key checksums matched before and after. Wired SSH, full-duplex GbE and the production WLAN and lock checks passed. No controller lock or DHCP trial was sent.

The static management planner now accepts a validated IPv4 or DNS change bundled with a client-lock change from a verified live baseline. Local scope tests accepted a DNS and lock update and rejected a push with an unrelated setting change. Watchdog tests passed both commit and forced rollback for adding a deny entry alongside static management settings. This path has not been deployed or tested with a live controller push.

Management lock confirmation now captures and checks the full live and generated deny lists for each affected BSS, keeping independent baselines for the two lists. The test AP's read-only hardware check found 26 live and 28 generated entries on each production BSS, so requiring the lists to start identical would have blocked the test. The local watchdog suite verified that an unrelated deny entry introduced during trial causes management rollback without overwriting that entry.

The test AP passed the full lock apply and restore functions using a disposable entry on phy0-ap0 and a temporary ledger. The candidate verified both actual hostapd and generated deny lists after apply and after rollback, preserving each list's original contents. The rollback marker was written only after the lists matched their prior versions, and the temporary ledger returned to absent. Network reload and UCI operations were isolated from the device for this check. Production network, wireless, lock ledger, enrollment and key checksums matched, and wired SSH, GbE and WLAN attestation passed.

The saved the test WLAN resume logs showed that the WLAN comparison encountered a different switch status and VLAN-row representation after the management/port tests. The WLAN planner now projects out the switch rows only when both snapshots describe default LAN membership and the live switch attests to that default. Invalid or non-default profiles stay subject to the existing switch transaction checks. The WLAN creation, port transaction, and management watchdog suites passed locally. A fresh the test WLAN resume is still needed to verify the diagnosis.

The rebuilt RAM candidate accepted a live UniFi resume of the test WLAN on the test AP. Early checks ran before the WLAN apply completed, but the running candidate later logged one WLAN created and acknowledged the controller. The controller pause subsequently completed with one WLAN removed. After removing the RAM overlay and restarting the installed agent, checks confirmed the test WLAN was absent, all five production BSSs were present, static management and wired SSH worked, and the wireless, authorized-key, enrollment and client-lock checksums matched their original values. The disposable client did not associate during this pilot round trip.

The disposable Pi joined the test WLAN and received IPv4 while retaining wired management. The live DHCP and Pi-lock saves reached the AP, but the push also contained an unexpected 2.4 GHz Minimum RSSI change. The saved WLAN snapshot and running 2.4 GHz radio did not match that request, and the combined management watchdog did not stage the DHCP/ACL transaction. The controller's Pi lock and reservation were cleared, the test WLAN was paused, and the Pi connection and AP RAM overlays were removed. During cleanup the 2.4 GHz threshold had been applied by a separate controller configuration. Restoring it to disabled in UniFi returned the wireless file, enrollment, authorized keys and lock ledger to their baseline hashes. Wired SSH, default LAN membership, GbE and all three production SSIDs passed. A live commit or fault rollback of an isolated DHCP and lock push is still outstanding.

The management planner now compares renumbered generated WLAN references after validating the requested Minimum RSSI values against both running radios. The scope regression covers a DHCP and client-lock push containing both a renumbered QoS reference and a station-manager change. It passes when the threshold is already active and rejects a different live threshold or an unknown station-manager field. The MIPS candidate cross-compiled successfully. The live controller retest remains pending.

The RAM candidate received DHCP and six BSS deny entries for the disposable Pi in the same live UniFi configuration (`T61`). The test AP leased 192.0.2.239 and entered confirmation. It rolled back before the lock batch started and sent no acknowledgment for that version. After cleanup, all five production BSS deny lists matched their live and generated journal baselines. The test lock, temporary reservation and Pi Wi-Fi profile were removed, the test WLAN was paused, and the installed agent returned Online at static 192.0.2.240. Wired SSH, the GbE uplink, all three production SSIDs and the original wireless, enrollment, authorized-key and lock-ledger hashes passed. A successful live commit of the combined push remains pending. The rollback helper now logs which ACL comparison fails before lock application.

The failed trial's last ACL comparison captured an unchanged hostapd list and a regenerated OpenWrt MAC-list file. Four membership differences were explained by the existing lock ledger. Confirmation now reconciles the generated file only when the live list is unchanged and the prior ledger accounts for each difference. The file-only helper verifies each effective lock against hostapd before updating the file. Replay of the captured journal on temporary copies on the test AP reproduced the exact pre-trial file. Local confirmation tests passed for ledger-explained regeneration and withheld confirmation when an unexplained entry was present. The fix has yet to pass a new live UniFi push.

The next live controller run committed the disposable lock and DHCP separately because UniFi rejected the management edit in the older browser form. A fresh form successfully moved the test AP to DHCP at 192.0.2.239. The reverse live push `T62` bundled static 192.0.2.240 and six lock removals. Trial initially stopped before writing its token because the earlier DHCP reload had removed the Pi's deny entries from the generated files while hostapd and the ledger still held the lock. Reconciling only those entries through the file-only helper let the controller retry succeed. The management journal confirmed the static change and all six removals before the exact version was accepted over inform. Trial preparation now handles the same ledger-backed mismatch automatically, with a local regression test. After the test, the temporary reservation and Pi profile were removed, the test WLAN was paused, and the installed agent was restored. Wired SSH, GbE, five production BSSs across all three SSIDs, the original enrollment and SSH key, and all preexisting non-test ledger entries were verified. A live trial of the new automatic preparation check and a successful bundled DHCP-plus-lock add remain open.

Rollback now waits for hostapd to answer after restoring the network and radio settings. It restores the prior client-lock ledger and verifies both ACL lists, reconciling generated-file regeneration only when supported by that ledger. The watchdog suite forced the final confirmation marker to fail after applying the lock batch and simulated an ACL file regenerated while hostapd was restarting. The transaction restored the original network, snapshot, ledger and ACLs before recording rollback. The installed agent, static address, GbE, SSH key, enrollment and all three production WLANs were checked on the test AP. The new rollback path has not yet been forced on the live AP.

The watchdog now also verifies the saved lock ledger and both deny lists if a management trial expires before lock application starts. It can repair ledger-backed regeneration of the deny-list file without changing any live lock. A simulated DHCP timeout exercised the production trial and watchdog entry points, restored the original network and snapshot, reconciled the regenerated file after hostapd came back, and left no lock-application or confirmation marker. Existing tests also verified that unexplained live or generated drift is preserved and prevents a clean rollback marker.

A second timeout regression simulated hostapd loading the regenerated file into its runtime deny list. Rollback now replays a runtime difference only when the same difference exists in the generated file and the saved lock ledger accounts for it. The test verified both lists returned to their pretrial membership before rollback was recorded. The runtime-only and unrelated-entry regressions still preserve unexplained changes and withhold the clean rollback marker.

The same recovery function passed a direct hardware smoke test against the test AP's real hostapd and generated list. A disposable entry modeled the older list, and the helper removed only that entry and matched both full baseline lists. Network, wireless, session, SSH key and lock-ledger checksums matched, with wired SSH, static .240, GbE and production WLAN attestation passing. Confirmation now uses the same recovery check. A pending authenticated management push retains the validated lock plan through the C planner so the shell watchdog can compare the exact journaled version and plan before reconciling both lists. This passed the DHCP scope and watchdog tests. No live DHCP transition ran in this hardware smoke test.

The rebuilt RAM candidate received DHCP and six disposable deny entries together under live UniFi version `T63`. The test AP leased 192.0.2.239 and rolled back before the ACL batch, with no confirmation or acceptance for that version. A later retry under `T64` restored static .240 and the saved ledger but initially failed ACL verification while OpenWrt was reloading. After recovery, the same ledger-backed helper restored and verified the exact ACL baselines on all six interfaces. Rollback now retries failed interfaces briefly while hostapd and netifd finish reloading, and logs superseding versions and any remaining interface failures. The watchdog suite passed. The reservation, test lock and Pi profile were cleared, the test WLAN was paused, and the installed agent returned Online to the original static address with wired SSH, GbE, the same enrollment and SSH key, the original production Wi-Fi configuration, and matching non-test ledger entries. A successful forward bundled commit remains pending.

The previous controller log establishes that a second authenticated inform arrived while the lease was active, but it did not identify which confirmation check rejected the repeat request. Management trials now sort the validated lock operations before journaling or comparing them, so a reordered repeat can confirm without changing the set of operations. The watchdog regression committed a reversed two-interface repeat and still rejected a changed MAC. The helper reports which fields differ for a superseding request and logs a snapshot digest mismatch without logging the snapshot. The revised helper is staged and checksum-verified on the test AP. A fresh live attempt is needed to identify what caused the earlier rejection and confirm the forward bundle.

An agent restart during a management trial previously ran normal startup lock replay, which could rewrite ACLs before the journal verified them. Startup now defers lock replay while a trial owns the ACLs, and the replay helper checks again under the shared management lock. The MIPS binary and helpers cross-compiled and passed checksums and startup smoke checks on the test AP. A temporary journal on the AP verified that a pending trial skipped replay and that a confirmed trial reenabled normal ledger validation. The production agent remained on static .240 with GbE. Restart during a live bundled DHCP and lock apply still needs controller verification.

An authenticated repeat now rolls back an interrupted confirmation before any further application. The regression stopped the first confirmation after its network write, live deny change and ledger write, then sent the same version and lock plan to a new confirmation process. The process withheld acknowledgment, restored the original address, network state, ledger and live deny entry, and retained the prior configuration snapshot. This passed locally and in an isolated Linux network namespace with actual IPv4 address changes and simulated UCI and hostapd. The exact same controller push still needs a successful forward test on the test AP.

After restoring the network, snapshot, and ledger, the watchdog now marks unfinished ACL verification so the next agent cycle can resume it without reloading the network. Recovery first checks the restored network and original ledger and refuses to acknowledge the trial. The watchdog regression preserved an unrelated live deny entry and refused to mark rollback complete until the simulated drift was cleared. It then completed ACL recovery and retained the original management address without a confirmation marker. The updated MIPS candidate and helpers were built and checksum-verified in temporary storage on the test AP. Wired SSH, static .240, GbE and production WLAN attestation passed on the installed agent. No live controller settings changed during this check.

The resumable-rollback RAM candidate passed both directions through live UniFi. Version `T65` moved the test AP to DHCP at 192.0.2.239, applied the six disposable deny entries, and was accepted over authenticated inform after the journal confirmed. Wired SSH at the lease address, all six live hostapd entries and the full-duplex GbE uplink were verified. Reverse version `T66` committed static 192.0.2.240 and removed all six entries before UniFi accepted that version. The reservation and Pi profile were removed, the test WLAN was paused and removed from the AP, and the installed agent was restored. UniFi showed Online at the original static address with GbE, and wired SSH, all three production SSIDs across five BSSs, the original Wi-Fi configuration, enrollment, SSH key and non-test client lock records passed final verification. Together with the withheld acknowledgment and automatic return to static observed in the earlier forward trial, these checks validate the live bundled apply and rollback behavior. Restart during a pending live bundle and an injected failure after both changes have taken effect remain laboratory checks.

The follow-up live fault test verified rollback after both DHCP and the lock batch took effect. A RAM-only helper failed configuration `T67` immediately before snapshot commit, after verifying the DHCP inform source was 192.0.2.239 and all six disposable deny entries matched the expected live and generated lists. The journal recorded rollback with no confirmed marker or acknowledgment for the failed version. Static 192.0.2.240 and the original network file, WLAN snapshot and lock ledger matched the journal. All six live deny lists matched. During a subsequent read, the generated files differed on five interfaces after Wi-Fi reload, while hostapd retained the correct live lists. The reservation, controller lock and Pi profile were removed, the test WLAN was paused, and the temporary fault helper was detached. Final checks confirmed the installed agent, Online status at the original static address, wired SSH, GbE, all three production SSIDs, initial enrollment and SSH-key hashes, and absence of the test deny entry. Restart during a pending live bundle is still a separate test.

The firmware's existing OpenWrt MAC-list patch now merges the saved per-interface lock overrides when generating a hostapd deny file. It leaves allow lists and unrelated interfaces outside the merge and uses the base contents if the ledger is invalid. The patch applied without fuzz in an OpenWrt build-tree dry run. On the test AP's ucode runtime, synthetic add, remove, invalid-ledger and interface-scope cases passed. The same function projected the installed generated files and ledger to deny lists that exactly matched live hostapd on all five production BSSs. The installed AP configuration was read only. An image containing the patch, and an actual Wi-Fi reload with that image, remain unverified.

The test AP then loaded the same generator change as a RAM-only overlay of its installed OpenWrt module. A live Wi-Fi reload regenerated the deny files and restored all five production BSSs. Each generated file and each live hostapd deny list exactly matched that interface's pre-reload live membership. Network, wireless, enrollment, SSH key and saved lock-ledger checksums matched after reload. The overlay was detached, and wired SSH to the original static address, full-duplex GbE, all three production SSIDs and the original live deny lists passed final checks. This validates live reload persistence with the patched module. Packaging the patched module into a full image and verifying it after reboot remain open.

An unpublished v0.3.32 AirCube AC sysupgrade candidate built successfully. The staged root filesystem contained the patched deny-list generator and the updated management and lock helpers. Its manifest includes Dropbear, swconfig, ath9k, and ath10k-ct-smallbuffers. The 6,816,015-byte image checksum matched locally and on the test AP, and the AP passed the read-only sysupgrade validation. The settings backup and companion restore archive were checked before the preflight. The candidate has not been flashed or booted.

The final v0.3.32 sysupgrade binary was extracted directly at its SquashFS offset. The packaged root filesystem contained the patched deny-list generator, the agent, the resumable ACL rollback helper, the startup lock-replay guard and the upgrade rule preserving the WLAN snapshot. Hashes for the packaged generator, agent and helpers were recorded. The post-boot checks now verify the expected ROM contents alongside the original management address, enrollment, SSH key, lock ledger, GbE and production SSIDs. A fresh baseline confirmed the test AP still runs v0.3.31 to the original static address. The v0.3.32 flash and reboot checks await explicit authorization.

The management rollback and lock startup helpers extracted from the final binary matched the build inputs byte for byte. The generator extracted from that same binary ran in the test AP's ucode runtime and passed add, remove, interface scope, malformed ledger and VLAN annotation cases. Applied to the current ACL inputs without changing them, it reproduced the effective 26-entry hostapd deny list on each of the five production BSSs. Production WLAN attestation passed. These checks exercised the actual packaged code without flashing or reloading Wi-Fi.

The test AP was upgraded over wired SSH to the v0.3.32 candidate using a settings-preserving restore archive. After allowing at least three minutes for the upgrade and boot, wired SSH reached static 192.0.2.240. The changed boot ID, installed package and ROM files verified the new image. UniFi showed the test AP Online at the same IP with a GbE uplink. All three production SSIDs returned across five BSSs. The enrollment, SSH key, network and WLAN configuration, and saved lock ledger matched their pre-upgrade hashes. Each generated deny file and live hostapd deny list also matched its pre-upgrade membership baseline.

On installed v0.3.32, the live DHCP and disposable client-lock push `T68` registered six pending deny entries and obtained the reserved 192.0.2.239 lease. The one-shot restarted only the UniCube agent before confirmation (verified by process ID). The watchdog kept the same token across the restart but rejected the repeated version because the port-profile plan differed. The restarted agent did not acknowledge that combined version. The test client was unlocked and its temporary profile and the reservation were removed, and the test WLAN was paused. UniFi accepted static restore version `T69` and showed the test AP Online at 192.0.2.240 with GbE. Wired SSH, production WLAN attestation, enrollment and SSH key checksums, and all five production deny-list baselines passed. Temporary tracing was removed.

The restart fix keeps the staged port write plan in the management journal and verifies the requested switch profile before and after confirmation. Local scope, confirmation, watchdog and rollback regressions passed. On the test AP running installed v0.3.32 with a RAM-only candidate, live UniFi version `T70` staged DHCP and six disposable Pi deny entries. The AP obtained 192.0.2.239 and the one-shot restarted the agent before confirmation, with a new process ID. The new agent confirmed the same trial without a port write and UniFi accepted the exact version over authenticated inform. UniFi showed Online at the leased address with GbE. Reverse version `T71` restored static 192.0.2.240 and removed the disposable lock. The reservation and Pi Wi-Fi profile were removed. The test WLAN was paused and its removal was acknowledged under `T72`. After the RAM overlay was detached, UniFi showed the installed agent Online to the original static address with GbE. Wired SSH, all three production SSIDs, the network and wireless configuration, enrollment, authorized keys and all five live and generated production deny lists matched the baseline.

The full v0.3.33 AirCube AC image (6,816,015 bytes, SHA-256 `d49164639585f8a913cf66d30382b57581e29e6a1d1d79b8dbc183811af69e87`) passed OpenWrt image validation and was flashed to the test AP over wired SSH with a verified settings restore archive. After the three-minute wait, wired SSH and both radios returned as startup completed. The boot ID changed, the installed package reported v0.3.33, and the ROM agent and helpers matched the extracted image. UniFi showed the test AP Online at static 192.0.2.240 with a full-duplex GbE uplink. The original enrollment, SSH key, network, wireless configuration, and client-lock ledger matched the pre-flash hashes. All three production SSIDs broadcast across five BSSs, and each generated and live deny list matched its baseline. The test WLAN remained paused in UniFi and absent from the AP.

The installed v0.3.33 agent passed the live DHCP and client-lock restart test. UniFi version `T73` staged DHCP and six disposable Pi deny entries. The test AP acquired 192.0.2.239, and the one-shot restarted only the agent before confirmation, with a new process ID. The new process confirmed the original journal token and UniFi accepted the exact version over authenticated inform. All six deny entries were present and the default switch profile passed without a port write. UniFi accepted reverse version `T74`, restoring static 192.0.2.240 and removing the test lock. The temporary reservation and Pi Wi-Fi profile were removed. UniFi accepted the test WLAN pause under `T75`. Final checks verified Online status at the original static address, wired SSH, the same enrollment and SSH key, full-duplex GbE, all three production SSIDs, and matching live and generated production deny lists.
