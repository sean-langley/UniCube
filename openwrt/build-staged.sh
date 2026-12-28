#!/bin/sh
# Build the lab APK using libraries from an already populated 25.12.6 build tree.
set -eu
umask 022

if [ "$#" -ne 2 ]; then
    echo "Usage: $0 OPENWRT_BUILD_TREE OUTPUT_DIRECTORY" >&2
    exit 2
fi
source_dir=$(cd "$(dirname "$0")/.." && pwd)
version=$(sed -n 's/^PKG_VERSION:=//p' "$source_dir/openwrt/Makefile")
release=$(sed -n 's/^PKG_RELEASE:=//p' "$source_dir/openwrt/Makefile")
[ -n "$version" ] && [ -n "$release" ]
package="unicube-$version-r$release-mips_24kc.apk"
tree=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
export STAGING_DIR="$tree/staging_dir"
tools="$STAGING_DIR/toolchain-mips_24kc_gcc-14.3.0_musl/bin/mips-openwrt-linux-musl"
target="$STAGING_DIR/target-mips_24kc_musl/usr"
apk="$STAGING_DIR/host/bin/apk"

scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM
cd "$scratch"
cp -R "$source_dir/src" "$source_dir/Makefile" .
make CC="$tools-gcc" CPPFLAGS="-D_GNU_SOURCE -I$target/include" \
    CFLAGS="-Os -ffunction-sections -fdata-sections -march=24kc -msoft-float -fstack-protector-strong -fPIE" \
    LDFLAGS="-L$target/lib -Wl,--gc-sections,-z,relro,-z,now -pie"
"$tools-strip" unicube
root="$scratch/root"
metadata="$root/lib/apk/packages"
install -D -m 755 unicube "$root/usr/sbin/unicube"
install -D -m 755 "$source_dir/openwrt/files/unicube.init" "$root/etc/init.d/unicube"
install -D -m 755 "$source_dir/openwrt/files/unicube-aircube-memory.init" "$root/etc/init.d/unicube-aircube-memory"
install -D -m 755 "$source_dir/openwrt/files/unicube-vlan-guards.init" "$root/etc/init.d/unicube-vlan-guards"
install -D -m 755 "$source_dir/openwrt/files/unicube-isolation.init" "$root/etc/init.d/unicube-isolation"
install -D -m 755 "$source_dir/openwrt/files/unicube-steering.init" "$root/etc/init.d/unicube-steering"
install -D -m 755 "$source_dir/openwrt/files/unicube-options-replay.init" "$root/etc/init.d/unicube-options-replay"
install -D -m 755 "$source_dir/openwrt/files/unicube-port-profiles.init" "$root/etc/init.d/unicube-port-profiles"

install -D -m 600 "$source_dir/openwrt/files/unicube.config" "$root/etc/config/unicube"
install -D -m 644 "$source_dir/openwrt/files/keep-unicube" "$root/lib/upgrade/keep.d/unicube"
install -D -m 755 "$source_dir/lab/unicube-isolated-wlan.init" "$root/etc/init.d/unicube-isolated-wlan"
for script in isolated-wlan.sh managed-wlan.sh restore-isolated-wlan.sh wlan-state.sh native-wlan.sh native-add-wlan.sh native-dual-wlan.sh second-security.sh wlan-bridge.sh attest-five-wlans.sh management-dispatch.sh management-rollback.sh vlan99-trial.sh port-profiles.sh radio40-trial.sh power12-trial.sh channel44-trial.sh channel6-trial.sh radio5-apply.sh wlan-edit-apply.sh wlan-isolation-rules.sh wlan-steering.sh lock-ap-live.sh lock-ap-state.sh; do
    install -D -m 755 "$source_dir/lab/$script" "$root/usr/libexec/unicube-lab/$script"
done
mkdir -p "$metadata"
printf '%s\n' /etc/config/unicube > "$metadata/unicube.conffiles"
hash=$(sha256sum "$root/etc/config/unicube" | cut -d' ' -f1)
printf '%s %s\n' /etc/config/unicube "$hash" > "$metadata/unicube.conffiles_static"
(cd "$root" && find etc usr lib/upgrade -type f | sed 's|^|/|' | sort) > "$metadata/unicube.list"
if [ -n "${SOURCE_DATE_EPOCH:-}" ]; then
    find "$root" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
fi
fakeroot -- sh -c 'chown -Rh 0:0 "$1"; shift; exec "$@"' sh "$root" \
    "$apk" mkpkg --info name:unicube --info "version:$version-r$release" \
    --info arch:mips_24kc --info license:GPL-2.0-or-later \
    --info 'description:UniCube native AirCube inform agent' \
    --info 'depends:hostapd-utils libc libgcc1 libmbedtls21 libjson-c5 zlib' \
    --files "$root" --output "$out/$package"
install -m 755 unicube "$out/unicube-mips_24kc"
"$tools-readelf" -h -A -d -l unicube |
    awk '/Class:|Data:|Machine:|Flags:|interpreter:|NEEDED|ISA:|FP ABI:/'
wc -c "$out/unicube-mips_24kc" "$out/$package"
