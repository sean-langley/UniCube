#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
sed -n '/^stage_radius_group() {/,/^}/p' "$root/lab/wlan-edit-apply.sh" >"$work/validator"
. "$work/validator"
section=uc_102_2
iface=phy1-ap3
cat >"$work/input" <<'DATA'
2
18120
lab'only
192.0.2.1
2001:db8::1
DATA
stage_radius_group auth <"$work/input" >"$work/batch"
cat >"$work/expected" <<'DATA'
set wireless.uc_102_2.auth_server_port='18120'
set wireless.uc_102_2.auth_server_shared_secret='lab'\''only'
add_list wireless.uc_102_2.auth_server_addr='192.0.2.1'
add_list wireless.uc_102_2.auth_server_addr='2001:db8::1'
DATA
diff -u "$work/expected" "$work/batch"
cat >"$work/expected" <<'DATA'
auth_server_addr=192.0.2.1
auth_server_port=18120
auth_server_shared_secret=lab'only
auth_server_addr=2001:db8::1
auth_server_port=18120
auth_server_shared_secret=lab'only
DATA
diff -u "$work/expected" "$work/radius.$iface"
printf '0\n' >"$work/input"
stage_radius_group acct <"$work/input" >"$work/batch"
[ ! -s "$work/batch" ]
uci() {
    [ "$*" = "-q get wireless.$section.acct_server_addr" ] ||
        [ "$*" = "-q get wireless.$section.acct_server_shared_secret" ]
}
stage_radius_group acct replace <"$work/input" >"$work/batch"
printf '%s\n' "delete wireless.$section.acct_server_addr" \
    "delete wireless.$section.acct_server_shared_secret" >"$work/expected"
cmp "$work/expected" "$work/batch"
if stage_radius_group auth <"$work/input" >"$work/batch"; then
    exit 1
fi
sed -n '/^verify_enterprise_config() {/,/^}/p' "$root/lab/wlan-edit-apply.sh" >"$work/verify"
. "$work/verify"
{
    printf '%s\n' 'interface=phy1-ap0' 'wpa_passphrase=other-network' "bss=$iface" 'ieee8021x=1'
    cat "$work/radius.$iface"
} >"$work/live"
verify_enterprise_config "$iface" "$work/live" >"$work/observed"
cmp "$work/radius.$iface" "$work/observed"
sed -n '/^verify_edited_radius() {/,/^}/p' "$root/lab/wlan-edit-apply.sh" >"$work/verify-edit"
. "$work/verify-edit"
operation=edit
cp "$work/live" "$work/hostapd-phy1.conf"
verify_enterprise_config "$iface" "$work/live" 1 >"$work/radius.snapshot"
mv "$work/radius.snapshot" "$work/radius.$iface"
verify_edited_radius "$work"
printf '%s\n' 'auth_server_shared_secret=unexpected' >>"$work/hostapd-phy1.conf"
if verify_edited_radius "$work"; then
    exit 1
fi
root="$work/cutover"
mkdir "$work/config" "$root" "$root/candidate"
sed -n '/^rollback() {/,/^}/p' "$(dirname "$0")/../lab/wlan-edit-apply.sh" |
    sed "s@/etc/config/wireless@$work/config/wireless@; s@verify_edited_radius@verify_edited_radius \"\$work\"@" >"$work/rollback"
. "$work/rollback"
uci() { :; }
restart() { cp "$work/live" "$work/hostapd-phy1.conf"; }
apply_isolation() { cmp -s "$1" "$work/interfaces"; }
apply_steering() { cmp -s "$1" "$work/interfaces"; }
wait_live() { cmp -s "$work/expected-interfaces" "$1"; }
wlan_vlan_guards() { :; }
replay_existing_locks() { :; }
replay_5g_beacons() { :; }
restore_pilot() { :; }
attest=true
printf '%s\n' 'original wireless settings' >"$work/wireless"
printf '%s\n' 'phy1-ap3 Original Enterprise' >"$work/interfaces"
cp "$work/interfaces" "$work/expected-interfaces"
rollback
cmp "$work/wireless" "$work/config/wireless"
cmp "$work/wireless" "$root/candidate/wireless"
verify_edited_radius "$work"
printf '%s\n' 'wpa_psk_file=/unexpected' >>"$work/live"
if verify_enterprise_config "$iface" "$work/live" >"$work/observed"; then
    exit 1
fi
printf '%s\n' 'RADIUS helper staging fixtures passed'
