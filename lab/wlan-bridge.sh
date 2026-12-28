#!/bin/sh
# Source this from WLAN preflight and live attestation. VLAN networks are
# provisioned separately; a wireless transaction never rewrites the uplink.
wlan_vlan_ready() (
    vid=$1
    case "$vid" in ''|0*|*[!0-9]*) return 1 ;; esac
    [ "${#vid}" -le 4 ] && [ "$vid" -ge 2 ] && [ "$vid" -le 4094 ] || return 1
    bridge="br-ucv$vid"
    [ "$(uci -q get "network.ucv$vid.device")" = "$bridge" ] &&
        [ "$(uci -q get "network.ucv$vid.proto")" = none ] &&
        [ -d "/sys/class/net/$bridge/bridge" ] &&
        [ -L "/sys/class/net/$bridge/brif/eth0.$vid" ] || return 1
    awk -v vid="$vid" '$1=="eth0."vid {for(i=1;i<NF;i++) if($i=="VID:" && $(i+1)==vid) tag=1}
        $1=="Device:" && $2=="eth0" {parent=1} END {exit !(tag && parent)}' "/proc/net/vlan/eth0.$vid" || return 1
    for member in "/sys/class/net/$bridge/brif/"*; do
        case "${member##*/}" in "eth0.$vid"|phy[01]-ap[0-7]) ;; *) return 1 ;; esac
    done
    swconfig dev switch0 show | awk -v vid="$vid" '
        /^VLAN [0-9]+:/ { selected=0 }
        $1=="vid:" { selected=($2==vid) }
        selected && $1=="ports:" && NF>1 {
            active++; if (NF==3 && $2=="0t" && $3=="2t") correct++
        }
        END { exit !(active==1 && correct==1) }'
)

wlan_bridge_member() (
    iface=$1
    case "$iface" in phy[01]-ap[0-7]) ;; *) return 1 ;; esac
    bridge=br-lan
    sections=$(uci -q show wireless | sed -n "s/^wireless\.\([a-zA-Z0-9_]*\)\.ifname='$iface'$/\1/p")
    if [ -n "$sections" ]; then
        case "$sections" in *[!a-zA-Z0-9_]*) return 1 ;; esac
        net=$(uci -q get "wireless.$sections.network") || return 1
        case "$net" in
            lan) ;;
            ucv*) wlan_vlan_ready "${net#ucv}" || return 1; bridge="br-$net" ;;
            *) return 1 ;;
        esac
    fi
    [ -L "/sys/class/net/$bridge/brif/$iface" ]
)

# Reconcile controller BROUTING exclusions before netifd enables the BSS.
# The native 802.1Q uplink has already removed its outer tag at this hook.
wlan_vlan_guards() (
    table=unicube_wlan_vlans
    script=$(mktemp)
    trap 'rm -f "$script"' EXIT
    if nft list table bridge "$table" >/dev/null 2>&1; then
        echo "delete table bridge $table" >"$script"
    fi
    sections=$(uci -q show wireless | sed -n "s/^wireless\.\([a-zA-Z0-9_]*\)\.network='ucv[0-9]*'$/\1/p")
    if [ -n "$sections" ]; then
        echo "table bridge $table {" >>"$script"
        echo 'chain ingress { type filter hook prerouting priority -300; policy accept;' >>"$script"
        vids=''
        for section in $sections; do
            net=$(uci -q get "wireless.$section.network") || return 1
            vid=${net#ucv}
            case "$vid" in ''|0*|*[!0-9]*) return 1 ;; esac
            [ "${#vid}" -le 4 ] && [ "$vid" -ge 2 ] && [ "$vid" -le 4094 ] || return 1
            iface=$(uci -q get "wireless.$section.ifname") || return 1
            case "$iface" in phy[01]-ap[0-7]) ;; *) return 1 ;; esac
            printf 'iifname "%s" ether type vlan drop\n' "$iface" >>"$script"
            case " $vids " in
                *" $vid "*) ;;
                *) printf 'ether type vlan vlan id %s drop\n' "$vid" >>"$script"; vids="$vids $vid" ;;
            esac
        done
        printf '}\n}\n' >>"$script"
    fi
    [ ! -s "$script" ] || nft -f "$script"
)
