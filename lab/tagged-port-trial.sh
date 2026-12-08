#!/bin/sh
# Fixed AirCube AC lab trial. The watchdog removes the transient slot.
set -eu
sw() { swconfig dev switch0 "$@"; }
baseline() {
    [ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
    [ "$(sw vlan 1 get ports | xargs)" = '0t 2 3 5' ]
    [ "$(sw vlan 2 get ports | xargs)" = '0t 4' ]
    [ "$(sw port 2 get pvid)" = 1 ]
    [ "$(sw port 5 get pvid)" = 1 ]
}
baseline
[ -z "$(sw vlan 70 get ports | xargs)" ]
sw port 5 get link | grep -q '^port:5 link:down'
mkdir -m 700 /tmp/unicube-tagged-port
(
    trap '' HUP
    sleep 30
    sw vlan 70 set ports ''
    sw vlan 70 set vid 70
    sw set apply
    baseline
    [ -z "$(sw vlan 70 get ports | xargs)" ]
    touch /tmp/unicube-tagged-port/restored
) </dev/null >/tmp/unicube-tagged-port/watchdog.log 2>&1 &
sw vlan 70 set vid 70
sw vlan 70 set ports '0t 5t'
sw set apply
baseline
[ "$(sw vlan 70 get ports | xargs)" = '0t 5t' ]
