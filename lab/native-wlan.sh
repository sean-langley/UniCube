#!/bin/sh
# Runtime management for one AirCube lab BSS on the existing native LAN.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
umask 077
root=$(cd "$(dirname "$0")" && pwd)
config="$root/pilot/test.conf"
lock="$root/pilot/rename"
iface=uc-test0

valid_name() {
    [ "$#" = 1 ] && [ "${#1}" -le 32 ] || return 1
    case "$1" in ''|*[!a-zA-Z0-9\ -]*) return 1 ;; esac
}

attest() {
    local name="$1" secret="$2"
    valid_name "$name" && [ -n "$secret" ] &&
        [ "$name" = "$(sed -n 's/^ssid=//p' "$config")" ] &&
        [ "$secret" = "$(sed -n 's/^wpa_passphrase=//p; s/^wpa_psk=//p' "$config")" ] &&
        [ "$name" = "$(iw dev "$iface" info | sed -n 's/^[[:space:]]*ssid //p')" ] &&
        "$root/health"
}

stop_bss() {
    [ -e "/sys/class/net/$iface" ] || return 0
    ubus -t 4 call hostapd config_remove '{"iface":"uc-test0"}' >/dev/null || return 1
    for n in 1 2 3 4; do
        [ -e "/sys/class/net/$iface" ] || return 0
        sleep 1
    done
    [ ! -e "/sys/class/net/$iface" ]
}

start_bss() {
    ubus -t 4 call hostapd config_add "{\"iface\":\"phy1\",\"config\":\"$config\"}" >/dev/null || return 1
    for n in 1 2 3 4; do
        [ -L "/sys/class/net/br-lan/brif/$iface" ] && return 0
        sleep 1
    done
    return 1
}

[ "$#" = 1 ] || exit 2
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
[ -f "$config" ] && [ -x "$root/health" ]
case "$1" in
    --attest)
        [ ! -d "$lock" ]
        IFS= read -r name
        IFS= read -r key
        attest "$name" "$key"
        ;;
    --rename)
        IFS= read -r old
        IFS= read -r new
        IFS= read -r key
        [ "$old" != "$new" ] && valid_name "$new"
        mkdir "$lock"
        touched=0
        finish() {
            if [ "$touched" = 1 ]; then
                if stop_bss && mv -f "$lock/original" "$config" && start_bss && attest "$old" "$key"; then
                    echo 'Restored the previous native pilot SSID' >&2
                else
                    echo 'Native pilot rollback requires watchdog cleanup' >&2
                fi
            fi
            rm -f "$lock/original" "$lock/new"
            rmdir "$lock"
        }
        trap finish EXIT
        trap 'exit 1' HUP INT TERM
        attest "$old" "$key"
        cp -p "$config" "$lock/original"
        awk -v ssid="$new" '
            /^ssid=/ { print "ssid=" ssid; count++; next }
            { print }
            END { exit count != 1 }
        ' "$config" > "$lock/new"
        chgrp network "$lock/new"
        chmod 640 "$lock/new"
        touched=1
        stop_bss
        mv -f "$lock/new" "$config"
        start_bss
        attest "$new" "$key"
        touched=0
        ;;
    *) exit 2 ;;
esac
