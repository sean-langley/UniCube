#!/bin/sh
set -eu
base=/etc/unicube/management
guard=/usr/libexec/unicube-lab/management-rollback.sh
attest=/usr/libexec/unicube-lab/attest-five-wlans.sh
case "${1:-}" in
    --management-channel44) exec /usr/libexec/unicube-lab/channel44-trial.sh trial ;;
    --health-channel44) /usr/libexec/unicube-lab/channel44-trial.sh health; exec "$attest" --attest-five ;;
    --management-power12) exec /usr/libexec/unicube-lab/power12-trial.sh trial ;;
    --health-power12) exec /usr/libexec/unicube-lab/power12-trial.sh health ;;
    --management-radio40) exec /usr/libexec/unicube-lab/radio40-trial.sh trial ;;
    --health-radio40) exec /usr/libexec/unicube-lab/radio40-trial.sh health ;;
    --attest-five) exec "$attest" "$1" ;;
    --remove-vlan99)
        /usr/libexec/unicube-lab/vlan99-trial.sh remove
        exec "$attest" --attest-five
        ;;
    --management-vlan99|--health-vlan99)
        "$attest" --attest-five
        if [ "$1" = --management-vlan99 ] &&
           [ ! -d /tmp/unicube-vlan99 ] &&
           [ -f /tmp/unicube-vlan99-armed ]; then
            /usr/libexec/unicube-lab/vlan99-trial.sh trial
        fi
        exec /usr/libexec/unicube-lab/vlan99-trial.sh health
        ;;
    --management-static-values)
        [ "$#" = 6 ]
        mode=static
        prefix=$(printf '%s\n' "$3" | awk -F. '{ for (i=1;i<=4;i++) for (v=$i;v>0;v=int(v/2)) n+=v%2; print n }')
        requested_ip="$2/$prefix"
        requested_gateway=$4
        requested_dns="$5 $6"
        ;;
    --management-static) mode=static ;;
    --management-dhcp) mode=dhcp ;;
    *) exit 2 ;;
esac
[ "$(uci -q get network.lan.device)" = br-lan ]
candidate="$base/mgmt-$mode.batch"
if [ "$mode" = static ]; then
    if [ "${1:-}" = --management-static-values ]; then
        candidate=$(mktemp)
        trap 'rm -f "$candidate"' EXIT
        for key in ipaddr netmask gateway dns peerdns defaultroute; do
            printf 'delete network.lan.%s\n' "$key"
        done >"$candidate"
        printf '%s\n' 'set network.lan.proto=static' \
            "set network.lan.ipaddr=$requested_ip" "set network.lan.gateway=$requested_gateway" \
            "add_list network.lan.dns=$5" "add_list network.lan.dns=$6" >>"$candidate"
    else
        requested_ip=$(sed -n 's/^set network.lan.ipaddr=//p' "$candidate")
        requested_gateway=$(sed -n 's/^set network.lan.gateway=//p' "$candidate")
        requested_dns=$(sed -n 's/^add_list network.lan.dns=//p' "$candidate" | xargs)
    fi
fi
if [ "$(uci -q get network.lan.proto)" = "$mode" ] &&
   [ -z "$(uci changes network)" ]; then
    if [ "$mode" = dhcp ]; then
        exec "$attest" --attest-five
    fi
    if [ "$(uci -q get network.lan.ipaddr)" = "$requested_ip" ] &&
       [ "$(uci -q get network.lan.gateway)" = "$requested_gateway" ] &&
       [ "$(uci -q get network.lan.dns)" = "$requested_dns" ]; then
        /usr/libexec/unicube-lab/vlan99-trial.sh remove
        "$attest" --attest-five
        exit
    fi
fi
if [ "$("$guard" status)" = pending ]; then
    "$guard" confirm "$candidate" "${UNICUBE_INFORM_SOURCE:-}"
    exit
fi
"$guard" trial "$candidate"
# Wait for a subsequent authenticated inform before acknowledging UniFi.
exit 1
