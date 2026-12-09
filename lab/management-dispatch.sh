#!/bin/sh
set -eu
base=/etc/unicube/management
guard=/usr/libexec/unicube-lab/management-rollback.sh
attest=/usr/libexec/unicube-lab/attest-five-wlans.sh
case "${1:-}" in
    --management-wlan-options|--health-wlan-options)
        root=/tmp/unicube-options-pilot
        [ -f /etc/unicube/native-pilot/options-input ]
        exec 9>>/tmp/unicube-management.lock
        flock -x 9
        "$attest" --attest-wlans
        if [ ! -x "$root/native-add-wlan.sh" ] && [ "$1" = --management-wlan-options ]; then
            mkdir -p -m 710 "$root"
            mkdir -p -m 750 "$root/pilot"
            chgrp network "$root" "$root/pilot"
            cp /usr/libexec/unicube-lab/native-add-wlan.sh "$root/native-add-wlan.sh"
            chmod 700 "$root/native-add-wlan.sh"
            printf '%s\n' '#!/bin/sh' 'exec /usr/libexec/unicube-lab/attest-five-wlans.sh --attest-wlans' >"$root/health"
            chmod 700 "$root/health"
        fi
        requested_ssid=${7:-}
        security=${6:-psk}
        min_rssi=$(cat /etc/unicube/native-pilot/options-min-rssi 2>/dev/null || printf 0)
        if [ "$1" = --health-wlan-options ]; then
            set -- --check "$2" "$3" "$4" "$5" "$min_rssi"
        else
            set -- --create "$2" "$3" "$4" "$5" "$min_rssi"
        fi
        input=/etc/unicube/native-pilot/options-input
        if [ -n "$requested_ssid" ]; then
            { printf '%s\n' "$requested_ssid"; sed -n '2p' "$input"; } |
                "$root/native-add-wlan.sh" "$@" "$security"
            exit
        fi
        exec "$root/native-add-wlan.sh" "$@" <"$input"
        ;;
    --management-radio5|--health-radio5)
        mode=apply
        [ "$1" != --health-radio5 ] || mode=health
        exec /usr/libexec/unicube-lab/radio5-apply.sh "$mode" "$2" "$3" "$4" "$5" "${6:-}"
        ;;
    --management-channel1) exec /usr/libexec/unicube-lab/channel6-trial.sh trial 1 ;;
    --management-channel11) exec /usr/libexec/unicube-lab/channel6-trial.sh trial 11 ;;
    --health-channel1) exec /usr/libexec/unicube-lab/channel6-trial.sh health 1 ;;
    --health-channel11) exec /usr/libexec/unicube-lab/channel6-trial.sh health 11 ;;
    --management-channel6) exec /usr/libexec/unicube-lab/channel6-trial.sh trial 6 ;;
    --management-channel-auto) exec /usr/libexec/unicube-lab/channel6-trial.sh trial auto ;;
    --health-channel-auto) exec /usr/libexec/unicube-lab/channel6-trial.sh health auto ;;
    --health-channel6) exec /usr/libexec/unicube-lab/channel6-trial.sh health 6 ;;
    --management-channel44) exec /usr/libexec/unicube-lab/channel44-trial.sh trial ;;
    --health-channel44) /usr/libexec/unicube-lab/channel44-trial.sh health; exec "$attest" --attest-wlans ;;
    --management-power12) exec /usr/libexec/unicube-lab/power12-trial.sh trial ;;
    --health-power12) exec /usr/libexec/unicube-lab/power12-trial.sh health ;;
    --management-radio40) exec /usr/libexec/unicube-lab/radio40-trial.sh trial ;;
    --health-radio40) exec /usr/libexec/unicube-lab/radio40-trial.sh health ;;
    --attest-five|--attest-lock-wlans|--attest-wlans) exec "$attest" "$1" ;;
    --remove-vlan99)
        /usr/libexec/unicube-lab/vlan99-trial.sh remove
        exec "$attest" --attest-wlans
        ;;
    --management-vlan99|--health-vlan99)
        "$attest" --attest-wlans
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
        exec "$attest" --attest-wlans
    fi
    if [ "$(uci -q get network.lan.ipaddr)" = "$requested_ip" ] &&
       [ "$(uci -q get network.lan.gateway)" = "$requested_gateway" ] &&
       [ "$(uci -q get network.lan.dns)" = "$requested_dns" ]; then
        /usr/libexec/unicube-lab/vlan99-trial.sh remove
        "$attest" --attest-wlans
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
