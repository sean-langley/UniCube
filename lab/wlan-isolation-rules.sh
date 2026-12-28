#!/bin/sh
# Each input row is a WLAN group ID and one live BSS on its configured bridge.
# The caller supplies the full desired set, including any unaffected WLANs.
set -eu
. /usr/libexec/unicube-lab/wlan-bridge.sh
case "${1:-}:$#" in
    check:1|apply:1) mode=$1 ;;
    restore:2) mode=apply ;;
    *) exit 2 ;;
esac
table=unicube_wlan_isolation
umask 077
work=$(mktemp -d /tmp/unicube-isolation.XXXXXX)
trap 'rm -f "$work/sections" "$work/inventory" "$work/groups" "$work/rules" "$work/live" "$work/expected"; rmdir "$work"' EXIT
trap 'exit 1' HUP INT TERM

if [ "$1" = restore ]; then
    uci -q show wireless | sed -n 's/^wireless\.\([a-zA-Z0-9_]*\)=wifi-iface$/\1/p' >"$work/sections"
    : >"$work/inventory"
    while read -r section; do
        id=$(uci -q get "wireless.$section.unicube_isolation" || :)
        [ -n "$id" ] || continue
        radio=$(uci -q get "wireless.$section.device")
        ssid=$(uci -q get "wireless.$section.ssid")
        iface=$(awk -v phy="phy${radio#radio}-ap" -v ssid="$ssid" '
            index($1,phy)==1 && substr($0,length($1)+2)==ssid {print $1}' "$2")
        case "$iface" in phy[01]-ap[0-9]) ;; *) exit 1 ;; esac
        awk -F= -v iface="$iface" '
            $1=="interface" || $1=="bss" {selected=$2==iface; found+=selected}
            selected && $1=="ap_isolate" {actual=$2}
            END {exit !(found==1 && actual==1)}
        ' "/var/run/hostapd-${iface%-ap*}.conf"
        printf '%s %s\n' "$id" "$iface" >>"$work/inventory"
    done <"$work/sections"
    exec <"$work/inventory"
fi

awk '
    NF != 2 || $1 !~ /^[0-9a-fA-F]+$/ || length($1) > 24 ||
        $2 !~ /^phy[01]-ap[0-9]+$/ || seen[$2]++ {exit 2}
    {print tolower($1), $2}
' >"$work/groups"
while read -r group iface; do
    wlan_bridge_member "$iface" || exit 1
done <"$work/groups"

{
    # Replace the complete table in a single atomic nftables transaction.
    if nft list table bridge "$table" >/dev/null 2>&1; then
        printf 'delete table bridge %s\n' "$table"
    fi
    awk -v table="$table" '
        {group[NR] = "id:" $1; iface[NR] = $2}
        END {
            for (i = 1; i <= NR; i++)
                for (j = 1; j <= NR; j++)
                    if (i != j && group[i] == group[j]) {
                        if (!rules++)
                            printf "table bridge %s {\n chain forward {\n  type filter hook forward priority filter; policy accept;\n", table
                        printf "  iifname \"%s\" oifname \"%s\" counter drop\n", iface[i], iface[j]
                    }
            if (rules)
                print " }\n}"
        }
    ' "$work/groups"
} >"$work/rules"

[ -s "$work/rules" ] || exit 0
if [ "$mode" = check ]; then
    nft --check --file "$work/rules"
else
    nft --file "$work/rules"
    if grep -q '^table bridge ' "$work/rules"; then
        nft --stateless list table bridge "$table" >"$work/live"
        # Normalize indentation only. Verify the hook, policy and every pair.
        sed -n '/^table bridge /,$s/^[[:space:]]*//p' "$work/rules" >"$work/expected"
        sed 's/^[[:space:]]*//' "$work/live" | sed '/^$/d' | cmp -s - "$work/expected"
    else
        ! nft list table bridge "$table" >/dev/null 2>&1
    fi
fi
