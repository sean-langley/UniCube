#!/bin/sh
# Restore the complete pre-cutover wireless configuration after a lease expires.
# The caller must arm this in an independent procd instance before applying.
set -eu
umask 077
state=/etc/unicube/wireless-cutover
config=/etc/config/wireless
service=unicube-wlan-cutover
inventory() {
    iw dev | awk '/Interface/{i=$2} /^[[:space:]]*ssid / && i ~ /^phy[01]-ap/ {print i, substr($0,index($0,"ssid ")+5)}' |
        sort
}
valid_inventory() {
    awk '$1 !~ /^phy[01]-ap[0-9]$/ || length($0) <= length($1)+1 || seen[$1]++ {bad=1}
         END {exit !(NR > 0 && NR <= 8 && !bad)}' "$1"
}
case "${1:-}" in
    --prepare)
        [ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
        [ ! -e "$state" ] && [ -z "$(uci changes wireless)" ]
        mkdir -m 700 "$state"
        cp -p "$config" "$state/wireless"
        sha256sum /etc/config/network /etc/config/dropbear /etc/unicube/session > "$state/protected.sha"
        sha256sum "$state/wireless" > "$state/wireless.sha"
        inventory > "$state/interfaces"
        valid_inventory "$state/interfaces"
        ;;
    --apply)
        [ "$#" -ge 2 ] && [ "$#" -le 3 ] && [ -s "$2" ]
        expected=${3:-$state/interfaces}
        [ -s "$expected" ]
        [ ! -e "$state/confirmed" ] && [ ! -e "$state/restored" ]
        sha256sum -c "$state/wireless.sha" "$state/protected.sha" >/dev/null
        cmp -s "$state/wireless" "$config"
        [ -z "$(uci changes wireless)" ]
        mkdir "$state/candidate"
        cp "$2" "$state/candidate/wireless"
        uci -c "$state/candidate" -q export wireless >/dev/null
        sort "$expected" > "$state/candidate/interfaces"
        valid_inventory "$state/candidate/interfaces"
        configured=$(uci -c "$state/candidate" -q show wireless | awk -F= '$2=="wifi-iface"{n++} END{print n+0}')
        [ "$configured" -eq "$(wc -l < "$state/candidate/interfaces")" ]
        script=$(readlink -f "$0")
        case "$script" in /*[!a-zA-Z0-9_./-]*) exit 2;; /*) ;; *) exit 2;; esac
        ubus call service set "{\"name\":\"$service\",\"instances\":{\"watch\":{\"command\":[\"$script\",\"--watch\"]}}}" >/dev/null
        for n in 1 2 3 4 5; do
            [ ! -d "$state/watch" ] || break
            sleep 1
        done
        [ -d "$state/watch" ]
        cp -p "$state/candidate/wireless" "$config.cutover"
        mv -f "$config.cutover" "$config"
        wifi reload
        ;;
    --confirm)
        [ -d "$state/watch" ] && [ ! -e "$state/restored" ]
        sha256sum -c "$state/protected.sha" >/dev/null
        cmp -s "$state/candidate/wireless" "$config"
        inventory > "$state/observed"
        cmp -s "$state/candidate/interfaces" "$state/observed"
        cp "$state/candidate/interfaces" "$state/interfaces.next"
        mv "$state/interfaces.next" "$state/interfaces"
        : > "$state/confirmed"
        ;;
    --watch)
        [ -s "$state/wireless.sha" ]
        mkdir "$state/watch"
        trap 'rmdir "$state/watch"' EXIT
        for n in $(seq 1 90); do
            [ ! -e "$state/confirmed" ] || exit 0
            sleep 2
        done
        sha256sum -c "$state/wireless.sha" "$state/protected.sha" >/dev/null
        # Test for confirmation again immediately before touching live Wi-Fi.
        [ ! -e "$state/confirmed" ] || exit 0
        cp -p "$state/wireless" "$config.rollback"
        mv -f "$config.rollback" "$config"
        uci revert wireless
        wifi reload
        for n in $(seq 1 30); do
            inventory > "$state/observed"
            if cmp -s "$state/interfaces" "$state/observed"; then
                : > "$state/restored"
                exit 0
            fi
            sleep 2
        done
        exit 1
        ;;
    *) exit 2 ;;
esac
