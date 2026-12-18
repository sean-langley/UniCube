# UniCube r70 test build

Adds opt-in UniFi SSH public-key provisioning on airCube AC. UniCube
preserves keys installed outside its managed block. See the source
provisioning notes for scope and opt-in behavior.

The test AP hardware test: a temporary MIPS harness used the r70 inform
decoder and configuration apply path. It replayed authenticated UniFi
setparam messages based on the AP's approved configuration, using a
disposable session. Dropbear accepted the disposable Ed25519 key after
the add and rejected it after the remove. The original key file matched
byte-for-byte afterward, and a fresh SSH connection with the original
credentials worked. The enrollment and network, wireless, and Dropbear
configuration hashes matched before and after. The existing WLAN
attestation passed and the uplink reported 1000 Mbps full duplex.

The replay was repeated after a wired r70 sysupgrade. The test AP
returned Online under the same enrollment. The pre-upgrade authorized
keys, enrollment, network, wireless and Dropbear configuration hashes
matched after reboot. Both replay operations passed on the installed r70
system using the temporary harness, and the wired SSH, three production
SSID and 1 Gbps full-duplex uplink checks passed again. No site-wide
controller changes were made. Live controller delivery of key changes
remains unverified.
