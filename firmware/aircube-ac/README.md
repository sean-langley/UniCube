# Build UniCube 0.2.2-r16 for the airCube AC

Build on Linux using the OpenWrt build prerequisites. Check out OpenWrt
commit `64900e756efa667774214f9c6b17c113222e01f7` (v25.12.6).
Use the packages and LuCI feeds pinned in that commit's `feeds.conf.default`.
The tested build used packages `093d551675b1119a06ef224d419905e8d6b2af1a`
and LuCI `75a306df84a020c57a631ef5b4c02ace56d93387`.

From the OpenWrt tree, with UNI pointing at this directory:

```sh
git apply "$UNI/board-led.patch" "$UNI/board-management-dhcp.patch"
cp "$UNI/999-aircube-ac-spi-led-timing.patch" target/linux/ath79/patches-6.12/
./scripts/feeds update packages luci
./scripts/feeds install -a -p packages
./scripts/feeds install -a -p luci
sh "$UNI/stage-package.sh" .
cp "$UNI/r16.config" .config
make defconfig
make
```

The image is under `bin/targets/ath79/generic/`. Local build keys and
timestamps can affect the bytes produced. The source archive contains
UniCube and its OpenWrt build inputs. Obtain upstream source from the
pinned OpenWrt tree and feeds. See `docs/upstream.md` for provenance.

## r17 build

Use `r17.config` as the seed configuration for this release. The r17
package depends on `hostapd-utils` for the Lock to AP feature. See the
release notes for the local opt-in and the validated WLAN layout.

## r20 build

Use `r20.config` and apply `hostapd-maclist-permissions.patch` at the
root of the OpenWrt source tree before building the firmware.
