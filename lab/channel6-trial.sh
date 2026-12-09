#!/bin/sh
# Apply an approved 2.4 GHz channel with rollback on failed health checks.
set -eu
state=/etc/unicube/wireless-cutover
candidate=$state/candidate/wireless
target=${2:-6}
case "$target" in 1|6|11|auto) ;; *) exit 2 ;; esac
health() {
    iw dev | awk -v channel="$1" -v center="$2" '
        FILENAME == ARGV[1] {
            if ($1 ~ /^phy1-ap[0-9]$/) { expected[$1]=1; count++ }
            next
        }
        /Interface / { iface=$2 }
        /channel / && iface in expected && ($6==20 && (channel=="auto" || ($2==channel && $9==center))) { good[iface]=1 }
        END {
            for (iface in good) matched++
            exit !(count > 0 && count == matched)
        }' /etc/unicube/wireless-cutover/interfaces -
}
channel_health() {
    case "$1" in
        1) health 1 2412 || return 1 ;;
        6) health 6 2437 || return 1 ;;
        11) health 11 2462 || return 1 ;;
        auto) health auto 0 || return 1 ;;
    esac
    /usr/libexec/unicube-lab/attest-five-wlans.sh --attest-wlans
}
case "$1" in
    health) [ "$(uci -q get wireless.radio1.channel)" = "$target" ] && channel_health "$target"; exit ;;
    trial) ;;
    *) exit 2 ;;
esac
exec 9>>/tmp/unicube-management.lock
flock -x 9
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
[ "$(uci get wireless.radio1.htmode)" = HT20 ]
[ -z "$(uci changes wireless)" ]
prior=$(uci get wireless.radio1.channel)
case "$prior" in 1|6|11|auto) ;; *) exit 1 ;; esac
for n in $(seq 1 5); do
    if channel_health "$prior"; then break; fi
    [ "$n" -lt 5 ] || exit 1
    sleep 2
done
[ "$prior" != "$target" ] || exit 0
failure=/tmp/unicube-radio1-channel-failure
if [ -f "$failure" ] && [ "$(cat "$failure")" = "$prior $target" ]; then
    exit 1
fi

# For fixed channels, require a permitted live 20 MHz channel.
if [ "$target" != auto ]; then
    iw phy phy1 channels | awk -v frequency="$((2407 + 5 * target))" '
        /MHz \[/ {row=($2==frequency)}
        row && tolower($0) ~ /disabled|radar|no ir/ {bad=1}
        row && /Channel widths:.*20MHz/ {ok=1}
        END {exit !(ok && !bad)}'
fi
work=$(mktemp -d /tmp/unicube-channel.XXXXXX)
cp -p "$candidate" "$work/wireless"
restart_radio() {
    wifi down radio1 || return 1
    for n in $(seq 1 20); do
        if ! iw dev | grep -Eq 'Interface phy1-ap[0-9]+$'; then
            wifi up radio1
            return
        fi
        sleep 1
    done
    return 1
}
rollback() {
    cp -p "$work/wireless" /etc/config/wireless.channel-restore &&
    mv -f /etc/config/wireless.channel-restore /etc/config/wireless &&
    cp -p "$work/wireless" "$candidate" &&
    { uci -q revert wireless.radio1.channel || :; } &&
    restart_radio
}
success=0
trap 'if [ "$success" = 0 ]; then
    printf "%s %s\n" "$prior" "$target" >"$failure"
    rollback || logger -t unicube "Channel rollback failed"
fi; rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
uci set "wireless.radio1.channel=$target"
restart_radio
for n in $(seq 1 30); do
    if channel_health "$target"; then
        uci commit wireless
        cp -p /etc/config/wireless "$candidate.channel-next"
        mv -f "$candidate.channel-next" "$candidate"
        channel_health "$target"
        rm -f "$failure"
        success=1
        exit 0
    fi
    sleep 1
done
exit 1
