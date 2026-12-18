# Safe provisioning sequence

IP addresses shown below are documentation examples.

The prototype accepts telemetry polling, key enrollment and authenticated LED commands. It reports receipt of a full `system_cfg` without saving its contents or acknowledging it as applied. SSID, VLAN, radio and switch writes have no code path in this release.

1. Capture representative controller pushes in the isolated lab, then replace SSIDs, PSKs, auth keys and MACs with synthetic values for fixtures. Read `network.wireless status` and hostapd status through ubus. Pair the 2.4 GHz and 5 GHz radio identities to local UCI names and use swconfig port labels from the actual board configuration. Keep the management bridge, uplink, PVID, Dropbear, and recovery paths outside the managed set.
2. Build a read-only planner using libuci. Map supported WPA2 SSIDs to agent-owned `wifi-iface` sections. Validate the configured radio, SSID length, key length, bridge and existing VLAN, and reject unsupported security or concurrent edits to the affected files. Exercise the planner against the existing five-BSS topology and synthetic examples. Report planned operations with secrets redacted.
3. First apply one SSID on an existing bridge and leave radio and switch configuration alone. Stage an owner-only backup of the affected UCI package and arm an independent rollback timer before the commit or reload. Confirm both hostapd BSS readiness and the controller path before disarming it. Echo the controller configuration version only after the resulting configuration has been verified. Test interruption before and after each state change.
4. Add explicitly approved tagged VLANs, then radio changes, then per-port switch changes. Model swconfig CPU tagging, uplink tagging and PVID constraints explicitly. Protect the management VLAN and the recovery port. Validate channels, width, country, DFS state and transmit power against the actual driver. Test both controller loss and wired management loss from a separate host before attempting switch changes.
5. Build the AP-only image after the package passes physical acceptance. Use exact 25.12.6 sources, the recovered LED patches, and the AirCube AC profile. Retain Dropbear, netifd, uci/ubus, swconfig, ath9k, ath10k-ct-smallbuffers and the board's QCA988x-CT firmware. Remove routing and web-management packages after checking dependencies and confirming that the upstream network owns DHCP and IPv6 advertisements. Keep image and device-tree partition layouts consistent with the official target and preserve the read-only bootloader, bootloader environment, cfg and ART regions.

Physical acceptance requires separate authorization from this prototype build. Establish the existing SSH and recovery baseline before a device test. Compare the same two-radio, five-BSS workload before and during operation. Collect process PSS and high-water RSS, system MemAvailable, OOM logs and WLAN continuity. Include an enrollment run, a controller outage, a representative large push and saturated traffic. Apply the <2 MiB target to incremental usage at peak, including kernel and socket effects where measurable.

## Offline planner experiment

`tools/plan-ssid.py` previews a synthetic, single-WLAN WPA2 projection against a sanitized UCI inventory. It requires an operator-selected local radio, an existing non-management bridge and the name of the protected management bridge. Its JSON adds only a new `wifi-iface`, with the key redacted. It has no apply path and does not yet extract WLANs from a full controller push.

`python3 tests/test-plan.py` exercises ten cases, including an accepted BSS on a synthetic isolated bridge and rejection of management bridge aliases, uplink targets, existing sections, unsupported security, malformed keys, extra VLAN settings and invalid radios. On the real AirCube inventory, the proposed `lan` plan was rejected because it resolves to `br-lan`, the live management bridge. An isolated test bridge or spare AP is needed for an apply trial under this test's isolation rule.

## Controller-derived WLAN trial

UniFi Network 10.4.57 on the disposable Ubuntu-builder controller emitted a 7,385-byte configuration after the lab-only agent reported 2.4 GHz and 5 GHz radio rows. The first run with the release agent's payload explicitly contained no WLAN because the controller did not see a radio. The capture build and controller state were separate from the released package and the user's controller.

