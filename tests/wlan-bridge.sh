#!/bin/sh
set -eu
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
# Substitute the kernel filesystem roots in the fixture only.
sed -e "s|/sys/class/net|$scratch/net|g" -e "s|/proc/net/vlan|$scratch/vlan|g" \
    "$(dirname "$0")/../lab/wlan-bridge.sh" >"$scratch/helper"
. "$scratch/helper"
uci() {
    case "$*" in
        '-q get network.ucv6.device') echo br-ucv6 ;;
        '-q get network.ucv6.proto') echo none ;;
        '-q show wireless') echo "wireless.uc_102_2.ifname='phy1-ap3'" ;;
        '-q get wireless.uc_102_2.network') echo ucv6 ;;
        *) return 1 ;;
    esac
}
swconfig() { printf 'VLAN 9:\n vid: 6\n ports: %s\n' "$ports"; }
mkdir -p "$scratch/net/br-ucv6/bridge" "$scratch/net/br-ucv6/brif" "$scratch/net/br-lan/brif" "$scratch/vlan"
printf 'eth0.6 VID: 6\nDevice: eth0\n' >"$scratch/vlan/eth0.6"
ln -s ../../eth0.6 "$scratch/net/br-ucv6/brif/eth0.6"
ln -s ../../phy1-ap3 "$scratch/net/br-ucv6/brif/phy1-ap3"
ln -s ../../phy1-ap0 "$scratch/net/br-lan/brif/phy1-ap0"
ports='0t 2t'
wlan_bridge_member phy1-ap3
wlan_bridge_member phy1-ap0
for ports in '0t 2' '0t 3t' '0t 2t 5'; do
    if wlan_bridge_member phy1-ap3; then exit 1; fi
done
ports='0t 2t'
mv "$scratch/net/br-ucv6/brif/phy1-ap3" "$scratch/net/br-lan/brif/"
if wlan_bridge_member phy1-ap3; then exit 1; fi
for vid in 0 1 06 4095 '6/'; do
    if wlan_vlan_ready "$vid"; then exit 1; fi
done
echo 'Tagged WLAN bridge fixtures passed'
