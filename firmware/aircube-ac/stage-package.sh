#!/bin/sh
# Add the local agent to an OpenWrt source tree before selecting the AirCube profile.
set -eu
[ "$#" -eq 1 ] || { echo "Usage: $0 OPENWRT_SOURCE" >&2; exit 2; }
project=$(cd "$(dirname "$0")/../.." && pwd)
tree=$(cd "$1" && pwd)
stage="$tree/package/unicube"
[ -f "$tree/include/package.mk" ] && [ ! -e "$stage" ] || exit 1
mkdir "$stage"
cp -R "$project/src" "$project/lab" "$project/openwrt/files" "$stage/"
cp "$project/LICENSE" "$stage/"
cp "$project/Makefile" "$stage/native.mk"
sed -e 's|\.\./src/|src/|g' -e 's|\.\./lab/|lab/|g' \
    -e 's|$(CP) ../Makefile ../LICENSE $(PKG_BUILD_DIR)/|$(CP) native.mk $(PKG_BUILD_DIR)/Makefile; $(CP) LICENSE $(PKG_BUILD_DIR)/|' \
    -e 's|CFLAGS="$(TARGET_CFLAGS)|CPPFLAGS="$(TARGET_CPPFLAGS) -D_GNU_SOURCE" CFLAGS="$(TARGET_CFLAGS)|' \
    "$project/openwrt/Makefile" > "$stage/Makefile"
