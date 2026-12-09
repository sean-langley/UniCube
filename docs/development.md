# UniCube development

## Build

On Linux, from a shell with GNU make and fakeroot:

```sh
SOURCE_DATE_EPOCH=1796670000 \
  ./openwrt/build-staged.sh /path/to/openwrt-25.12.6 ./dist
```

Use an already-populated OpenWrt ath79/generic build tree with the GCC 14.3.0 musl toolchain, target mbedTLS, json-c and zlib development files, and the OpenWrt host `apk` tool. This command was used for the delivered APK. For integration into an SDK or firmware build, run `./firmware/aircube-ac/stage-package.sh /path/to/openwrt-25.12.6` and select `unicube` in the package menu.

The independent test takes the executable or an emulator command prefix. It needs Python 3 and `cryptography`.

```sh
python3 tests/interop.py qemu-mips -cpu 24Kc -L /path/to/openwrt-rootfs \
  ./dist/unicube-mips_24kc
```

## Lab use

On a disposable OpenWrt image, the local package can be installed using:

```sh
apk --network=no add --allow-untrusted --force-non-repository ./unicube-0.2.2-r18-mips_24kc.apk
```

The local APK is unsigned. The dependency set is `hostapd-utils libc libgcc1 libmbedtls21 libjson-c5 zlib`. Check that these are installed on the intended firmware before using the constrained AP's package manager. The standalone ELF can also run from `/tmp` without installing an APK.

Use a disposable controller, an isolated management network, a fresh locally administered MAC, and a private state path. The factory CBC key is public. Enrollment is an explicit `-e` option and the LED is an explicit `-l` option. The positional arguments are controller IPv4, port, device IPv4, device MAC, and state file. `-n` sends a single inform. After enrollment, use the saved file with the same controller and MAC. Keep separate paths for separate lab identities.

On AirCube AC the profile reports UAP-AC-IW (`U7IW`). The daemon
uses the configured IPv4 controller endpoint and bounded HTTP inform
exchanges. It reports system telemetry and can report downstream switch
ports and learned wired clients. Version 0.2.2 can collect radio survey, BSS and authorized Wi-Fi station
statistics after authenticated enrollment. The service enables that telemetry
by default when it is running, with the UCI radio_stats option available to disable it.

The LED path is `/sys/class/leds/leds-spi-byte:white:status`. If explicitly enabled, UniCube uses the kernel brightness and timer controls. The status light is off pending enrollment and solid after the key is stored. Authenticated locate uses the timer trigger with a two-minute ceiling, and the controller's LED-disable setting takes precedence. The base-light node is absent from the stock 25.12.6 AirCube AC device tree. See the [AirCube AC firmware build notes](../firmware/aircube-ac/README.md) for the board and SPI patches.
