# UniCube v0.3.34-r3

UniCube brings UniFi management to the Ubiquiti airCube AC running OpenWrt. It uses a small native C agent and presents the device to UniFi Network as an **AC In-Wall (UAP-AC-IW)**. That model gives the closest match to the usable Ethernet layout and lets the airCube sit alongside genuine UniFi APs in the same site.

This release targets **airCube AC**, OpenWrt **25.12.6**, and **ath79/generic**. The firmware keeps wired SSH and uses a read-only GbE uplink with two downstream LAN ports. The physical WAN jack and 24 V PoE output default to off. Powering the airCube itself and configuring PoE output are separate functions.

## Install or upgrade

1. Confirm the device is an airCube AC already running OpenWrt. Use the airCube AC **sysupgrade** image. Initial conversion from stock Ubiquiti firmware requires the OpenWrt installation procedure.
2. Download the firmware and `SHA256SUMS` from the release. Compare the image's SHA-256 hash with the listed value.
3. Back up the running configuration and connect over wired Ethernet. For an existing UniCube installation, verify the backup includes the SSH keys and `/etc/unicube` enrollment and provisioning state.
4. Upgrade from OpenWrt using LuCI or `sysupgrade` with settings preservation enabled. Give the AP at least three minutes before checking wired SSH, Wi-Fi, and UniFi. An enrolled device should return under its existing device record. Fresh installations require enrollment and local UniCube configuration.

Use OpenWrt sysupgrade for future UniCube upgrades. UniFi can display an AC In-Wall compatibility version that differs from the installed UniCube firmware version.

## Compatibility

The [compatibility matrix](docs/compatibility.md) lists supported UniFi features, verified behavior, and known limits for the airCube AC. See [provisioning behavior](docs/provisioning.md) for implementation details.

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
