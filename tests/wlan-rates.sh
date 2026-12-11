#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed -n '/^verify_radio_rates() {/,/^}/p' "$root/lab/wlan-edit-apply.sh" >"$tmp/validator"
. "$tmp/validator"
radio_config="$tmp/hostapd.conf"
check_mismatch() {
    actual=''
    if actual=$(verify_radio_rates); then
        printf 'Unexpected acceptance of %s\n' "$1" >&2
        exit 1
    fi
    [ "$actual" = "$1" ]
}
data_rate=6000
beacon_rate=6000
management_rate=6000
cck=0
pureg=1
cat >"$radio_config" <<'CONF'
supported_rates=240 60 120
basic_rates=240 120 60
bss=other-interface
beacon_rate=110
CONF
verify_radio_rates
data_rate=12000
check_mismatch 'minrate_data (requested 12000 kbps, configured 6000 kbps)'
data_rate=6000
beacon_rate=11000
check_mismatch 'beacon_rate (requested 11000 kbps, configured 6000 kbps)'
beacon_rate=12000
management_rate=12000
data_rate=12000
cat >"$radio_config" <<'CONF'
supported_rates=120 180 240 360 480 540
basic_rates=120 240
CONF
verify_radio_rates
printf '%s\n' beacon_rate=ht:0 >>"$radio_config"
check_mismatch 'beacon_rate (requested 12000 kbps, configured 0 kbps)'
printf '%s\n' hw_mode=a >"$radio_config"
data_rate=6000 beacon_rate=6000 management_rate=6000 pureg=1
verify_radio_rates
data_rate=12000
check_mismatch 'minrate_data (requested 12000 kbps, configured 6000 kbps)'
data_rate=6000
printf '%s\n' supported_rates= >>"$radio_config"
check_mismatch 'minrate_data (requested 6000 kbps, configured 0 kbps)'
printf '%s\n' 'WLAN rate fixtures passed'