The lab used `tools/project-wlan.py` to select the enabled WPA2/CCMP `UniCube-Push-Test` WLAN on controller radio `wifi0`. The offline planner mapped that row to OpenWrt `radio1` and the isolated runtime bridge `br-uc-test`. The hostapd trial used the controller-supplied name and key. All other controller settings, including the second radio, were excluded from the trial. This procedure is a lab workflow. The released daemon has no automatic provisioning or configuration-version acknowledgment for a full push.

## Configuration acknowledgment experiment

A disposable UniFi Network 10.4.57 controller and a QEMU MIPS device isolated the acknowledgment step. The virtual device received the full WLAN configuration and continued to inform with its earlier version. The controller showed the adopted device in state 5 (Provisioning). The experiment then enabled a virtual commit. The lab-only binary wrote the complete desired configuration to a private file in its disposable workspace and returned the push's 16-character configuration version in the next inform. UniFi showed the same device in state 1 (Connected).

The experiment establishes that this controller version accepts the version echo as confirmation. The transition does not establish that a physical device applied, retained, or can roll back the settings. The save and echo behavior is limited to the virtual experiment. No AirCube or user's controller was used in it. The live pilot continues to withhold the full acknowledgment.

`python3 tools/config-delta.py DESIRED --baseline VERIFIED_BASELINE` compares two controller configurations and reports added, removed, and changed keys as counts by section. It prints no values and rejects duplicate or malformed fields. The report can identify changes requiring implementation or operator review. It does not certify that a baseline was applied, perform semantic normalization of UCI and UniFi settings, or authorize acknowledgment. Without a baseline all supplied keys are reported as new.

The next physical milestone is a committed state for a deliberately scoped WLAN. Confirm that the installed settings survive agent restart and controller loss after disarming rollback, and require a fresh health check before echoing the covered configuration version. A complete push containing unverified management, VLAN, radio, or switch changes remains ineligible.

## Persistent isolated WLAN candidate

The optional lab helper now supports explicit `--commit` after an authenticated push has started the isolated BSS and a separate management session has confirmed it. The helper verifies the BSS, bridge membership, default route, and watchdog. It promotes the runtime BSS and atomically stores only the SSID and WPA2 key under `/etc/unicube-isolated-wlan/wlan` with owner-only access. Failure to write stops the candidate BSS. A separate optional OpenWrt init service can restore that scoped record after boot. The service must be installed and enabled explicitly. The original APK and production init service do not enable it.

The boot worker waits for the expected AirCube radio and management route, creates the isolated bridge if absent, then uses the same rollback-first hostapd path before promoting the verified BSS. `--stop` removes the runtime BSS while retaining the saved record so the service can restore it on the next explicit start or boot. Disable the optional service and remove its saved record to retire the WLAN.

`python3 tests/reboot-model.py` verifies that an unconfirmed candidate cannot be saved, a malformed replacement preserves the saved record, a simulated reboot with an empty runtime restores the BSS, a corrupted saved record is rejected, and explicit stop removes the runtime BSS. The model substitutes simulated hostapd, ubus, and network state. Physical boot ordering and persistence remain to be tested. This candidate has no change to the controller acknowledgment policy.

### Physical reboot verification

The owner approved a live reboot of the AirCube. Before reboot, the helper confirmed and committed one isolated WPA2 test WLAN and verified owner-only state permissions (0700 directory, 0600 file). The host returned a different kernel boot ID. The optional boot service recreated the unnumbered `br-uc-test` bridge and hostapd reported `UniCube-Reboot-Test` enabled on channel 1 without a running controller. The test then removed the WLAN, disabled and removed the optional init service, and deleted its saved credentials. The existing management route, the five original BSS and channels, and both saved network and wireless configuration hashes matched the pre-reboot snapshot. No full controller configuration version was acknowledged.

## Scoped on-device acknowledgment

