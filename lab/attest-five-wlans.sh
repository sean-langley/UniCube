#!/bin/sh
set -eu
. /usr/libexec/unicube-lab/wlan-bridge.sh
[ "$#" -eq 1 ]
case "$1" in --attest-five|--attest-lock-wlans|--attest-wlans) ;; *) exit 2 ;; esac
state=/etc/unicube/wireless-cutover
test -f "$state/confirmed"
cmp -s "$state/candidate/wireless" /etc/config/wireless
sha256sum -c "$state/protected.sha" >/dev/null
expected="$state/interfaces"
[ -s "$expected" ]
while read -r i ssid; do
    case "$i" in phy[01]-ap[0-9]) ;; *) exit 1 ;; esac
    [ -n "$ssid" ]
    wlan_bridge_member "$i"
    test "$(ubus -t 2 call "hostapd.$i" get_status | jsonfilter -e '@.status')" = ENABLED
done <"$expected"
iw dev | awk '/Interface/{i=$2} /^[[:space:]]*ssid / && i ~ /^phy[01]-ap/ {print i, substr($0,index($0,"ssid ")+5)}' |
    sort | cmp -s "$expected" -
