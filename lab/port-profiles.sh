#!/bin/sh
# Program both downstream ports as one switch transaction.
set -eu
sw() { swconfig dev switch0 "$@"; }
baseline() {
    [ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ] &&
    [ "$(sw vlan 1 get ports | xargs)" = '0t 2 3 5' ] &&
    [ "$(sw port 2 get pvid)" = 1 ] &&
    [ "$(sw port 3 get pvid)" = 1 ] &&
    [ "$(sw port 5 get pvid)" = 1 ] &&
    [ "$(sw port 4 get pvid)" = 0 ] &&
    [ "$(cat /sys/class/gpio/gpio515/value)" = 0 ] &&
    ! uci -q get network.wan >/dev/null &&
    ! uci -q get network.wan6 >/dev/null
}
attest() { /usr/libexec/unicube-lab/attest-five-wlans.sh --attest-wlans; }
plan() {
    printf '%s\n' "$1" | awk -F: '
        NF != 2 { exit 1 }
        {
            for (p = 1; p <= 2; p++) {
                if ($p == "-") continue
                n = split($p, values, ",")
                if (n > 8) exit 1
                for (i = 1; i <= n; i++) {
                    id = values[i]
                    if (id !~ /^[1-9][0-9]*$/ || id < 2 || id > 4094 || seen[p,id]++) exit 1
                    if (!(id in ports)) order[++count] = id
                    ports[id] = ports[id] (p == 1 ? " 3t" : " 5t")
                }
            }
            for (i = 1; i <= count; i++) print 99+i, order[i], "0t" ports[order[i]]
        }'
}
read_slot() {
    vid=$(sw vlan "$1" get vid) || return 1
    ports=$(sw vlan "$1" get ports | xargs) || return 1
    case "$vid" in ''|*[!0-9]*) return 1 ;; esac
    printf '%s %s%s\n' "$1" "$vid" "${ports:+ $ports}"
}
program() {
    while read -r slot vid ports; do
        sw vlan "$slot" set ports '' && sw vlan "$slot" set vid "$vid" &&
        sw vlan "$slot" set ports "$ports" || return 1
    done <"$1"
    sw set apply
}
verify() {
    baseline || return 1
    while IFS= read -r row; do
        [ "$(read_slot "${row%% *}")" = "$row" ] || return 1
    done <"$1"
}
verify_managed_slots() {
    baseline || return 1
    for slot in $(seq 100 115); do
        expected=$(awk -v slot="$slot" '$1 == slot { print; found=1 }
            END { if (!found) print slot, slot }' "$1")
        [ "$(read_slot "$slot")" = "$expected" ] || return 1
    done
}
state=/etc/unicube/port-profiles
runtime=/tmp/unicube-port-profiles
umask 077
if [ "${UNICUBE_PORT_LOCK_HELD:-0}" != 1 ]; then
    exec 9>>/tmp/unicube-management.lock
    flock -x 9
fi
case "${1:-}" in
    apply) [ "$#" = 2 ]; requested=$2 ;;
    replay) [ -f "$state" ] || exit 0; requested=$(cat "$state") ;;
    health)
        [ "$#" -le 2 ]
        saved=-:-
        if [ -f "$state" ]; then saved=$(cat "$state"); fi
        if [ "$#" = 1 ] && [ "$saved" = -:- ]; then exit 0; fi
        requested=${2:-$saved}
        [ "$requested" = "$saved" ]
        ;;
    *) exit 2 ;;
esac
baseline
[ ! -e /tmp/unicube-controller-port2-vlan99 ]
[ ! -e /tmp/unicube-vlan99/pending ]
[ ! -e /tmp/unicube-vlan99/confirmed ]
# Read-only switch attestation also runs while a management trial has staged
# its network changes. Switch writes still require a clean UCI transaction.
[ "$1" = health ] || [ -z "$(uci changes network)" ]
snapshot=/etc/unicube/wlan-edit-config
staged_snapshot=${UNICUBE_PORT_SNAPSHOT:-}
if [ -n "$staged_snapshot" ]; then
    case "$staged_snapshot" in "$snapshot".??????) ;; *) exit 1 ;; esac
    [ "$1" = apply ] && [ -f "$staged_snapshot" ] &&
        [ ! -L "$staged_snapshot" ] && [ ! -L "$snapshot" ] &&
        { [ ! -e "$snapshot" ] || [ -f "$snapshot" ]; }
