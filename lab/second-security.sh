#!/bin/sh
# Test helper for a controller profile that passed the Second Pilot security validator.
set -eu
umask 077
[ "$#" -ge 1 ] && [ "$#" -le 2 ]
root=${2:-$(cd "$(dirname "$0")" && pwd)}
pilot="$root/pilot"
config="$pilot/second.conf"
lock="$pilot/security-lock"
device=/sys/class/net/uc-test1
case "$1" in
    psk) akm=WPA-PSK; pmf=0 ;;
    sae) akm=SAE; pmf=2 ;;
    mixed) akm='WPA-PSK SAE'; pmf=1 ;;
    *) exit 2 ;;
esac
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
grep -Fxq 'ssid=UniCube Second Pilot' "$config"
grep -Fxq 'interface=uc-test1' "$config"
grep -q '^wpa_passphrase=.' "$config"
"$root/health" uc-test1
if grep -Fxq "wpa_key_mgmt=$akm" "$config" &&
    { grep -Fxq "ieee80211w=$pmf" "$config" ||
      { [ "$pmf" = 0 ] && ! grep -q '^ieee80211w=' "$config"; }; }; then
    [ "$(ubus -t 5 call hostapd.uc-test1 get_status | jsonfilter -e '@.status')" = ENABLED ]
    exit
fi
mkdir "$lock"
changed=0
stop_second() {
    [ ! -e "$device" ] || ubus -t 5 call hostapd config_remove '{"iface":"uc-test1"}' >/dev/null
    [ ! -e "$device" ]
}
start_second() {
    ubus -t 5 call hostapd config_add "{\"iface\":\"phy1\",\"config\":\"$config\"}" >/dev/null || return
    [ "$(ubus -t 5 call hostapd.uc-test1 get_status | jsonfilter -e '@.status')" = ENABLED ] &&
        "$root/health" uc-test1
}
finish() {
    if [ "$changed" = 1 ]; then
        if ! stop_second || ! cp -p "$lock/original" "$config" || ! start_second; then
            echo 'Second Pilot security rollback failed; saved configuration retained' >&2
            return 1
        fi
    fi
    rm -f "$lock/original" "$lock/candidate"
    rmdir "$lock"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM
cp -p "$config" "$lock/original"
awk -v akm="$akm" -v pmf="$pmf" '
    /^wpa_key_mgmt=/ { print "wpa_key_mgmt=" akm; next }
    /^ieee80211w=|^sae_require_mfp=/ { next }
    { print }
    END { print "ieee80211w=" pmf; if (pmf) print "sae_require_mfp=1" }
' "$config" > "$lock/candidate"
chgrp network "$lock/candidate"
chmod 640 "$lock/candidate"
changed=1
stop_second
mv "$lock/candidate" "$config"
start_second
changed=0