The one-shot lab invocation `-n -p SSID -c /absolute/path/isolated-wlan.sh` can report a verified version in a second inform. The authenticated push must have a valid 16-character version and contain only the exact fields for one supported WPA2/CCMP WLAN on the selected lab radio. The local helper verifies the committed private record, test BSS and bridge membership, currently advertised SSID, watchdog state, and unchanged default route. The configuration key is passed through stdin. The acknowledgment is calculated fresh and is never cached across invocations.

The physical AirCube passed four cases against an independent encrypted test peer. A network field outside the WLAN scope, a mismatched saved key, and an absent runtime BSS each blocked acknowledgment. Only the exact committed and running WLAN produced a second inform echoing the requested version. Ten MIPS interoperability tests and the reboot model also passed. The test artifacts and configuration were removed from the device. The real UniFi Network 10.4.57 full push remained outside this narrow acknowledgment scope and was not tested with this option.

## Real-controller rename delta

UniFi Network 10.4.57 generated two full configurations for the same disposable emulated device, before and after renaming one 2.4 GHz WPA2 WLAN. Comparing the pushes found exactly two changed fields, `wireless.1.ssid` and `aaa.1.ssid`. All network, VLAN, radio and switch field values matched. The baseline was verified in the virtual device experiment. This comparison does not establish a verified baseline for the physical AP.

`config-delta.py DESIRED --baseline VERIFIED_BASELINE --rename OLD NEW --radio wifi0` accepts this exact WPA2 rename and fails if any other value, key, or row changes. Tests passed on the real pair and rejected versions containing an added network setting, a missing WLAN field, or a changed WPA2 key. The check emits section counts and a verdict without printing configuration values. A physical or software backend must verify the initial baseline and the resulting BSS before the controller version can be acknowledged. The installed agent does not yet invoke this offline gate.

### Physical rename and reverse test

The disposable 10.4.57 controller emitted two full configuration pushes for a single-band WPA2 test network. The emulated capture device supplied both configurations to the offline rename gate. The live AirCube applied the projected starting WLAN to the isolated bridge, verified it, and rejected an attempted rename with a mismatched credential before stopping the BSS. A new SSH connection independently verified the renamed SSID, hostapd status, and bridge membership after the valid rename. The reverse delta restored the starting SSID. Cleanup left the test bridge empty, with the original five BSS, channels, management route, and saved UCI hashes matching their pre-test values. No configuration version was sent by the AirCube for these full pushes. The gate and the runtime rename remain lab tools; the released agent does not yet receive, apply, and report the verified full delta in a single controller session.

### Native rename guard

The MIPS candidate adds one-shot `-n -p NEW_SSID -d /private/baseline` validation. An explicit `-a /path/to/rename-wlan.sh` passes the confirmed old name, new name, and matching credential to the local runtime helper via stdin. The baseline must be a private regular file owned by the agent user, and must represent the expected prior push. The native guard requires unchanged line order and permits only the WLAN and authentication SSID lines to differ. A reordered push requires separate validation. This mode withholds a full-push acknowledgment.

UniFi Network 10.4.57 generated fresh before and after configurations in the disposable controller. The physical AirCube received the real captured configuration through an independent authenticated fixture. It rejected an added network field and then automatically applied the genuine rename to the isolated bridge. Fresh SSH verified the new BSS and the timer removed it. Network and wireless checksums, the route, and original BSS matched the starting state. All 18 MIPS inform cases passed. The new candidate was executed temporarily; the installed 0.2.0 package remains unchanged and disabled.

### Managed restart in 0.2.1-r2

The managed service accepts an authenticated UniFi restart when the owner sets
`unicube.main.allow_restart=1`. It defaults to zero, including when the option
is absent from an older configuration. The init service requires managed mode
and passes the fixed local command `/sbin/reboot`. The agent requires saved
GCM enrollment for the command. The existing one-shot hook is also available
to lab tests.

