# Validation on December 7, 2026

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

Source: [Inspect airCube SSH settings](codex://threads/01a24e66-8016-7f03-a60a-450e2c9d10a5) and the original OpenWrt build tree on the Ubuntu builder. The prior hardware test sent brightness zero at the stock timing and the user confirmed the light went dark. A prior test of the initial untimed sysfs driver had not visibly changed the LED. Full brightness and the timer behavior on the corrected firmware remain physical test items.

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
flash and reboot. On r48, a Raspberry Pi at 192.168.1.124 exchanged traffic
with Bedroom AP over tagged VLAN 99 on Port 2 (three ICMP round trips, zero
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

### Bedroom AP 5 GHz rollback and WLAN audit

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
