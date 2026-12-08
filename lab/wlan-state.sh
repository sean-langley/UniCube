#!/bin/sh
# Private state for the opt-in isolated WLAN on an AirCube.
set -eu
umask 077

[ "$#" -eq 2 ] || exit 2
state_dir=$2
state=$state_dir/wlan
valid() {
    [ "${#ssid}" -le 32 ] && [ "${#key}" -ge 8 ] && [ "${#key}" -le 64 ] || return 1
    case "$ssid" in ''|*[!a-zA-Z0-9\ -]*) return 1;; esac
    case "$key" in *[![:print:]]*) return 1;; esac
    if [ "${#key}" -eq 64 ]; then
        case "$key" in *[!0-9a-fA-F]*) return 1;; esac
    fi
}

read_record() {
    IFS= read -r ssid && IFS= read -r key || return 1
    extra=
    if IFS= read -r extra || [ -n "$extra" ]; then
        return 1
    fi
    valid
}

case "$1" in
    save)
        read_record
        [ ! -L "$state_dir" ] && [ ! -L "$state" ] || exit 1
        [ ! -e "$state" ] || [ -f "$state" ]
        mkdir -p "$state_dir"
        chmod 700 "$state_dir"
        tmp=$(mktemp "$state_dir/.wlan.XXXXXXXX")
        trap 'rm -f "$tmp"' EXIT
        printf '%s\n%s\n' "$ssid" "$key" > "$tmp"
        chmod 600 "$tmp"
        mv -f "$tmp" "$state"
        sync
        ;;
    load)
        [ ! -L "$state_dir" ] && [ -f "$state" ] && [ ! -L "$state" ] || exit 1
        read_record < "$state"
        printf '%s\n%s\n' "$ssid" "$key"
        ;;
    *) exit 2 ;;
esac