fi
dir=$(mktemp -d /tmp/unicube-port-profile.XXXXXX)
dirty=0
pending=
saved_runtime=0
saved_profile=0
cleanup() {
    rc=$?
    trap - EXIT
    if [ "$dirty" = 1 ]; then
        if ! { program "$dir/before" && verify "$dir/before"; }; then
            logger -t unicube 'LAN port profile rollback failed'
        fi
    fi
    if [ "$rc" != 0 ] && [ "$saved_runtime" = 1 ]; then
        if [ -f "$dir/old-runtime" ]; then mv "$dir/old-runtime" "$runtime"; else rm -f "$runtime"; fi
    fi
    if [ "$rc" != 0 ] && [ "$saved_profile" = 1 ]; then
        if [ -f "$dir/old-profile" ]; then
            mv "$dir/old-profile" "$state" || logger -t unicube 'LAN port profile persistence rollback failed'
        else
            rm -f "$state" || logger -t unicube 'LAN port profile persistence rollback failed'
        fi
    fi
    [ -z "$pending" ] || rm -f "$pending"
    rm -rf "$dir"
    exit "$rc"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
plan "$requested" >"$dir/plan"
if [ "$1" = health ]; then
    if [ "$requested" = -:- ]; then
        [ ! -e "$runtime" ]
    else
        [ -f "$runtime" ] && [ "$(cat "$runtime")" = "$requested" ]
    fi
    verify_managed_slots "$dir/plan"
    exit
fi
if [ -f "$runtime" ]; then
    cp "$runtime" "$dir/old-runtime"
    plan "$(cat "$runtime")" >"$dir/current"
else
    : >"$dir/current"
fi
verify "$dir/current"
sw show >"$dir/switch"
awk '
    FILENAME == ARGV[1] { owned[$1] = 1; next }
    /^VLAN [0-9]+:/ { slot = $2 + 0 }
    $1 == "vid:" { vid = $2 }
    $1 == "ports:" && NF > 1 && !owned[slot] { print vid }
' "$dir/current" "$dir/switch" >"$dir/used"
while read -r slot vid ports; do
    ! grep -Fxq "$vid" "$dir/used" || exit 1
done <"$dir/plan"
cat "$dir/current" "$dir/plan" | awk '!seen[$1]++ {print $1}' | sort -n >"$dir/slots"
: >"$dir/before"
: >"$dir/after"
while read -r slot; do
    row=$(read_slot "$slot")
    if ! grep -q "^$slot " "$dir/current"; then
        [ "$row" = "$slot $slot" ] || exit 1
    fi
    printf '%s\n' "$row" >>"$dir/before"
    grep "^$slot " "$dir/plan" >>"$dir/after" ||
        printf '%s %s\n' "$slot" "$slot" >>"$dir/after"
done <"$dir/slots"
attest
if ! cmp -s "$dir/before" "$dir/after"; then
    dirty=1
    program "$dir/after"
    attest
fi
verify_managed_slots "$dir/plan"
printf '%s\n' "$requested" >"$dir/runtime"
mv "$dir/runtime" "$runtime"
saved_runtime=1
if [ "$1" = apply ]; then
    if [ -f "$state" ]; then cp -p "$state" "$dir/old-profile"; fi
    saved_profile=1
fi
if [ "$1" = apply ] && [ "$requested" = "-:-" ]; then
    rm -f "$state"
elif [ "$1" = apply ]; then
    pending=$(mktemp "$state.XXXXXX")
    printf '%s\n' "$requested" >"$pending"
    mv "$pending" "$state"
fi
[ "$requested" != "-:-" ] || rm -f "$runtime"
[ -z "$staged_snapshot" ] || mv -f "$staged_snapshot" "$snapshot"
dirty=0
