# UniCube v0.2.2-r24 prerelease

r24 brings the tested radio provisioning changes and pilot Wi-Fi options into the full airCube AC image. UniCube presents as an AC In-Wall for the closest fit to its switch ports.

- The 2.4 GHz radio supports Auto and channels 1, 6, and 11 at 20 MHz in the validated scope. The 5 GHz path supports channels 36 and 44, widths of 40 and 80 MHz, and Auto or 12 dBm transmit power in the validated scope. The agent serializes radio restarts and checks the approved Wi-Fi inventory before acknowledging a change. A forced 5 GHz apply failure restored the previous settings.
- On the Bedroom AP-only WPA2 pilot, UniFi applied hidden SSID, DTIM, U-APSD, and optional PMF. A client negotiated PMF, and a forced replacement failure restored the previous pilot settings.
- The patched hostapd supports a local per-SSID association threshold. On the pilot, a client measured at −51 dBm connected with the threshold at −75 dBm and was rejected at −20 dBm. It reconnected after restoration to −75 dBm. UniFi's radio-wide Minimum RSSI control is separate.
- The full image was flashed over wired SSH. Bedroom AP returned Online with its existing enrollment and all three production SSIDs. The pilot returned with its saved threshold. Port Manager showed the read-only GbE uplink to the upstream switch.

## Current limits

Provisioning still requires a locally approved controller baseline. The supported radio and pilot option values above can change without approving each push when the rest of the configuration matches that baseline. Other changes can still require a matching profile. The private pilot baseline and credentials are site-specific.

Tagged Port 2 provisioning has been applied, with physical forwarding still unverified. Guest VLAN isolation and guest DHCP were outside this test. UniFi's firmware offers do not install firmware on the device.

Use the sysupgrade image on an **airCube AC already running OpenWrt**. Back up the settings, verify the image against `SHA256SUMS`, and upgrade over wired SSH with settings preserved. The airCube ISP requires a separate build. See the [project README](https://github.com/sean-langley/UniCube#installing-from-openwrt).