On the AirCube, the cross-compiled r2 candidate reached Connected with the
isolated WPA2 BSS and then received a real UniFi Network 10.4.57 restart.
A local recording hook stood in for the restart command. The original boot ID,
management route, and saved network and Wi-Fi hashes matched, and the five
original interfaces kept carrier across 25 one-second samples. The lab removed
the temporary BSS, bridge, and enrollment. The installed package stayed at r1.
The r2 build passed 18 MIPS inform interoperability cases, the continuous
acknowledgment and withdrawal test, and the init command model. An actual reboot
and managed reconnect on r2 still require a live test.

### Live UniFi-triggered reboot on r2

With the owner's approval, r2 was installed on the AirCube AP-only firmware.
UniFi Network 10.4.57 sent a restart while the isolated WLAN was Connected.
The same wired SSH address returned with a new kernel boot ID. Both radios
brought back all five original BSS, and the test WLAN came up on its unnumbered
bridge. UniFi returned to Connected with a fresh heartbeat and the same
verified WLAN configuration version. The test armed restart only for the
pre-reboot instance. It removed the temporary enrollment, WLAN, and bridge
afterward, disabled both lab services at boot, and left r2 installed.
Post-cleanup network and wireless configuration hashes, channels, and the
management route matched the pre-test baseline.

### Tagged VLAN preview on the AP-only firmware

`tools/plan-aircube-vlan.py` inspects a read-only inventory of the installed
AirCube AC. It checks the AR8327 layout, hardware PVIDs, switch VLAN table,
saved UCI membership, and management bridge before returning a plan for one
test VLAN. It recognizes the verified two-VLAN baseline only. The parser
expects the switch header from `swconfig dev switch0 help`, the
`enable_vlan`, port/PVID and VLAN/VID/ports lines from
`swconfig dev switch0 show`, the default route, a `board: ubnt,aircube-ac`
line, and the relevant `uci show network` fields.

The live inventory had VLAN 1 untagged on uplink port 2 and downstream ports
3 and 5, with CPU port 0 tagged. VLAN 2 carried the WAN-facing port 4 and was
also tagged at the CPU. The preview used VID 70 as a test value and returned
tagged membership on CPU port 0 and uplink port 2. It proposed `eth0.70` on
an unnumbered isolated bridge. The built OpenWrt AR8327 driver uses the PVID
to select the native VLAN, and a tagged membership for a different slot
keeps that PVID intact. The preview passed on the live inventory, and 11
negative checks covered conflicting VLANs and changed management topology.

VID 70 is an example pending verification on the upstream switch. The
preview issues no writes. A live trial needs an agreed test VID carried on
the upstream port, an independent management path, and a rollback test.

The direct-laptop preview uses `--downstream-port 3` or
`--downstream-port 5`. Before connecting the laptop, collect a fresh
`swconfig dev switch0 port N get link` observation for the candidate port.
A live, missing, or ambiguous link observation causes the planner to reject
the request. Confirm physically that the port is spare even when link is
down. The plan tags only the CPU and the selected downstream port. It keeps
VLAN 1 native on the selected port and leaves the uplink outside the test
VLAN. Cleanup removes the temporary VLAN and VLAN device and rechecks both
baseline VLANs and every PVID. This is a rollback plan, not an apply tool.

A later packet test needs a VLAN-capable wired laptop and a Wi-Fi client on
the isolated BSS. Configure test-only addresses on those clients and verify
bidirectional traffic. The existing managed WLAN helper expects the test BSS
to be the bridge's sole member, so adding a tagged Ethernet member requires
a separate lab path before this can be acknowledged by the managed agent.

The lab helper now accepts `--tagged-bridge eth0.70` when the named Ethernet
VLAN is already the sole member of the isolated bridge. It checks the
kernel's VLAN ID and parent interface and requires the bridge and VLAN device
to have no IP addresses. It rechecks both bridge members when confirming the
temporary WLAN lease. Tagged mode cannot commit persistent WLAN state or
attest for controller acknowledgment. The lease watchdog removes the test
SSID on stop or expiry. The caller owns the separate switch and Ethernet
VLAN cleanup. The shell model verified the tagged path, invalid parents and
VIDs, unexpected members, addressed interfaces, confirmation, and cleanup.
No tagged packets have been tested on the physical AirCube.

