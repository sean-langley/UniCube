#!/bin/sh
# Fixed AirCube AC lab trial. The watchdog removes the transient slot.
set -eu
sw() { swconfig dev switch0 "$@"; }
baseline() {
    [ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
    [ "$(sw vlan 1 get ports | xargs)" = '0t 2 3 5' ]
    [ "$(sw vlan 2 get ports | xargs)" = '0t 4' ]
    [ "$(sw port 2 get pvid)" = 1 ]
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

case "${1:-trial}" in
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
trial) ;;
*) exit 2 ;;
esac 9>>/tmp/unicube-management.lock


exec 9>>/tmp/unicube-management.lock
flock -x 9
baseline
[ -z "$(uci changes network)" ]
[ -z "$(sw vlan 99 get ports | xargs)" ]
sw port 5 get link | grep -q '^port:5 link:down'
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
