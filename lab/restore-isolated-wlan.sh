#!/bin/sh
# Optional boot worker for the lab. Never reloads a radio or the network.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
bridge=br-uc-test
[ -f /etc/unicube-isolated-wlan/wlan ] || exit 0
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
for attempt in $(seq 1 60); do
    if iw dev phy1-ap0 info 2>/dev/null | grep -q 'channel 1 (2412 MHz)' &&
        ip -4 route show default | grep -q ' dev br-lan'; then
        break
    fi
    sleep 1
done
iw dev phy1-ap0 info | grep -q 'channel 1 (2412 MHz)'
ip -4 route show default | grep -q ' dev br-lan'

if [ ! -e "/sys/class/net/$bridge" ]; then
    ip link add name "$bridge" type bridge || brctl addbr "$bridge"
    if [ -e "/proc/sys/net/ipv6/conf/$bridge/disable_ipv6" ]; then
        printf '1\n' > "/proc/sys/net/ipv6/conf/$bridge/disable_ipv6"
    fi
    ip link set dev "$bridge" up
fi
exec "$(dirname "$0")/isolated-wlan.sh" --restore
