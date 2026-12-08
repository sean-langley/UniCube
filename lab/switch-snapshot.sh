#!/bin/sh
# Read-only AR8327 snapshot. MAC addresses are suppressed unless a target is given.
set -eu
PATH=/sbin:/usr/sbin:/bin:/usr/bin
export PATH
[ "$#" -le 1 ] || exit 2
target=${1:-}
case "$target" in
    '') ;;
    *) printf '%s\n' "$target" | grep -Eiq '^([0-9a-f]{2}:){5}[0-9a-f]{2}$' || exit 2 ;;
esac
for port in 0 2 3 4 5; do
    swconfig dev switch0 port "$port" get link
done
swconfig dev switch0 get arl_table | awk -v target="$target" '
    /^Port [0-9]+: MAC / {
        port = $2
        sub(/:$/, "", port)
        learned[port]++
        if (length(target) && tolower($4) == tolower(target))
            print "Target learned on switch port " port
    }
    END {
        for (port in learned)
            print "Port " port ": " learned[port] " learned addresses"
    }
'
