#!/bin/sh
# Apply one prevalidated, locally authorized WPA2 BSS. Never reload a radio.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
umask 077
root=$(cd "$(dirname "$0")" && pwd)
iface=uc-test1
config="$root/pilot/second.conf"
deny="$root/pilot/second.deny"
member="/sys/class/net/br-lan/brif/$iface"
device="/sys/class/net/$iface"

[ "$#" = 1 ]
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
if [ "$1" = --remove ]; then
    [ -f "$config" ] && grep -Fxq "interface=$iface" "$config"
    "$root/health" "$iface"
    if [ -e "$device" ]; then
        [ -L "$member" ]
        ubus -t 5 call hostapd config_remove '{"iface":"uc-test1"}' >/dev/null
    fi
    [ ! -e "$device" ]
    rm -f "$config" "$deny"
    exit 0
fi
[ "$1" = --create ]
IFS= read -r ssid
IFS= read -r key
case "$ssid" in ''|*[!a-zA-Z0-9\ -]*) exit 2;; esac
[ "${#ssid}" -le 32 ] && [ "${#key}" -ge 8 ] && [ "${#key}" -le 64 ]
case "$key" in *[![:print:]]*) exit 2;; esac
credential=wpa_passphrase
if [ "${#key}" = 64 ]; then
    case "$key" in *[!0-9a-fA-F]*) exit 2;; esac
    credential=wpa_psk
fi
[ "$ssid" != "$(sed -n 's/^ssid=//p' "$root/pilot/test.conf")" ]
"$root/health" "$iface"
if [ -e "$device" ]; then
    [ -f "$config" ] && [ -L "$member" ] &&
        grep -Fxq "ssid=$ssid" "$config" &&
        [ "$(sed -n "s/^$credential=//p" "$config")" = "$key" ] &&
        [ "$(ubus -t 5 call hostapd.uc-test1 get_status | jsonfilter -e '@.status')" = ENABLED ] &&
        iw dev "$iface" info | grep -Fqx "$(printf '\tssid %s' "$ssid")"
    exit
fi
[ ! -e "$config" ]
mkdir "$root/pilot/add-lock"
attempted=0
committed=0
rollback() {
    if [ "$committed" = 0 ]; then
        if [ "$attempted" = 1 ] && [ -e "$device" ]; then
            ubus -t 5 call hostapd config_remove '{"iface":"uc-test1"}' >/dev/null || true
            if [ -e "$device" ]; then
                echo 'Second BSS rollback needs manual cleanup' >&2
                return 1
            fi
        fi
        rm -f "$config" "$deny"
    fi
    rmdir "$root/pilot/add-lock"
}
trap rollback EXIT
trap 'exit 1' HUP INT TERM
while IFS= read -r address; do
    printf '%s\n' "$address" | grep -Eq '^([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}$'
    printf '%s\n' "$address" >> "$deny"
done
if [ -f "$deny" ]; then
    chgrp network "$deny"
    chmod 640 "$deny"
fi
{
    cat <<'CONF'
interface=uc-test1
driver=nl80211
ctrl_interface=/var/run/hostapd
hw_mode=g
channel=1
bridge=br-lan
auth_algs=1
wpa=2
wpa_key_mgmt=WPA-PSK
rsn_pairwise=CCMP
ap_isolate=1
CONF
    if [ -f "$deny" ]; then
        printf 'macaddr_acl=0\ndeny_mac_file=%s\n' "$deny"
    fi
    printf 'ssid=%s\n%s=%s\n' "$ssid" "$credential" "$key"
} > "$config"
if [ -f "$root/second-bssid" ]; then
    IFS= read -r bssid < "$root/second-bssid"
    printf '%s\n' "$bssid" | grep -Eq '^[0-9a-fA-F][26aAeE](:[0-9a-fA-F]{2}){5}$'
    ! iw dev | grep -Fiq "addr $bssid"
    printf 'bssid=%s\n' "$bssid" >> "$config"
fi
chgrp network "$config"
chmod 640 "$config"
attempted=1
ubus -t 5 call hostapd config_add "{\"iface\":\"phy1\",\"config\":\"$config\"}" >/dev/null
for n in 1 2 3 4 5; do
    if [ -L "$member" ] &&
        [ "$(ubus -t 5 call hostapd.uc-test1 get_status | jsonfilter -e '@.status')" = ENABLED ] &&
        iw dev "$iface" info | grep -Fqx "$(printf '\tssid %s' "$ssid")" &&
        "$root/health" "$iface"; then
        committed=1
        exit 0
    fi
    sleep 1
done
exit 1
