#!/bin/sh
set -eu
base=/etc/unicube/management
guard=/usr/libexec/unicube-lab/management-rollback.sh
attest=/usr/libexec/unicube-lab/attest-five-wlans.sh
case "${1:-}" in
    --management-wlan-options|--health-wlan-options|--restore-wlan-options)
        root=/tmp/unicube-options-pilot
        [ -f /etc/unicube/native-pilot/options-input ]
        exec 9>>/tmp/unicube-management.lock
        flock -x 9
        "$attest" --attest-wlans
        restore_acl=
        replay_beacon=
        if [ "$1" = --restore-wlan-options ]; then
            [ ! -e /sys/class/net/uc-test1 ] || exit 1
            snapshot=/etc/unicube/wlan-edit-config
            IFS= read -r ssid </etc/unicube/native-pilot/options-input
            [ -n "$ssid" ]
            row=$(UC_PILOT_SSID="$ssid" awk '
                /^aaa\.[0-9]+\.ssid=/ && substr($0,index($0,"=")+1)==ENVIRON["UC_PILOT_SSID"] {
                    sub(/\.ssid=.*/, ""); print
                }' "$snapshot")
            case "$row" in aaa.[1-9]) ;; *) exit 1 ;; esac
            grep -Fxq "$row.hide_ssid=true" "$snapshot"
            pmf=$(sed -n "s/^$row\.pmf\.mode=//p" "$snapshot")
            akm=$(sed -n "s/^$row\.wpa\.key\.1\.mgmt=//p" "$snapshot")
            case "$akm:$pmf" in
                WPA-PSK:[012]) mode=psk ;;
                SAE:1) mode=mixed ;;
                SAE:2) mode=sae ;;
                *) exit 1 ;;
            esac
            device=$(sed -n "s/^$row\.devname=//p" "$snapshot")
            case "$device" in ath[0-9]) ;; *) exit 1 ;; esac
            acl=$(sed -n "s/^\(macacl\.[0-9]*\)\.devname=$device$/\1/p" "$snapshot")
            case "$acl" in macacl.[1-8]) ;; *) exit 1 ;; esac
            grep -Fxq "$acl.acl.policy=deny" "$snapshot"
            grep -Fxq "$acl.acl.status=enabled" "$snapshot"
            replay_beacon=$(awk -F= -v ssid="$ssid" -v device="$device" '
                $1 ~ /^wireless\.[0-9]+\.(ssid|parent|devname|beacon_rate)$/ {
                    split($1, key, "."); row=key[2]
                    if (key[3]=="ssid") names[row]=$2
                    if (key[3]=="parent") bands[row]=$2
                    if (key[3]=="devname") devices[row]=$2
                    if (key[3]=="beacon_rate") {rates[row]=$2; seen[row]++}
                }
                END {
                    for (row in names)
                        if (names[row]==ssid && bands[row]=="wifi0" && devices[row]==device) {
                            matched++
                            if (seen[row]>1) exit 1
                            rate=rates[row]
                        }
                    if (matched!=1) exit 1
                    if (rate=="6000" || rate=="12000") print rate/100
                    else if (rate!="" && rate!="1000") exit 1
                }
            ' "$snapshot")
            restore_acl=$acl
            set -- --management-wlan-options 1 2 1 "$pmf" "$mode"
        fi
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
            case "$5:$security" in 1:auto) security=mixed ;; 2:auto) security=sae ;; 0:auto) security=psk ;; esac
            set -- --check "$2" "$3" "$4" "$5" "$min_rssi"
        else
            set -- --create "$2" "$3" "$4" "$5" "$min_rssi"
        fi
        input=/etc/unicube/native-pilot/options-input
        if [ -n "$restore_acl" ]; then
            [ "$(sed -n '1p' "$input")" = "$ssid" ]
            { sed -n '1,2p' "$input"; sed -n "s/^$restore_acl\.acl\.[0-9][0-9]*\.mac=//p" "$snapshot"; } |
                UNICUBE_PILOT_BEACON_RATE="$replay_beacon" "$root/native-add-wlan.sh" "$@" "$security"
            if [ -f /etc/unicube/client-locks ]; then
                while read -r iface action mac extra; do
                    [ "$iface" = uc-test1 ] || continue
                    [ -z "$extra" ]
                    UNICUBE_LOCK_HELD=1 /usr/libexec/unicube-lab/lock-ap-live.sh "$iface" "$action" "$mac"
                done </etc/unicube/client-locks
            fi
            exit
        fi
        if [ -n "$requested_ssid" ]; then
            { printf '%s\n' "$requested_ssid"; sed -n '2p' "$input"; } |
                "$root/native-add-wlan.sh" "$@" "$security"
            exit
        fi
        exec "$root/native-add-wlan.sh" "$@" "$security" <"$input"
        ;;
    --management-radio5|--health-radio5)
        mode=apply
        [ "$1" != --health-radio5 ] || mode=health
        rssi=${7:-}
        case "$rssi" in
            *:*) low=${rssi#*:}; high=${rssi%%:*} ;;
            *) low=; high=$rssi ;;
        esac
        exec /usr/libexec/unicube-lab/radio5-apply.sh "$mode" "$2" "$3" "$4" "$5" "${6:-}" "$high" "$low"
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
    --management-port-profiles)
        [ "$#" = 7 ]
        for pair in "0:$2" "1:$3"; do
            radio=${pair%:*}; rssi=${pair#*:}
            [ "$(uci -q get "wireless.radio$radio.rssi_reject_assoc_rssi" || printf 0)" = "$rssi" ]
            grep -Fxq "rssi_reject_assoc_rssi=$rssi" "/var/run/hostapd-phy$radio.conf"
        done
        exec /usr/libexec/unicube-lab/port-profiles.sh apply "$7" ;;
    --health-port-profiles)
        /usr/libexec/unicube-lab/port-profiles.sh health
        exec "$attest" --attest-wlans ;;
    --management-port2-tagged|--management-port2-default)
        [ "$#" = 2 ]
        case "$2" in *:*:*) ;; *) exit 2 ;; esac
        radios=${2%:*}
        exec /usr/libexec/unicube-lab/vlan99-trial.sh "controller-${1#--management-port2-}" "${radios%:*}" "${radios#*:}" "${2##*:}" ;;
    --remove-vlan99)
        /usr/libexec/unicube-lab/vlan99-trial.sh remove
        exec "$attest" --attest-wlans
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
        exec "$attest" --attest-wlans
    fi
fi
if [ "$("$guard" status)" = pending ]; then
    "$guard" confirm "$candidate" "${UNICUBE_INFORM_SOURCE:-}"
    exit
fi
"$guard" trial "$candidate"
# Wait for a subsequent authenticated inform before acknowledging UniFi.
exit 1