### Channel change preview

`tools/plan-aircube-channel.py` previews fixed-channel changes without
writing settings. The snapshot contains the board ID, `iw reg get`,
the PHY/interface/type/channel rows from `iw dev`, the radio-specific
channel/band/width/country/disabled UCI fields, and each `iw phy NAME
channels` output prefixed with `channels: NAME`. The planner checks the
global and per-PHY country, the current saved and active channel, and
all subchannels in an 80 MHz block. It keeps the existing channel width
and rejects inputs with DFS, No IR, disabled subchannels or unexpected
restrictions. The output identifies affected AP interfaces and the
original channel as the rollback target. It does not implement apply
or rollback execution.

Against the live inventory, example moves were channel 1 to 6 at
20 MHz on 2.4 GHz and channel 36 to 149 at 80 MHz on 5 GHz. The same
snapshot passed a no-op check and eight rejection cases. Neither radio
was moved. A physical move would affect the active BSS on that PHY.

In the disposable-controller push comparison, pinning the 2.4 GHz radio
to channel 1 and then channel 6 changed only `radio.1.channel` in
`system_cfg` and `cfgversion` in `mgmt_cfg`. The matching
`radio.1.phyname` was `wifi0`. `tools/validate-channel-delta.awk`
checks the observed fixed-channel, 20 MHz US profile with the four
private push files in place. The controller request matched the offline
AirCube planner. No channel was moved or acknowledged as applied.

### Live controller baseline comparison after the 0.2.2 upgrade

On the owner's controller the AirCube's device-specific radio settings were
set to channel 1 at 20 MHz and channel 36 at 80 MHz. The authenticated push
then requested fixed channels 1 and 36, but its 5 GHz mode was still
`11naht40`. The running PHY remained VHT80. The push also supplied no
numbered WLAN definitions and still requested a DHCP management interface
while OpenWrt uses static management at 192.0.2.240/24. This comparison is
not a no-op. The agent did not acknowledge the new push. Network, wireless
and UniCube configuration checksums matched before and after the comparison.

The owner allows the existing local SSIDs to be replaced. Future managed
WLAN work can therefore use controller-defined SSIDs scoped to this AP.
It must still preserve the management route, verify the radio capabilities
that the controller uses when generating a push, and acknowledge only a
configuration whose effects were verified on the AP.

### Static management comparison and 5 GHz capability correction

The owner set static management in UniFi. The authenticated push then
described 192.0.2.240/24 and the 192.0.2.254 default gateway, matching
the physical OpenWrt AP. UniCube still does not apply management address
changes. Read-only comparison is independent of that future feature.

When UniCube advertised the AirCube's real 802.11ac capability, the owner's
controller switched its requested 5 GHz mode from 11naht40 to 11naht80
on four observed authenticated exchanges. The released 0.2.2-r2 package
contains that capability flag and was installed over wired SSH, retaining
the configuration and session. It passed 18 MIPS protocol cases. A
separate disposable-controller test with the same binary reached Connected
with an isolated WLAN on the physical AirCube, and showed its traffic and
system statistics. The existing five BSS stayed up in the samples.
The production service is inform-only and remains outside the lab's
configuration acknowledgment path.

### AirCube native bridge projection

The production 2.4 GHz pilot arrives as `ath0` on controller bridge
`br0`. The read-only checker `tools/check-aircube-bridge.awk` verified the
management address, mask, gateway and STP state against the live AP.
It projected the pilot onto `br-lan`, with the existing hardware LAN VLAN
and separate WAN VLAN preserved. The controller describes two logical
Ethernet members as `eth0` and `eth1` and carries no switching or VLAN
programming in this push. The physical switch exposes a tagged CPU LAN
device and a separate tagged WAN device. Those logical Ethernet roles
still need an explicit board translation and verification before the
full version is acknowledged. The checker also rejected six cases of
drift or extra scope. This comparison made no network or Wi-Fi writes.

