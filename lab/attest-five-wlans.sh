#!/bin/sh
set -eu
[ "$#" -eq 1 ] && [ "$1" = --attest-five ]
state=/etc/unicube/wireless-cutover
test -f "$state/confirmed"
cmp -s "$state/candidate/wireless" /etc/config/wireless
sha256sum -c "$state/protected.sha" >/dev/null
for i in phy0-ap0 phy0-ap1 phy1-ap0 phy1-ap1 phy1-ap2; do
    test -L "/sys/class/net/br-lan/brif/$i"
    test "$(ubus -t 2 call "hostapd.$i" get_status | jsonfilter -e '@.status')" = ENABLED
done
iw dev | awk '/Interface/{i=$2} /^[[:space:]]*ssid / && i ~ /^phy[01]-ap/ {print i, substr($0,index($0,"ssid ")+5)}' |
    sort | cmp -s "$state/interfaces" -
