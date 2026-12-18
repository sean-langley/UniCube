#!/bin/sh
set -eu
[ "$#" -ge 5 ] && [ "$#" -le 9 ]
action=$1 channel=$2 channel24=${6:-} rssi=${7:-} rssi24=${8:-} port_profile=${9:-}
for threshold in "$rssi" "$rssi24"; do
    case "$threshold" in ''|0|-[3-9][0-9]) ;; *) exit 2 ;; esac
    [ -z "$threshold" ] || [ "$threshold" -ge -94 ]
done
case "$channel24" in ''|auto|1|6|11) ;; *) exit 2 ;; esac
if [ -n "$channel24" ]; then
    [ "$(uci get wireless.radio1.band)" = 2g ]
    [ "$(uci get wireless.radio1.htmode)" = HT20 ]
fi
case "$3" in 11naht40) width=40 ;; 11naht80) width=80 ;; *) exit 2 ;; esac
case "$channel" in 36|44) ;; *) exit 2 ;; esac
case "$4 $5" in 'auto 0') power=auto ;; 'custom 12') power=12 ;; *) exit 2 ;; esac
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
[ "$(uci get wireless.radio0.band)" = 5g ]
scope=/etc/unicube/wireless-cutover
candidate=$scope/candidate/wireless
attest=/usr/libexec/unicube-lab/attest-five-wlans.sh
live_rssi() {
    radio=$1
    threshold=$2
    [ -z "$threshold" ] && return 0
    awk -v threshold="$threshold" '
        /^bss=/ { exit }
        /^interface=/ { interface=1 }
        /^rssi_reject_assoc_rssi=/ {
            seen++
            if ($0 != "rssi_reject_assoc_rssi=" threshold) invalid=1
        }
        END { exit (!interface || invalid || seen > 1 || (!seen && threshold != "0")) }
    ' "/var/run/hostapd-phy$radio.conf"
}
live5() {
    live_rssi 0 "$rssi" || return 1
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
saved5() {
    [ "$(uci get wireless.radio0.channel)" = "$channel" ] &&
    [ "$(uci get wireless.radio0.htmode)" = "VHT$width" ] &&
    [ "${power#auto}" = "$(uci -q get wireless.radio0.txpower || :)" ] &&
    { [ -z "$rssi" ] || [ "$(uci -q get wireless.radio0.rssi_reject_assoc_rssi || printf 0)" = "$rssi" ]; }
}
live24() {
    live_rssi 1 "$rssi24" || return 1
    [ -z "$channel24" ] && return 0
    iw dev | awk -v ch="$channel24" '
        FILENAME==ARGV[1] { if ($1 ~ /^phy1-ap[0-9]+$/) expected[$1]=1; next }
        /Interface / { iface=$2 }
        /channel / && $6==20 && (ch=="auto" || $2==ch) { ok[iface]=1 }
        END {
            for (iface in expected) { count++; if (!ok[iface]) exit 1 }
            exit !count
        }' "$scope/interfaces" -
}
saved24() {
    { [ -z "$channel24" ] || [ "$(uci get wireless.radio1.channel)" = "$channel24" ]; } &&
    { [ -z "$rssi24" ] || [ "$(uci -q get wireless.radio1.rssi_reject_assoc_rssi || printf 0)" = "$rssi24" ]; }
}
live() { live5 && live24; }
saved() { saved5 && saved24; }
wait_live() {
    for n in $(seq 1 30); do
        if "$@"; then return 0; fi
        sleep 1
    done
    return 1
}
case "$action" in
    health) saved && live && exec "$attest" --attest-wlans; exit 1 ;;
    apply) ;;
    *) exit 2 ;;
esac
if [ "${UNICUBE_RADIO_LOCK_HELD:-0}" != 1 ]; then
    exec 9>>/tmp/unicube-management.lock
    flock -x 9
fi
snapshot=/etc/unicube/wlan-edit-config
staged_snapshot=${UNICUBE_RADIO_SNAPSHOT:-}
if [ -n "$staged_snapshot" ]; then
    case "$staged_snapshot" in "$snapshot".??????) ;; *) exit 1 ;; esac
    [ -f "$staged_snapshot" ] && [ ! -L "$staged_snapshot" ] &&
        [ ! -L "$snapshot" ] && { [ ! -e "$snapshot" ] || [ -f "$snapshot" ]; }
fi
commit_snapshot() {
    [ -z "$staged_snapshot" ] || mv -f "$staged_snapshot" "$snapshot"
}
[ -z "$(uci changes wireless)" ]
"$attest" --attest-wlans
if saved && live; then
    if [ -n "$port_profile" ]; then
        UNICUBE_PORT_LOCK_HELD=1 /usr/libexec/unicube-lab/port-profiles.sh apply "$port_profile"
    else
        commit_snapshot
    fi
    exit 0
