#!/bin/sh
# Fixed AirCube AC lab trial. The watchdog removes the transient slot.
set -eu
sw() { swconfig dev switch0 "$@"; }
baseline() {
    [ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ] &&
    [ "$(sw vlan 1 get ports | xargs)" = '0t 2 3 5' ] &&
    [ "$(sw vlan 2 get ports | xargs)" = '0t 4' ] &&
    [ "$(sw port 2 get pvid)" = 1 ] &&
    [ "$(sw port 5 get pvid)" = 1 ]
}
state=/tmp/unicube-vlan99
protected=/etc/unicube/wireless-cutover/protected.sha
section=network.unicube_port2_vlan99
members() { sw vlan 99 get ports | xargs; }
saved() {
    [ "$(uci -q get "$section")" = switch_vlan ] &&
    [ "$(uci -q get "$section.device")" = switch0 ] &&
    [ "$(uci -q get "$section.vlan")" = 99 ] &&
    [ "$(uci -q get "$section.vid")" = 99 ] &&
    [ "$(uci -q get "$section.ports")" = '0t 5t' ]
}
save_network() {
    uci commit network
    tmp=$(mktemp "${protected}.XXXXXX")
    { sha256sum /etc/config/network; awk '$2 != "/etc/config/network"' "$protected"; } >"$tmp"
    mv "$tmp" "$protected"
}
health() {
    baseline
    [ "$(members)" = '0t 5t' ] && saved &&
        [ -z "$(uci changes network)" ]
}

controller_radio_matches() {
    [ "$(uci -q get "wireless.radio$1.rssi_reject_assoc_rssi" || printf 0)" = "$2" ] &&
        grep -Fxq "rssi_reject_assoc_rssi=$2" "/var/run/hostapd-phy$1.conf"
}

controller_apply() {
    requested=$1
    [ "$#" = 3 ] || return 1
    marker=/tmp/unicube-controller-port2-vlan99
    flock -x 9
    baseline
    controller_radio_matches 0 "$2"
    controller_radio_matches 1 "$3"
    [ -z "$(uci changes network)" ]
    ! uci -q get "$section" >/dev/null
    [ ! -e "$state/pending" ]
    [ ! -e "$state/confirmed" ]
    before=$(members)
    before_vid=$(sw vlan 99 get vid)
    if [ -f "$marker" ]; then
        [ "$before" = '0t 5t' ] && [ "$before_vid" = 99 ] || return 1
        IFS= read -r original_vid <"$marker"
        case "$original_vid" in ''|*[!0-9]*) return 1 ;; esac
    else
        [ -z "$before" ] || return 1
        original_vid=$before_vid
    fi

    attest=/usr/libexec/unicube-lab/attest-five-wlans.sh
    "$attest" --attest-wlans
    case "$requested:$before" in
        'tagged:0t 5t'|default:) return 0 ;;
    esac

    umask 077
    pending=$(mktemp "$marker.XXXXXX")
    trap '
        rc=$?
        trap - EXIT
        if [ "$rc" != 0 ]; then
            if ! { sw vlan 99 set ports "$before" &&
                   sw vlan 99 set vid "$before_vid" && sw set apply &&
                   baseline && [ "$(members)" = "$before" ]; }; then
                logger -t unicube "Port 2 VLAN 99 switch rollback failed"
            fi
        fi
        rm -f "$pending"
        exit "$rc"
    ' EXIT
    trap 'exit 1' HUP INT TERM

    if [ "$requested" = tagged ]; then
        printf '%s\n' "$original_vid" >"$pending"
        sw vlan 99 set vid 99
        sw vlan 99 set ports '0t 5t'
        sw set apply
        baseline
        [ "$(sw vlan 99 get vid)" = 99 ]
        [ "$(members)" = '0t 5t' ]
        "$attest" --attest-wlans
        mv "$pending" "$marker"
    else
        sw vlan 99 set ports ''
        sw vlan 99 set vid "$original_vid"
        sw set apply
        baseline
        [ "$(sw vlan 99 get vid)" = "$original_vid" ]
        [ -z "$(members)" ]
        "$attest" --attest-wlans
        rm "$marker"
    fi
}

case "${1:-trial}" in
controller-tagged) controller_apply tagged "${2:-}" "${3:-}"; exit ;;
controller-default) controller_apply default "${2:-}" "${3:-}"; exit ;;
health) health; exit ;;
confirm)
    flock -x 9
    [ -n "${SSH_CONNECTION:-}" ] && [ -f "$state/pending" ]
    baseline
    [ "$(members)" = '0t 5t' ] && [ -z "$(uci changes network)" ]
    /usr/libexec/unicube-lab/attest-five-wlans.sh --attest-wlans
    ! uci -q get "$section" >/dev/null
    uci batch <<UCI
set $section=switch_vlan
set $section.device=switch0
set $section.vlan=99
set $section.vid=99
set $section.ports='0t 5t'
UCI
    save_network
    mv "$state/pending" "$state/confirmed"
    health
    exit ;;
remove)
    flock -x 9
    if ! saved; then
        [ -z "$(members)" ]
        exit
    fi
    health
    /usr/libexec/unicube-lab/attest-five-wlans.sh --attest-wlans
    sw vlan 99 set ports ''
    sw set apply
    baseline
    [ -z "$(members)" ]
    uci delete "$section"
    save_network
    exit ;;
trial|trial-client) ;;
*) exit 2 ;;
esac 9>>/tmp/unicube-management.lock


exec 9>>/tmp/unicube-management.lock
flock -x 9
baseline
[ -z "$(uci changes network)" ]
[ -z "$(sw vlan 99 get ports | xargs)" ]
if [ "${1:-trial}" = trial-client ]; then
    [ "$#" -eq 2 ]
    client=$(printf '%s' "$2" | tr 'A-F' 'a-f')
    printf '%s\n' "$client" | grep -Eq '^[0-9a-f][02468ace](:[0-9a-f]{2}){5}$'
    sw port 5 get link | grep -q '^port:5 link:up'
    sw get arl_table | awk -v client="$client" '
        $1=="Port" && $3=="MAC" {
            mac=tolower($4)
            if ($2=="5:" && mac!=client) other++
            if (mac==client) { if ($2=="5:") found++; else other++ }
        }
        END {exit !(found && !other)}
    '
else
    [ "$#" -le 1 ]
    sw port 5 get link | grep -q '^port:5 link:down'
fi
original_vid=$(sw vlan 99 get vid)
mkdir -m 700 "$state"
touch "$state/pending"
rm -f /tmp/unicube-vlan99-armed
(
    trap '' HUP
    sleep 125
    flock -x 9
    [ -f "$state/pending" ] || exit 0
    sw vlan 99 set ports ''
    sw vlan 99 set vid "$original_vid"
    sw set apply
    baseline
    [ -z "$(sw vlan 99 get ports | xargs)" ]
    mv "$state/pending" "$state/restored"
) </dev/null >/tmp/unicube-vlan99/watchdog.log 2>&1 9>>/tmp/unicube-management.lock &
sw vlan 99 set vid 99
sw vlan 99 set ports '0t 5t'
sw set apply
baseline
[ "$(sw vlan 99 get ports | xargs)" = '0t 5t' ]
