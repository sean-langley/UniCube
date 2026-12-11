# airCube ISP test target

The airCube ISP uses QCA9533 and the `ubnt_aircube-isp` device profile on OpenWrt ath79/generic. It has one 2.4 GHz radio and 10/100 Ethernet ports. The airCube AC image has a different device profile and includes an additional 5 GHz radio driver and firmware.

The ISP configuration fragment selects the ISP image with ath9k, swconfig, wired SSH, basic wpad, and UniCube. Board-specific switch mapping, controller radio capability advertisement, and helper support require ISP validation before deploying this image. The fragment is a build starting point.

Measure `MemAvailable`, UniCube RSS, and wpad RSS with an enrolled unit across idle, typical client traffic, configuration receipt, WLAN creation, and failed apply with rollback. Check kernel logs for OOM and service restart events. Flash size and an AC test do not establish ISP memory stability.
