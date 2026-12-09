#!/bin/sh
# AirCube 5 GHz 12 dBm trial. The watchdog restores automatic power.
set -eu
state=/tmp/unicube-power12
attest=/usr/libexec/unicube-lab/attest-five-wlans.sh
power() {
    iw dev | awk -v wanted="$1" '
        FILENAME == ARGV[1] {
            if ($1 ~ /^phy0-ap[0-9]$/) { expected[$1]=1; count++ }
            next
        }
        /Interface / { iface=$2 }
        /txpower/ && iface in expected && ($2==wanted) { good[iface]=1 }
        END {
            for (iface in good) matched++
            exit !(count > 0 && count == matched)
        }' /etc/unicube/wireless-cutover/interfaces -
}
case "${1:-}" in
health) [ -f "$state/active" ] && power 12 && "$attest" --attest-wlans; exit ;;
trial) ;;
*) exit 2 ;;
esac
exec 9>>/tmp/unicube-management.lock
flock -x 9
if [ -d "$state" ]; then exec "$0" health; fi
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
[ "$(uci -q get wireless.radio0.band)" = 5g ]
[ "$(uci -q get wireless.radio0.channel)" = 36 ]
[ "$(uci -q get wireless.radio0.htmode)" = VHT80 ]
[ -z "$(uci -q get wireless.radio0.txpower)" ]
[ -z "$(uci changes wireless)" ]
"$attest" --attest-wlans
power 23
mkdir -m 700 "$state"
(
    trap '' HUP
    sleep 75
    flock -x 9
    rm -f "$state/active"
    iw phy phy0 set txpower auto
    power 23 && "$attest" --attest-wlans && touch "$state/restored"
) </dev/null >"$state/watchdog.log" 2>&1 9>>/tmp/unicube-management.lock &
iw phy phy0 set txpower fixed 1200
power 12
touch "$state/active"
