#!/bin/sh
# Local integration helper for the pinned two-SSID controller profile.
set -eu
umask 077
root=$(cd "$(dirname "$0")" && pwd)
runtime=/tmp/unicube-second-test
case "${1:-}" in
    --ensure-second) mode=psk ;;
    --ensure-second-sae) mode=sae ;;
    --ensure-second-mixed) mode=mixed ;;
    *) exec "$root/native-wlan.sh" "$@" ;;
esac
"$root/native-wlan.sh" --attest
if [ ! -d "$runtime" ]; then
    mkdir -m 710 "$runtime"
    mkdir -m 750 "$runtime/pilot"
    chgrp network "$runtime" "$runtime/pilot"
    ln -s "$root/pilot/test.conf" "$runtime/pilot/test.conf"
fi
for name in native-add-wlan.sh health second-bssid; do
    cp "$root/$name" "$runtime/$name.next"
    chmod 700 "$runtime/$name.next"
    mv -f "$runtime/$name.next" "$runtime/$name"
done
"$runtime/native-add-wlan.sh" --create < "$root/second-input"
if [ -x "$root/second-security.sh" ]; then
    "$root/second-security.sh" "$mode" "$runtime"
else
    [ "$mode" = psk ]
fi