### Wired role translation and IPv4 management

For the checked AC-IW controller profile, native Ethernet uplink
`eth0` corresponds to hardware port 2, and downstream `eth1`
corresponds to ports 3 and 5. Both project to VLAN 1 via `eth0.1`.
The AirCube's separate port 4 remains on WAN VLAN 2 via `eth0.2`.
The read-only check uses live PVIDs, VLAN membership, a wired peer
learned on port 2, and the saved management bridge.

The IPv4 preview recognizes captured controller static and DHCP
management requests. It validates the selected interface and address,
mask, gateway, and DNS values, and rejects mixed or unsupported forms.
The owner controller had the same static address and gateway as OpenWrt
but reversed DNS priority. Its device-specific DNS order was corrected.
A fresh push then compared as a static management no-op.

A Linux namespace test acquired a DHCP address, route and ordered DNS
from a DHCP server over a private virtual Ethernet pair. With the server
stopped, it restored static address and gateway connectivity. This was a
lab transition. UniCube does not yet switch management addressing on the
AirCube itself, and there was no live network change or full-version
acknowledgment.

### Production service audit

The read-only service audit confirmed that the controller requests no
local DHCP/DNS server and the AirCube has none. Both sides enable SSH,
but the push includes account and credential settings that have not been
attested against Dropbear. The AirCube's nftables rules are loaded, and
the legacy controller firewall flags cannot provide equivalence. The
active NTP client has a different server list. QoS, remote logging,
netconsole, and SNMP still require explicit translation or a policy
defining which system owns each service.

UniCube LED control was enabled on the installed service to match the
owner controller's enabled LED preference. The enrolled agent resumed
authenticated informs and set the status LED to 63/63. Wired SSH, the
network and wireless configuration hashes, and all five AP interfaces
were verified. This change did not acknowledge the controller's full
configuration. The temporary push and private audit inputs were removed.

### Acknowledgment guard and production time sync

The physical AP now runs 0.2.2-r3. A management-only `setparam` can
still carry independent LED controls, but it can no longer advance the
inform configuration version. The MIPS suite verified the inform cases,
continued acknowledgment and withdrawal for a verified lab WLAN, and
retention of the unacknowledged version under management-only replies.
The installed service resumed authenticated informs with the same
private session and service configuration.

The controller requested four Ubiquiti NTP pool names. On the AirCube
a query-only NTP probe heard replies before changing the configured
client peer list. OpenWrt's time client restarted with those exact
peers. The wired uplink, five existing Wi-Fi interfaces, and saved
network and wireless hashes matched. SSH account policy and firewall
rule equivalence are still unverified, so no full version was
acknowledged.

### Scoped Connected on the owner's UniFi controller

The AirCube is Online with the owner-controller pilot. The guarded
runtime agent checks the management IP, gateway, DNS order, NTP peers,
native VLAN bridge mapping, both local radio settings, and the WPA2
pilot BSS. It leaves SSH accounts, firewall policy, and other unimplemented
site services under local ownership. It pins the exact captured
configuration for this WLAN scope. The lab radio profile initially
changed only controller antenna-gain metadata and was rejected by the
baseline guard. The verified production trial uses live radio telemetry.
No radio settings were written.

The owner's UniFi Devices list showed Online, gigabit wired uplink,
channel 1 at 20 MHz and channel 36 at 80 MHz. The device overview listed
the pilot SSID, memory, load, uptime, power, and traffic counters.
The existing five Wi-Fi interfaces and saved configurations matched.
The additional BSS and managed agent are runtime-only. A guard checks
the protected settings and removes the pilot and restores the ordinary
agent on failure. A reboot also restores ordinary inform-only service.

