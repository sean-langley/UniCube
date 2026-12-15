# AirCube AC AP-only firmware candidate

The first AP-only image builds from OpenWrt v25.12.6, target ath79/generic, profile `ubnt_aircube-ac`. Apply the recovered device-tree and kernel configuration diff, then place the recovered SPI timing patch in `target/linux/ath79/patches-6.12/`. Use `ap-only.config` as the seed configuration. The build keeps Dropbear, firewall4, swconfig, ath9k, ath10k-ct-smallbuffers, QCA988x CT firmware, wpad with mbedTLS, and UniCube 0.2.1. It drops the local DHCP and DNS servers, IPv6 RA service, PPP, LuCI, uhttpd, and rpcd. The stock 25.12.6 partition layout and read-only calibration region remain the basis for the target.

The installed UniCube settings start with adoption, continuous management, and isolated WLAN restoration disabled. A physical flash trial requires an agreed management address and recovery path before firmware replacement. The new sysupgrade image is a lab candidate. Keep the previously verified running firmware and a configuration backup available for the first physical trial.

To add the local package to a clean copy of the pinned OpenWrt tree, run `stage-package.sh /path/to/openwrt` before applying the seed configuration and running OpenWrt's configuration and build steps. The staging script expects no existing `package/unicube` directory.

For r9, apply `board-management-dhcp.patch` to the OpenWrt tree before building. Fresh AirCube AC installations request an IPv4 lease on the LAN bridge. A settings-preserving upgrade keeps the installed management network and address. The r9 package includes the five-interface attestation helper and preserves the saved cutover state during sysupgrade.

The r11 image includes the guarded management and Port 2 provisioning paths.
Management changes require the locally approved DHCP or static controller
configuration and a new wired SSH login to confirm within 90 seconds. The
Port 2 trial requires the approved VLAN 99 configuration and an operator
arming file at `/tmp/unicube-vlan99-armed`. It tags the CPU and hardware port
5 only and automatically restores the unused slot after 125 seconds. The
agent withdraws its acknowledgment after the slot is restored. Site-specific
controller approvals and management settings stay in the settings backup.

### Per-SSID Minimum RSSI candidate

`hostapd-bss-min-rssi.patch` applies inside the hostapd source tree. For a
firmware build, stage it in OpenWrt's `package/network/services/hostapd/patches/`
and rebuild wpad and the image. It adds an optional BSS-level
`bss_min_assoc_rssi` setting. Zero disables it. Negative values are dBm.
The existing radio-wide threshold remains independent. The BSS setting
requires an association frame with a reported RSSI and does not eject
already associated clients.

The runtime pilot helper accepts the threshold as its final optional
argument and restores the previous test BSS configuration if replacement
fails. Live acceptance and rejection against a real client are pending.

### r39 external RADIUS build

Use the airCube AC AP-only seed with `wpad-basic-mbedtls`. From the
OpenWrt source root, apply `hostapd-maclist-permissions.patch`,
`hostapd-bss-transition.patch`, and `hostapd-external-radius.patch`
with `patch -p1`. Copy `hostapd-bss-min-rssi.patch` into
`package/network/services/hostapd/patches/` as
`9999-unicube-bss-min-rssi.patch`. Clean the hostapd package build
before rebuilding to ensure the new configuration and source patches
are used. The resulting package remains named `wpad-basic-mbedtls`
and includes external RADIUS authentication and accounting.

### r58 BSSID allocation

Apply `wifi-bssid-pools.patch` from the OpenWrt source root with
`patch -p1` before building. The airCube AC radio base addresses can
produce overlapping BSSIDs when OpenWrt allocates additional WLANs.
The patch uses separate, deterministic local address pools for the two
radios. Explicit per-interface addresses and explicit radio base
overrides retain their existing behavior. The first boot of this
candidate changes automatically derived BSSIDs.

### v0.3.7 per-SSID 5 GHz rate presets

Stage `hostapd-bss-rates-experimental.patch` in OpenWrt's
`package/network/services/hostapd/patches/` as
`9999-z-unicube-bss-beacon-rate.patch` in place of the earlier beacon-only
patch. Apply `wifi-bss-beacon-rate.patch` to the OpenWrt source root and
rebuild wpad and the image. The patch retains the 2.4 GHz beacon option and
adds the 5 GHz per-BSS minimum. UniCube applies the matching ath10k-ct rate
through the per-interface driver control during apply, rollback and boot.
