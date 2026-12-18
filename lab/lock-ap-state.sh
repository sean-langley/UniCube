#!/bin/sh
# Persist per-BSS client-lock overrides independently of the approved wireless config.
set -eu
umask 077
state=/etc/unicube/client-locks
helper=/usr/libexec/unicube-lab/lock-ap-live.sh

valid() {
    case "$1:$2" in
        phy[01]-ap[0-9]:add|phy[01]-ap[0-9]:remove|uc-test1:add|uc-test1:remove) ;;
        *) return 1 ;;
    esac
    { [ "$1" = uc-test1 ] || awk -v iface="$1" '$1 == iface { count++ } END { exit count != 1 }' \
        /etc/unicube/wireless-cutover/interfaces; } &&
    [ "$3" != 00:00:00:00:00:00 ] &&
        printf '%s\n' "$3" | grep -Eq '^[0-9a-f][02468ace](:[0-9a-f]{2}){5}$'
}

if [ "${UNICUBE_MANAGEMENT_LOCK_HELD:-0}" != 1 ]; then
    exec 9>>/tmp/unicube-management.lock
    flock -x 9
fi
export UNICUBE_LOCK_HELD=1
exec 8>>/tmp/unicube-client-locks.lock
flock -x 8
case "${1:-}" in
    replay)
        [ "$#" = 1 ]
        # Check under the shared management lock so startup cannot race
        # with a trial publishing its rollback journal.
        trial=/tmp/unicube-management
        if [ -f "$trial/token" ] && [ ! -e "$trial/confirmed" ] && [ ! -e "$trial/rolled-back" ]; then
            exit 0
        fi
        [ -e "$state" ] || exit 0
        [ -f "$state" ] && [ ! -L "$state" ]
        # Validate the entire ledger before applying any entry.
        while read -r iface action mac rest; do
            [ -z "$rest" ] && valid "$iface" "$action" "$mac" || exit 1
        done <"$state"
        while read -r iface action mac; do
            if [ "$iface" = uc-test1 ] && [ ! -S /var/run/hostapd/uc-test1 ]; then continue; fi
            "$helper" "$iface" "$action" "$mac"
        done <"$state"
        ;;
    update|batch)
        mode=$1
        shift
        [ "$#" -ge 3 ] && [ "$#" -le 1536 ] && [ "$(($# % 3))" = 0 ]
        [ "$mode" = batch ] || [ "$#" = 3 ]
        [ ! -L "$state" ] && { [ ! -e "$state" ] || [ -f "$state" ]; }
        work=$(mktemp -d "$state.XXXXXX")
        trap 'rm -rf "$work"' EXIT
        while [ "$#" -gt 0 ]; do
            valid "$1" "$2" "$3" || exit 1
            printf '%s %s %s\n' "$1" "$2" "$3"
            shift 3
        done >"$work/plan"
        awk 'seen[$1 FS $3]++ {exit 1}' "$work/plan"
        if [ -f "$state" ]; then
            awk 'NR==FNR {replace[$1 FS $3]=1; next} !($1 FS $3 in replace)' \
                "$work/plan" "$state" >"$work/next"
        fi
        cat "$work/plan" >>"$work/next"

        while read -r iface action mac; do
            current=$("$helper" "$iface" status "$mac")
            generated=$("$helper" "$iface" file-status "$mac")
            valid "$iface" "$current" "$mac" && [ "$current" = "$generated" ] || exit 1
            printf '%s %s %s\n' "$iface" "$current" "$mac"
        done <"$work/plan" >"$work/prior"
        : >"$work/attempted"
        rollback() {
            while read -r iface action mac; do
                if grep -Fxq "$iface $mac" "$work/attempted"; then
                    "$helper" "$iface" "$action" "$mac" ||
                        echo "Client ACL restore failed on $iface" >&2
                fi
            done <"$work/prior"
        }
        while read -r iface action mac; do
            printf '%s %s\n' "$iface" "$mac" >>"$work/attempted"
            if ! "$helper" "$iface" "$action" "$mac"; then rollback; exit 1; fi
        done <"$work/plan"
        if ! mv -f "$work/next" "$state"; then rollback; exit 1; fi
        ;;
    *) exit 2 ;;
esac