### Native LAN pilot rename helper

`lab/native-wlan.sh` is a staging helper for the managed agent's
`--attest` and `--rename` calls. It requires an existing, separately
guarded `uc-test0` BSS on `br-lan` and a local health check in the
pilot directory. Before stopping the BSS it verifies the running name,
credential and protected topology. It changes only the SSID field in
the temporary hostapd file and rechecks the running BSS before reporting
success. An activation failure restores the old file and BSS.
It does not write UCI or reload radios.

The offline model covered a successful rename, rejection of a mismatched
key, and restoration after hostapd refused the candidate name. The
production pilot is still running its previous helper. Before enabling
native rename there, the independent guard must recognize the short
rename window while continuing to protect the wired route and terminate
a stalled transaction.

The optional `native-guard.sh` now supplies that independent rename
window. Its protected-topology check runs throughout the window. A
stalled rename or failed protection check calls the local restore
hook. Both paths passed the offline model. The guard and helper have
not been deployed on the live AirCube.

### Live native SSID rename

The owner's UniFi controller renamed the AirCube-only pilot to
`the renamed test SSID`. The native guard verified the protected
wired path and original radio interfaces during the rename window.
Hostapd brought the renamed pilot up on the existing `br-lan`, and the
agent acknowledged the verified WLAN change. UniFi showed the AirCube
Online with gigabit Ethernet, both radio channels, the new SSID name,
and uptime, memory, load, and traffic counters. A fresh wired SSH
connection verified the saved network, wireless, service, and enrollment
hashes. The pilot remains runtime-only and Wi-Fi client packet loss was
not measured.

### Field-scoped validation

The radio, static management address, and WPA2 pilot option paths compare
controller records without relying on their order. Each mutable record must
appear once. The remaining records are compared as a multiset, preserving
duplicate counts for records emitted more than once by UniFi. Added, removed,
or changed records outside the selected operation prevent that path from
applying or acknowledging the push.

These paths still use the approved site configuration as their reference.
The radio path accepts the 2.4 GHz channel together with the 5 GHz channel,
width, and power in one transaction. It validates both radio requests before
restarting either radio and restores the saved wireless configuration if the
transaction fails. Independent transactions across other operation types and
provisioning without a site baseline remain follow-up work.

### Remaining provisioning guards

The the test AP live combined-channel push was rejected with the options test WLAN
active. The stored radio reference had five WLAN records, while the pilot
reference had six and captured the pilot's original option values. The
controller was restored to Auto on 2.4 GHz and channel 36 on 5 GHz. Wired
SSH, saved configuration checksums, production WLAN attestation, and pilot
health passed after the revert.

The radio validator needs to verify WLAN records against applied state,
including pilot options, before accepting radio-only or mixed edits.
DHCP mode still relies on its approved profile and management rollback
guard. Static IPv4 values already have independent address checks. Port VLAN
needs validation of target port, membership and uplink preservation.
Client locks already validate their ACL delta and still use a WLAN-scope
reference. General SSID creation and security changes need bridge and
authentication checks before their profile gates can be retired.

## Controller SSH public keys

On managed airCube AC devices, UniFi SSH public-key provisioning is
enabled by default. The UniFi Device SSH Settings key list is site-wide.
Create `/etc/unicube/disable-controller-ssh-keys` on a device to opt out.
The older opt-in marker is no longer needed.

UniCube consumes indexed `sshd.auth.key.N` records in authenticated
configuration pushes. It checks the management settings and requires the
rest of the configuration to match the approved inventory for a key-only
push. It then updates its marked block in Dropbear's authorized keys file
before acknowledging the push. Local keys outside that block are preserved. If a controller key is
already installed locally, the local entry and its restrictions take precedence.
Removing keys from the controller removes them from the managed block on a
subsequent accepted push. The local opt-out stops future reconciliation. Clear the managed block
first if previously provisioned keys should also be revoked.
