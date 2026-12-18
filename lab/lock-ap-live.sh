#!/bin/sh
# Apply one verified client ACL change on one BSS without reloading Wi-Fi.
set -eu
[ "$#" = 2 ] || [ "$#" = 3 ]
iface=$1
action=$2
mac=${3:-}
case "$iface" in
    phy[01]-ap[0-9]|uc-test1) ;;
    *) exit 2 ;;
esac
case "$action" in
    list|file-list) [ "$#" = 2 ] ;;
    *)
        [ "$#" = 3 ]
        printf '%s\n' "$mac" | grep -Eq '^[0-9a-f][02468ace](:[0-9a-f]{2}){5}$'
        [ "$mac" != 00:00:00:00:00:00 ]
        ;;
esac
case "$action" in
    add) command=ADD_MAC; undo=DEL_MAC ;;
    remove) command=DEL_MAC; undo=ADD_MAC ;;
    file-add|file-remove) file_only=1; action=${action#file-} ;;
    status|file-status|list|file-list) ;;
    *) exit 2 ;;
esac
[ -S "/var/run/hostapd/$iface" ]
command -v hostapd_cli >/dev/null
acl() { hostapd_cli -p /var/run/hostapd -i "$iface" deny_acl "$@"; }
contains() {
    printf '%s\n' "$1" | awk -v mac="$mac" 'tolower($1)==mac {found=1} END {exit !found}'
}
desired() {
    if [ "$action" = add ]; then contains "$1"; else ! contains "$1"; fi
}
if [ "${UNICUBE_LOCK_HELD:-0}" != 1 ]; then
    exec 9>>/tmp/unicube-management.lock
    flock -x 9
fi
file="/var/run/hostapd-$iface.maclist"
if [ "$iface" = uc-test1 ]; then
    file=/tmp/unicube-options-pilot/pilot/second.deny
    grep -Fxq "deny_mac_file=$file" /tmp/unicube-options-pilot/pilot/second.conf
fi
[ -f "$file" ] && [ ! -L "$file" ]
before=$(acl SHOW)
case "$before" in FAIL*|UNKNOWN*) exit 1 ;; esac
case "$action" in
    status) if contains "$before"; then echo add; else echo remove; fi; exit ;;
    file-status) if contains "$(cat "$file")"; then echo add; else echo remove; fi; exit ;;
    list|file-list)
        if [ "$action" = list ]; then
            printf '%s\n' "$before"
        else
            cat "$file"
        fi | awk 'NF {print tolower($1)}'
        exit ;;
esac
umask 077
next=$(mktemp "$file.XXXXXX")
trap 'rm -f "$next"' EXIT
awk -v mac="$mac" -v action="$action" '
    tolower($1)==mac { if (action=="remove" || found++) next }
    { print }
    END { if (action=="add" && !found) print mac }
' "$file" >"$next"

chgrp network "$next"
chmod 0640 "$next"

changed=0
if ! desired "$before"; then
    [ "${file_only:-0}" = 0 ] || exit 1
    changed=1
    if [ "$(acl "$command" "$mac")" != OK ]; then
        acl "$undo" "$mac" >/dev/null || true
        exit 1
    fi
fi
if after=$(acl SHOW); then
    case "$after" in
        FAIL*|UNKNOWN*) ;;
        *) if desired "$after" && mv -f "$next" "$file"; then exit 0; fi ;;
    esac
fi
if [ "$changed" = 1 ]; then acl "$undo" "$mac" >/dev/null || true; fi
exit 1
