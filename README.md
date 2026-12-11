# UniCube 0.2.2

UniCube is a native C inform agent for the Ubiquiti AirCube AC running
OpenWrt 25.12.6. The AirCube profile presents as a UAP-AC-IW and has been
tested against a disposable UniFi Network 10.4.57 controller. Initial
adoption can run in inform-only mode. UniFi may show Provisioning while
the agent withholds acknowledgment of unapplied controller configuration.

The unsigned mips_24kc APK and the standalone executable run on the
existing AP-only firmware. Installation defaults to an inactive service.
An isolated WLAN test path has verified SSID rename, radio and BSS
telemetry on both bands, and a controller-triggered reboot and recovery.
Physical tagged VLAN forwarding is deferred. The channel and VLAN
planners are read-only and do not apply controller pushes.

See the [compatibility matrix](docs/compatibility.md) for hardware evidence, test scope, and current gaps.

## Repository

| Path | Purpose |
| --- | --- |
| `src/` | Inform codec, HTTP exchange, session state, system telemetry, LED control |
| `openwrt/` | OpenWrt package recipe, procd service, lab package builder |
| `tests/interop.py` | Independent CBC, GCM, and enrollment exchanges |
| `firmware/aircube-ac/` | Recovered board and SPI timing patches |
| `artifacts/` | Earlier prototype artifacts |
| `docs/validation.md` | Bench results, hardware baseline, and remaining gates |
| `docs/upstream.md` | Source review and licensing |
| `docs/provisioning.md` | Implementation sequence and rollback contract |

## Build

On Linux, from a shell with GNU make and fakeroot:

```sh
SOURCE_DATE_EPOCH=1796670000 \
  ./openwrt/build-staged.sh /path/to/openwrt-25.12.6 ./dist
```

Use an already-populated OpenWrt ath79/generic build tree with the GCC 14.3.0 musl toolchain, target mbedTLS, json-c and zlib development files, and the OpenWrt host `apk` tool. This command was used for the delivered APK. For integration into an SDK or firmware build, copy the project into the build tree's `package/unicube/` and select `unicube` in the package menu. The SDK recipe is supplied for integration. The staged builder produced the verified artifact.

The independent test takes the executable or an emulator command prefix. It needs Python 3 and `cryptography`.

```sh
python3 tests/interop.py qemu-mips -cpu 24Kc -L /path/to/openwrt-rootfs \
  ./artifacts/unicube-mips_24kc
```

## Lab use

On a disposable OpenWrt image, the local package can be installed using:

```sh
apk --network=no add --allow-untrusted --force-non-repository ./unicube-0.2.2-r1-mips_24kc.apk
```

The local APK is unsigned. The dependency set is `libc libgcc1 libmbedtls21 libjson-c5 zlib`. Check that these are installed on the intended firmware before using the constrained AP's package manager. The standalone ELF can also run from `/tmp` without installing an APK.

Use a disposable controller, an isolated management network, a fresh locally administered MAC, and a private state path. The factory CBC key is public. Enrollment is an explicit `-e` option and the LED is an explicit `-l` option. The positional arguments are controller IPv4, port, device IPv4, device MAC, and state file. `-n` sends a single inform. After enrollment, use the saved file with the same controller and MAC. Keep separate paths for separate lab identities.

On AirCube AC the profile reports UAP-AC-IW (`U7IW`). The daemon
uses the configured IPv4 controller endpoint and bounded HTTP inform
exchanges. It reports system telemetry and can report downstream switch
ports and learned wired clients. Version 0.2.2 can collect radio survey, BSS and authorized Wi-Fi station
statistics after authenticated enrollment. The service enables that telemetry
by default when it is running, with the UCI radio_stats option available to disable it.

The LED path is `/sys/class/leds/leds-spi-byte:white:status`. If explicitly enabled, UniCube uses the kernel brightness and timer controls. The status light is off pending enrollment and solid after the key is stored. Authenticated locate uses the timer trigger with a two-minute ceiling, and the controller's LED-disable setting takes precedence. The base-light node is absent from the stock 25.12.6 AirCube AC device tree. See the recovered patches and verification in the validation notes.
