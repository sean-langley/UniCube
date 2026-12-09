#!/bin/sh
# Commit a trial after the same configuration arrives over authenticated inform.
set -eu
umask 077
state=/tmp/unicube-management
network=/etc/config/network
protected=/etc/unicube/wireless-cutover/protected.sha
helper=/usr/libexec/unicube-lab/attest-five-wlans.sh

reload_network() {
    ubus call network reload >/dev/null
}

case "${1:-}" in
trial)
    [ "$#" = 2 ] && [ -f "$2" ] && [ "$(uci get network.lan.device)" = br-lan ]
    "$helper" --attest-wlans
    flock -x 9
    [ -z "$(uci changes network)" ]
    if [ -f "$state/rolled-back" ] && cmp -s "$2" "$state/candidate"; then exit 1; fi
    if [ -f "$state/confirmed" ] || [ -f "$state/rolled-back" ]; then
        rm -rf "$state"
    fi
    mkdir -m 700 "$state"
    token=$(cat /proc/sys/kernel/random/uuid)
    printf '%s\n' "$token" >"$state/token"
    cp -p "$network" "$state/network"
    cp -p "$protected" "$state/protected"
    cp -p "$2" "$state/candidate"
    # Keep the working boot configuration on disk until the new address is confirmed.
    (
        trap '' HUP
        sleep 90
        flock -x 9
        [ -f "$state/token" ] && [ "$(cat "$state/token")" = "$token" ] || exit 0
        [ ! -f "$state/confirmed" ] || exit 0
        uci revert network
        reload_network
        touch "$state/rolled-back"
    ) </dev/null >"$state/watchdog.log" 2>&1 9>>/tmp/unicube-management.lock &
    while IFS=' ' read -r verb value; do
        case "$verb" in
            delete) uci -q delete "$value" || true ;;
            set|add_list) uci "$verb" "$value" ;;
            *) exit 2 ;;
        esac
    done <"$state/candidate"
    reload_network
    ;;
confirm)
    [ "$#" = 3 ] && [ -n "$3" ]
    flock -x 9
    [ ! -f "$state/rolled-back" ] && [ ! -f "$state/confirmed" ]
    cmp -s "$2" "$state/candidate"
    mode=$(sed -n 's/^set network.lan.proto=//p' "$state/candidate")
    [ "$(uci get network.lan.proto)" = "$mode" ]
    if [ "$mode" = static ]; then
        expected=$(sed -n 's/^set network.lan.ipaddr=//p' "$state/candidate")
        [ "${expected%/*}" = "$3" ]
    fi
    ubus call network.interface.lan status |
        jsonfilter -e '@["ipv4-address"][*].address' | grep -Fxq "$3"
    "$helper" --attest-wlans
    uci commit network
    { sha256sum "$network"; awk '$2 != "/etc/config/network"' "$state/protected"; } >"$state/protected.next"
    cat "$state/protected.next" >"$protected"
    touch "$state/confirmed"
    ;;
status)
    for result in confirmed rolled-back; do
        if [ -f "$state/$result" ]; then echo "$result"; exit 0; fi
    done
    [ ! -d "$state" ] || echo pending
    ;;
*) exit 2 ;;
esac 9>> /tmp/unicube-management.lock