fi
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
if [ -n "$channel24" ] && [ "$channel24" != auto ]; then
    iw phy phy1 channels | awk -v freq="$((2407 + 5 * channel24))" '
        /MHz \[/ {row=($2==freq)}
        row && tolower($0) ~ /disabled|radar|no ir/ {bad=1}
        row && /Channel widths:.*20MHz/ {ok=1}
        END {exit !(ok && !bad)}'
fi
failure=/tmp/unicube-radio5-failure
request="$channel $width $power${channel24:+ $channel24}${rssi:+ rssi=$rssi}${rssi24:+ rssi24=$rssi24}"
[ ! -f "$failure" ] || [ "$(cat "$failure")" != "$request" ]
work=$(mktemp -d /tmp/unicube-radio5.XXXXXX)
cp -p "$candidate" "$work/wireless"
restart() {
    radio=$1
    wifi down "radio$radio" || return 1
    for n in $(seq 1 25); do
        if ! iw dev | grep -Eq "Interface phy$radio-ap[0-9]+\$"; then
            wifi up "radio$radio"
            return
        fi
        sleep 1
    done
    return 1
}
radio_ready() {
    ubus -t 2 call "hostapd.phy$1-ap0" get_status 2>/dev/null |
        jsonfilter -e '@.status' 2>/dev/null | grep -qx ENABLED
}
replay_radio_locks() {
    ledger=/etc/unicube/client-locks
    [ -e "$ledger" ] || return 0
    [ -f "$ledger" ] && [ ! -L "$ledger" ] || return 1
    while read -r iface action mac extra; do
        [ -z "$extra" ] || return 1
        case "$iface:$action" in
            phy[01]-ap[0-9]:add|phy[01]-ap[0-9]:remove|uc-test1:add|uc-test1:remove) ;;
            *) return 1 ;;
        esac
        case "$iface" in
            "phy$1-ap"*)
                UNICUBE_LOCK_HELD=1 /usr/libexec/unicube-lab/lock-ap-live.sh "$iface" "$action" "$mac" || return 1
                ;;
        esac
    done <"$ledger"
}
pilot=/tmp/unicube-options-pilot/pilot/second.conf
pilot_active=0
if [ -L /sys/class/net/br-lan/brif/uc-test1 ]; then
    [ -f "$pilot" ] && grep -Fxq interface=uc-test1 "$pilot"
    pilot_active=1
fi
restore_pilot() {
    [ "$pilot_active" = 1 ] || return 0
    if [ ! -e /sys/class/net/uc-test1 ]; then
        ubus -t 5 call hostapd config_add "{\"iface\":\"phy1\",\"config\":\"$pilot\"}" >/dev/null || return 1
    fi
    [ -L /sys/class/net/br-lan/brif/uc-test1 ] &&
        ubus -t 5 call hostapd.uc-test1 get_status |
        jsonfilter -e '@.status' | grep -qx ENABLED
}
rollback() {
    uci -q revert wireless || :
    cp -p "$work/wireless" /etc/config/wireless.radio5-next &&
    mv -f /etc/config/wireless.radio5-next /etc/config/wireless &&
    cp -p "$work/wireless" "$candidate" || return 1
    restored=0
    if [ "$changed5" = 1 ]; then
        restart 0 && wait_live radio_ready 0 && wait_live replay_radio_locks 0 || restored=1
    fi
    if [ "$changed24" = 1 ]; then
        restart 1 && wait_live radio_ready 1 && wait_live replay_radio_locks 1 || restored=1
    fi
    wait_live "$attest" --attest-wlans && restore_pilot && [ "$restored" = 0 ]
}
changed5=0
changed24=0
success=0
persistence_failed=0
trap 'if [ "$success" = 0 ]; then
    if [ "$persistence_failed" = 0 ]; then printf "%s\n" "$request" >"$failure"; fi
    rollback || logger -t unicube "5 GHz rollback failed"
fi; rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
if ! { saved5 && live5; }; then
    uci set "wireless.radio0.channel=$channel"
    uci set "wireless.radio0.htmode=VHT$width"
    if [ "$power" = auto ]; then uci -q delete wireless.radio0.txpower || :; else uci set "wireless.radio0.txpower=$power"; fi
    if [ -n "$rssi" ]; then
        if [ "$rssi" = 0 ]; then
            uci -q delete wireless.radio0.rssi_reject_assoc_rssi || :
        else
            uci set "wireless.radio0.rssi_reject_assoc_rssi=$rssi"
        fi
    fi
    changed5=1
    restart 0
    wait_live live5
    wait_live radio_ready 0
    wait_live replay_radio_locks 0
fi
if ! { saved24 && live24; }; then
    if [ -n "$channel24" ]; then uci set "wireless.radio1.channel=$channel24"; fi
    if [ "$rssi24" = 0 ]; then
        uci -q delete wireless.radio1.rssi_reject_assoc_rssi || :
    elif [ -n "$rssi24" ]; then
        uci set "wireless.radio1.rssi_reject_assoc_rssi=$rssi24"
    fi
    changed24=1
    restart 1
    wait_live live24
    wait_live radio_ready 1
    wait_live replay_radio_locks 1
    wait_live restore_pilot
fi
for n in $(seq 1 30); do
    if live && "$attest" --attest-wlans; then
        uci commit wireless
        cp -p /etc/config/wireless "$candidate.radio5-next"
        mv -f "$candidate.radio5-next" "$candidate"
        saved && live && "$attest" --attest-wlans || exit 1
        rm -f "$failure"
        if [ -n "$port_profile" ]; then
            if ! UNICUBE_PORT_LOCK_HELD=1 /usr/libexec/unicube-lab/port-profiles.sh apply "$port_profile"; then
                persistence_failed=1
                exit 1
            fi
        elif ! commit_snapshot; then
            # A persistence failure is retryable with the same radio settings.
            persistence_failed=1
            exit 1
        fi
        success=1
        exit 0
    fi
    sleep 1
done
exit 1
