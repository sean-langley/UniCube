#!/bin/sh
# Run independently of the agent and rename helper.
set -eu
cd "$(dirname "$0")"
for hook in protected health restore; do
    [ -x "./$hook" ] || exit 2
done
trap './restore' EXIT
trap 'exit 0' HUP INT TERM
rename_age=0
while [ ! -e stop ]; do
    ./protected
    if [ -d pilot/rename ]; then
        rename_age=$((rename_age + 1))
        [ "$rename_age" -le 35 ] || exit 1
    else
        rename_age=0
        ./health
    fi
    sleep 1
done
