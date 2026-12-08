#!/bin/sh
# Channel 36 VHT80 to VHT40 only. Never commit this timed trial.
set -eu
state=/tmp/unicube-radio40
health() {
    iw dev | awk -v width="$1" -v center="$2" '
        /Interface phy0-ap[01]$/ { ap=1; next }
        /Interface / { ap=0 }
        ap && /channel / { count++; if ($2==36 && $6==width && $9==center) good++ }
        END {exit !(count==2 && good==2)}'
}
case "$1" in
health)
    [ -f "$state/active" ] && health 40 5190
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
/usr/libexec/unicube-lab/attest-five-wlans.sh --attest-five
health 80 5210
# Validate both 20 MHz subchannels and the applicable HT40 direction.
iw phy phy0 channels | awk '
    /5180 MHz \[36\]/ {primary=($0 !~ /disabled|radar|no IR/); row=36; next}
    /5200 MHz \[40\]/ {secondary=($0 !~ /disabled|radar|no IR/); row=40; next}
    /MHz \[/ {row=0}
    row && /[Nn]o IR|[Rr]adar/ {bad=1}
    row==36 && /Channel widths:.*HT40\+/ {plus=1}
    row==40 && /Channel widths:.*HT40-/ {minus=1}
    END {exit !(primary && secondary && plus && minus && !bad)}'
mkdir -m 700 "$state"
(
    trap '' HUP
    sleep 75
    flock -x 9
    rm -f "$state/active"
    uci revert wireless.radio0.htmode
    wifi reload radio0
    for n in $(seq 1 25); do
        if health 80 5210 && /usr/libexec/unicube-lab/attest-five-wlans.sh --attest-five; then
            touch "$state/restored"; exit
        fi
        sleep 1
    done
    exit 1
) </dev/null >"$state/watchdog.log" 2>&1 9>>/tmp/unicube-management.lock &
uci set wireless.radio0.htmode=VHT40
wifi reload radio0
for n in $(seq 1 22); do
    if health 40 5190; then touch "$state/active"; exit; fi
    sleep 1
done
exit 1
