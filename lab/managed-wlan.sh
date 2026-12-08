#!/bin/sh
# Durable, isolated single-WLAN operations for the explicit controller lab.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
helper=$(dirname "$0")/isolated-wlan.sh
runtime=/tmp/unicube-pilot-wlan

[ "$#" -eq 1 ] || exit 2
case "$1" in
    --attest|--attest-5ghz) exec "$helper" "$1" ;;
    --rename) ;;
    *) exit 2 ;;
esac
IFS= read -r old
IFS= read -r new
IFS= read -r key
[ "$old" != "$new" ]
for name in "$old" "$new"; do
    [ "${#name}" -le 32 ]
    case "$name" in ''|*[!a-zA-Z0-9\ -]*) exit 1;; esac
done

attest() { printf '%s\n%s\n' "$1" "$key" | "$helper" --attest; }
stop() {
    if [ -d "$runtime" ]; then
        "$helper" --stop || return 1
        for i in 1 2 3 4 5 6; do
            [ -d "$runtime" ] || break
            sleep 1
        done
    fi
    [ ! -d "$runtime" ] && [ ! -e /sys/class/net/uc-test0 ]
}
commit() {
    printf '%s\n%s\n' "$1" "$key" | "$helper" &&
        "$helper" --confirm && "$helper" --commit && attest "$1"
}

attest "$old"
stop
if commit "$new"; then
    exit 0
fi
if stop && commit "$old"; then
    echo 'Restored the previous isolated WLAN after a failed rename' >&2
fi
exit 1
