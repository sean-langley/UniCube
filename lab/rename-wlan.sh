#!/bin/sh
# Apply or reverse one verified runtime rename on the isolated AirCube WLAN.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH

helper=$(dirname "$0")/isolated-wlan.sh
dir=/tmp/unicube-pilot-wlan
iface=uc-test0
bridge=br-uc-test
IFS= read -r old
IFS= read -r new
IFS= read -r key
[ "$old" != "$new" ]
for ssid in "$old" "$new"; do
    [ "${#ssid}" -le 32 ]
    case "$ssid" in ''|*[!a-zA-Z0-9\ -]*) exit 1;; esac
done

[ -f "$dir/ready" ] && [ -f "$dir/lease-active" ] &&
    [ ! -e "$dir/durable-active" ] && [ ! -e "$dir/stop" ] || exit 1
[ "$old" = "$(iw dev "$iface" info | sed -n 's/^[[:space:]]*ssid //p')" ]
[ "$old" = "$(sed -n 's/^ssid=//p' "$dir/test.conf")" ]
[ "$key" = "$(sed -n 's/^wpa_passphrase=//p; s/^wpa_psk=//p' "$dir/test.conf")" ]
[ "$(ls -A "/sys/class/net/$bridge/brif")" = "$iface" ]
[ "$(ubus call "hostapd.$iface" get_status | jsonfilter -e '@.status')" = ENABLED ]
[ "$(cat "$dir/route")" = "$(ip -4 route show default)" ]

reset_runtime() {
    if [ -d "$dir" ]; then
        "$helper" --stop || return 1
        for i in 1 2 3 4 5 6; do
            [ -d "$dir" ] || break
            sleep 1
        done
    fi
    [ ! -d "$dir" ] && [ ! -e "/sys/class/net/$iface" ]
}

reset_runtime
if printf '%s\n%s\n' "$new" "$key" | "$helper"; then
    exit 0
fi

# Restore the previously verified profile after a failed replacement.
if reset_runtime && printf '%s\n%s\n' "$old" "$key" | "$helper"; then
    echo "Previous isolated WLAN restored after the rename failed" >&2
fi
exit 1
