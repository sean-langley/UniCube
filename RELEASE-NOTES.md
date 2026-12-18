# UniCube v0.3.1

UniFi SSH public-key provisioning is now enabled by default on managed airCube AC devices. Locally installed keys take precedence over duplicates in the UniFi key list, preserving local restrictions. To opt out, create `/etc/unicube/disable-controller-ssh-keys`. The opt-out stops future updates to UniCube-managed keys.

After a settings-preserving wired upgrade, the test AP retained its existing SSH key, UniFi enrollment, full-duplex GbE uplink, and all three production SSIDs. Authenticated replay on the AP verified adding and removing a disposable key, blocking provisioning with the opt-out marker, and resuming provisioning when the marker was removed. The replay used an isolated key file, and live controller delivery remains unverified.

Use the airCube AC sysupgrade image on a device already running OpenWrt. See the [compatibility matrix](https://github.com/sean-langley/UniCube/blob/v0.3.1/README.md#compatibility-matrix).
