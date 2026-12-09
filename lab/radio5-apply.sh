#!/bin/sh
set -eu
[ "$#" = 5 ]
action=$1 channel=$2
case "$3" in 11naht40) width=40 ;; 11naht80) width=80 ;; *) exit 2 ;; esac
case "$channel" in 36|44) ;; *) exit 2 ;; esac
case "$4 $5" in 'auto 0') power=auto ;; 'custom 12') power=12 ;; *) exit 2 ;; esac
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
[ "$(uci get wireless.radio0.band)" = 5g ]
scope=/etc/unicube/wireless-cutover
candidate=$scope/candidate/wireless
attest=/usr/libexec/unicube-lab/attest-five-wlans.sh
live() {
    iw dev | awk -v ch="$channel" -v width="$width" -v power="$power" '
        FILENAME==ARGV[1] { if ($1 ~ /^phy0-ap[0-9]+$/) expected[$1]=1; next }
        /Interface / { iface=$2 }
        /channel / && ($2==ch && $6==width) { channel_ok[iface]=1 }
        /txpower / && (power=="auto" ? $2>0 : $2==power) { power_ok[iface]=1 }
        END {
            for (iface in expected) {
                count++
                if (!channel_ok[iface] || !power_ok[iface]) exit 1
            }
            exit !count
        }' "$scope/interfaces" -
}
saved() {
    [ "$(uci get wireless.radio0.channel)" = "$channel" ] &&
    [ "$(uci get wireless.radio0.htmode)" = "VHT$width" ] &&
    [ "${power#auto}" = "$(uci -q get wireless.radio0.txpower || :)" ]
}
case "$action" in
    health) saved && live && exec "$attest" --attest-wlans; exit 1 ;;
    apply) ;;
    *) exit 2 ;;
esac
exec 9>>/tmp/unicube-management.lock
flock -x 9
[ -z "$(uci changes wireless)" ]
"$attest" --attest-wlans
if saved && live; then exit 0; fi
iw phy phy0 channels | awk -v ch="$channel" -v width="$width" '
    /MHz \[/ {
        row=$2
        low=width==80 || ch==36 ? 5180 : 5220
        high=width==80 ? 5240 : low+20
        if (row<low || row>high) row=0
    }
    row && tolower($0) ~ /disabled|radar|no ir/ {bad=1}
    row && width==80 && /Channel widths:.*VHT80/ {ok[row]=1}
    row==low && width==40 && /Channel widths:.*HT40\+/ {ok[row]=1}
    row==high && width==40 && /Channel widths:.*HT40-/ {ok[row]=1}
    END {for (f=low;f<=high;f+=20) if (!ok[f]) exit 1; exit bad}'
failure=/tmp/unicube-radio5-failure
request="$channel $width $power"
[ ! -f "$failure" ] || [ "$(cat "$failure")" != "$request" ]
work=$(mktemp -d /tmp/unicube-radio5.XXXXXX)
cp -p "$candidate" "$work/wireless"
restart() {
    wifi down radio0 || return 1
    for n in $(seq 1 25); do
        if ! iw dev | grep -Eq 'Interface phy0-ap[0-9]+$'; then
            wifi up radio0
            return
        fi
        sleep 1
    done
    return 1
}
rollback() {
    uci -q revert wireless || :
    cp -p "$work/wireless" /etc/config/wireless.radio5-next &&
    mv -f /etc/config/wireless.radio5-next /etc/config/wireless &&
    cp -p "$work/wireless" "$candidate" && restart
}
success=0
trap 'if [ "$success" = 0 ]; then
    printf "%s\n" "$request" >"$failure"
    rollback || logger -t unicube "5 GHz rollback failed"
fi; rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
uci set "wireless.radio0.channel=$channel"
uci set "wireless.radio0.htmode=VHT$width"
if [ "$power" = auto ]; then uci -q delete wireless.radio0.txpower || :; else uci set "wireless.radio0.txpower=$power"; fi
restart
for n in $(seq 1 30); do
    if live && "$attest" --attest-wlans; then
        uci commit wireless
        cp -p /etc/config/wireless "$candidate.radio5-next"
        mv -f "$candidate.radio5-next" "$candidate"
        saved && live && "$attest" --attest-wlans || exit 1
        rm -f "$failure"
        success=1
        exit 0
    fi
    sleep 1
done
exit 1
