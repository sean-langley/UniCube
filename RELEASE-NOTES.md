# UniCube 0.2.2-r18 beta

The airCube ISP and airCube AC are compact devices designed for ISP deployments. Both have four Ethernet ports and support passive PoE. Port speeds vary by model. On the airCube AC I tested, 64 MiB of RAM and 16 MiB of flash left little room for a UniFi agent alongside OpenWrt. An existing Go-based agent started successfully, then ran out of memory during AP provisioning. [Ubiquiti airCube datasheet](https://dl.ubnt.com/datasheets/aircube/airCube_DS.pdf) · [OpenWrt 25.12.6 ath79/generic downloads](https://downloads.openwrt.org/releases/25.12.6/targets/ath79/generic/)

I used that project as a protocol reference and worked with Codex on a lightweight C agent. UniCube packages the agent in an OpenWrt image that emulates a UniFi AC In-Wall because its port layout is the closest match for the airCube AC. The physical PoE WAN port is expected to work through OpenWrt and is omitted from UniFi Port Manager. WAN traffic and PoE passthrough were outside this test. This independent beta has been running alongside a genuine AC In-Wall, an AC Pro, and an AC Long Range on my network. [UniFi OpenWrt reference project](https://github.com/antoniocosta/unifi-openwrt/tree/e59f7858977ba6aed365b046961ec03979e72a9c)

## New in r18

- UniCube listens for LLDP and reports the upstream switch and port when the AirCube's forwarding table places the sender on the designated uplink. This adds no package dependencies or network configuration changes.
- Verified after a settings-preserving wired upgrade on an enrolled airCube AC. UniFi Port Manager displayed the upstream switch and physical switch port in the Connection column for UniFi Port 3. The port showed GbE and remained read-only.
- After reboot, wired SSH returned at the existing static address, the existing UniFi enrollment was retained, and all three production SSIDs were up across five interfaces. The network, Wi-Fi, SSH and enrollment files matched the pre-flash copies. This test checked the interfaces on the AP. It did not test a fresh client association or DHCP lease on each SSID.

## Lock to AP (introduced in r17)

- Added opt-in support for UniFi's **Lock to AP** in the validated five-interface setup. When UniFi locks a client to another AP, UniCube applies the controller's deny entries locally and restores them after reboot. Unlocking clears those entries.
- Tested on the full r17 firmware with one client locked to a genuine AC In-Wall. The AirCube restored all five deny entries after reboot and cleared all five after unlocking. It retained its UniFi enrollment, returned Online with a GbE uplink, and all three production SSIDs and wired SSH came back.
- The test verified the AirCube's live access rules. A fresh client association to the AirCube after unlocking was outside the test. Other WLAN layouts remain unverified.

Lock handling requires the approved five-interface controller configuration and the local opt-in file `/etc/unicube/client-locks-enabled`. The firmware includes `hostapd_cli`. Enable the opt-in only after validating the five-interface configuration on your device.

## What works

- UniFi adoption and telemetry, including wireless clients, Wi-Fi Experience, wired clients, negotiated link speeds, and a read-only uplink in Port Manager.
- SSID provisioning for validated configurations, with WPA2, WPA3 SAE, and mixed WPA2/WPA3 modes.
- Firmware starts out as DHCP addressing just like a real In-Wall AC, but allows setting to a static IP within the UniFi UI.
- Renaming the device within the UniFi UI.
- UniFi LED control. On, Off, and Locate all function as intended from the UniFi UI.
- Tagged VLAN provisioning has been tested in that it applies, but functionality has not been fully verified.

## Current limits

- The supplied image targets the airCube AC on OpenWrt 25.12.6, ath79/generic. The airCube ISP is outside this release.
- Provisioning is scoped to validated configurations. General SSID and radio changes, VLAN-backed SSIDs, automatic channel selection, transmit power, and broader per-port profiles remain open.
- Use wired SSH for firmware updates. UniFi's stock firmware updater has no handler in UniCube.

## Looking for airCube ISP testers

I'd welcome help porting and testing UniCube on the **airCube ISP**. It needs a separate build for that model (Since the CPU and Network stack differs). Use the r18 sysupgrade image below only on the airCube AC. If you volunteer, start with a spare ISP unit, confirm that its serial console works, and have a known-good image and a recovery procedure ready before flashing. Please share the exact model, OpenWrt version, and what you were able to verify.

## Installing from OpenWrt

Use the sysupgrade image on an **airCube AC already running OpenWrt**. Installing OpenWrt from Ubiquiti firmware is outside the scope of this project. The image includes the agent and its provisioning helpers. Managed provisioning requires you to set up enrollment and approved configurations for your own controller.

1. Connect through a wired LAN port. Confirm `cat /tmp/sysinfo/board_name` returns `ubnt,aircube-ac`. Save an OpenWrt configuration backup off the AP and keep a known-good recovery image available.
2. Verify the image against `SHA256SUMS` on your computer, then copy the sysupgrade image to `/tmp` over SSH. On the AP, run `sysupgrade -T /tmp/unicube-0.2.2-r18-aircube-ac-sysupgrade.bin`. Stop if validation fails. Check memory before staging because `/tmp` uses RAM and loaded radios can leave little headroom.
3. From wired SSH, run `sysupgrade /tmp/unicube-0.2.2-r18-aircube-ac-sysupgrade.bin` to keep the current configuration. Allow several minutes for the reboot. Reconnect using the existing management address. For a fresh configuration the LAN bridge requests DHCP.
4. Confirm wired SSH and your Wi-Fi interfaces before enrolling or applying settings. If already enrolled in the UniFi UI, verify the existing device returns Online.

The image is AP-focused and ships without LuCI or a local DHCP server. The upstream network supplies DHCP to clients.
