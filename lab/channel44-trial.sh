#!/bin/sh
# Channel 36 to 44 at VHT80 only. Never commit this timed trial.
set -eu
state=/tmp/unicube-channel44
health() {
    iw dev | awk -v channel="$1" -v center="$2" '
        FILENAME == ARGV[1] {
            if ($1 ~ /^phy0-ap[0-9]$/) { expected[$1]=1; count++ }
            next
        }
        /Interface / { iface=$2 }
        /channel / && iface in expected && ($2==channel && $6==80 && $9==center) { good[iface]=1 }
        END {
            for (iface in good) matched++
            exit !(count > 0 && count == matched)
        }' /etc/unicube/wireless-cutover/interfaces -
}
case "$1" in
health)
    [ -f "$state/active" ] && health 44 5210
    exit ;;
trial) ;;
*) exit 2 ;;
esac
exec 9>>/tmp/unicube-management.lock
flock -x 9
if [ -d "$state" ]; then "$0" health; exit; fi
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
[ "$(uci get wireless.radio0.channel)" = 36 ]
[ "$(uci get wireless.radio0.htmode)" = VHT80 ]
[ -z "$(uci changes wireless)" ]
/usr/libexec/unicube-lab/attest-five-wlans.sh --attest-wlans
health 36 5210
# Require all four live subchannels to permit VHT80 without DFS.
iw phy phy0 channels | awk '
    /MHz \[/ {
        row=0
        if ($2==5180 || $2==5200 || $2==5220 || $2==5240) {
            row=$2
            if (tolower($0) ~ /disabled|radar|no ir/) bad=1
        }
    }
    row && tolower($0) ~ /disabled|radar|no ir/ {bad=1}
    row && /Channel widths:.*VHT80/ {ok[row]=1}
    END {exit !(ok[5180] && ok[5200] && ok[5220] && ok[5240] && !bad)}'
mkdir -m 700 "$state"
(
    trap '' HUP
    sleep 100
    flock -x 9
    rm -f "$state/active"
    uci -q revert wireless.radio0.channel || [ "$(uci get wireless.radio0.channel)" = 36 ]
    wifi reload radio0
    for n in $(seq 1 25); do
        if health 36 5210 && /usr/libexec/unicube-lab/attest-five-wlans.sh --attest-wlans; then
            touch "$state/restored"; exit
        fi
        sleep 1
    done
    exit 1
) </dev/null >"$state/watchdog.log" 2>&1 9>>/tmp/unicube-management.lock &
uci set wireless.radio0.channel=44
wifi reload radio0
for n in $(seq 1 22); do
    if health 44 5210; then
        /usr/libexec/unicube-lab/attest-five-wlans.sh --attest-wlans || exit 1
        touch "$state/active"; exit
    fi
    sleep 1
done
exit 1
