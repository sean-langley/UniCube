#!/bin/sh
# The WLAN transaction provides complete interface pairs from its live inventory.
set -eu
. /usr/libexec/unicube-lab/wlan-bridge.sh
[ "$#" -ge 1 ]
action=$1
case "$action" in
    restore) [ "$#" -eq 2 ] ;;
    apply|check) [ "$#" -eq 1 ] ;;
    *) exit 2 ;;
esac
service=unicube-steering-daemon
binary=/usr/libexec/unicube-lab/usteerd
umask 077
work=$(mktemp -d /tmp/unicube-steering.XXXXXX)
trap 'rm -f "$work/nodes" "$work/members" "$work/status"; rmdir "$work"' EXIT
inventory=
if [ "$action" = restore ]; then
    inventory=$2
    : >"$work/members"
    for section in $(uci -q show wireless | sed -n 's/^wireless\.\([a-zA-Z0-9_]*\)=wifi-iface$/\1/p'); do
        [ "$(uci -q get "wireless.$section.unicube_steering" || :)" = 1 ] || continue
        ssid=$(uci -q get "wireless.$section.ssid")
        [ "$(uci -q get "wireless.$section.device")" = radio1 ]
        UNICUBE_STEER_SSID="$ssid" awk '
            substr($0,length($1)+2)==ENVIRON["UNICUBE_STEER_SSID"] {
                if ($1 ~ /^phy1-ap[0-9]+$/) {low=$1; nlow++}
                if ($1 ~ /^phy0-ap[0-9]+$/) {high=$1; nhigh++}
            }
            END {if (nlow!=1 || nhigh!=1) exit 1; print low, high}
        ' "$2" >>"$work/members"
    done
    exec <"$work/members"
    action=apply
fi
members=$(awk '
    NF != 2 || $1 !~ /^phy1-ap[0-9]+$/ || $2 !~ /^phy0-ap[0-9]+$/ ||
        used[$1]++ || used[$2]++ {exit 2}
    {printf "%s%s %s", (NR==1 ? "" : " "), $1, $2}
')
for iface in $members; do
    wlan_bridge_member "$iface"
    ubus -t 4 call "hostapd.$iface" get_status >"$work/status"
    [ "$(jsonfilter -i "$work/status" -e '@.status')" = ENABLED ]
    if [ -n "$inventory" ]; then
        expected_ssid=$(awk -v iface="$iface" '
            $1 == iface {print substr($0,length($1)+2); count++}
            END {if (count != 1) exit 1}
        ' "$inventory")
        [ "$(jsonfilter -i "$work/status" -e '@.ssid')" = "$expected_ssid" ]
    fi
done
[ -z "$members" ] || [ -x "$binary" ]
[ "$action" = apply ] || exit 0
stop_service() {
    if ubus call service list "{\"name\":\"$service\"}" |
        jsonfilter -e "@['$service']" | grep -q .; then
        ubus call service delete "{\"name\":\"$service\"}" >/dev/null || return 1
        for n in 1 2 3 4 5; do
            if ! ubus list | grep -qx usteer; then return 0; fi
            sleep 1
        done
        return 1
    fi
}
if [ -z "$members" ]; then stop_service; exit; fi
ubus call service set "{\"name\":\"$service\",\"instances\":{\"main\":{\"command\":[\"$binary\",\"-s\"],\"env\":{\"UNICUBE_STEER_INTERFACES\":\"$members\"}}}}" >/dev/null
for n in 1 2 3 4 5; do
    if ubus call service list "{\"name\":\"$service\"}" |
        jsonfilter -e "@['$service'].instances.main.running" | grep -qx true &&
        ubus -t 3 call usteer local_info >"$work/nodes"; then
        actual=$(sed -n 's/^[[:space:]]*"hostapd\.\([^"]*\)"[[:space:]]*:[[:space:]]*{.*$/\1/p' "$work/nodes" | sort -u)
        expected=$(printf '%s\n' $members | sort -u)
        [ "$actual" = "$expected" ] && exit 0
    fi
    sleep 1
done
stop_service || logger -t unicube "Could not stop unverified WLAN steering service"
exit 1
