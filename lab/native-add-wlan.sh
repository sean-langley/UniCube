#!/bin/sh
# Apply one prevalidated, locally authorized WPA2 BSS. Never reload a radio.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
umask 077
root=$(cd "$(dirname "$0")" && pwd)
iface=uc-test1
config="$root/pilot/second.conf"
deny="$root/pilot/second.deny"
member="/sys/class/net/br-lan/brif/$iface"
device="/sys/class/net/$iface"

[ "$#" -ge 1 ]
[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
if [ "$1" = --remove ]; then
    [ "$#" = 1 ]
    [ -f "$config" ] && grep -Fxq "interface=$iface" "$config"
    "$root/health" "$iface"
    if [ -e "$device" ]; then
        [ -L "$member" ]
        ubus -t 5 call hostapd config_remove '{"iface":"uc-test1"}' >/dev/null
    fi
    [ ! -e "$device" ]
    rm -f "$config" "$deny"
    exit 0
fi
case "$1" in --create|--check) ;; *) exit 2 ;; esac
beacon_rate=${UNICUBE_PILOT_BEACON_RATE:-}
case "$beacon_rate" in
    '') ;;
    60|120)
        grep -aq bss_beacon_rate /usr/sbin/wpad
        iw phy phy1 info | grep -q BEACON_RATE_LEGACY ;;
    *) exit 2 ;;
esac
min_rssi=0
security=psk
case "$#" in
    1) hidden=0 dtim=2 uapsd=0 pmf=0 ;;
    5) hidden=$2 dtim=$3 uapsd=$4 pmf=$5
       min_rssi=$(sed -n 's/^bss_min_assoc_rssi=//p' "$config" 2>/dev/null || :)
       min_rssi=${min_rssi:-0} ;;
    6|7) hidden=$2 dtim=$3 uapsd=$4 pmf=$5; min_rssi=$6; security=${7:-psk} ;;
    *) exit 2 ;;
esac
case "$hidden:$uapsd:$pmf" in
    [01]:[01]:[012]) ;;
    *) exit 2 ;;
esac
case "$dtim" in
    [1-9]|[1-9][0-9]|1[0-9][0-9]|2[0-4][0-9]|25[0-5]) ;;
    *) exit 2 ;;
esac
case "$min_rssi" in
    0|-[1-9]|-[1-9][0-9]|-100) ;;
    *) exit 2 ;;
esac
options_match() {
    configured_rssi=$(sed -n 's/^bss_min_assoc_rssi=//p' "$config")
    [ "${configured_rssi:-0}" = "$min_rssi" ] &&
    grep -Fxq "ignore_broadcast_ssid=$hidden" "$config" &&
    grep -Fxq "dtim_period=$dtim" "$config" &&
    grep -Fxq "uapsd_advertisement_enabled=$uapsd" "$config" &&
    grep -Fxq "ieee80211w=$pmf" "$config" &&
    { [ "$security" = psk ] || { grep -Fxq "sae_pwe=2" "$config" &&
          grep -Fxq "anti_clogging_threshold=5" "$config" && grep -Fxq "sae_sync=5" "$config"; }; }
}
IFS= read -r ssid
IFS= read -r key
case "$ssid" in ''|*[!a-zA-Z0-9\ -]*) exit 2;; esac
[ "${#ssid}" -le 32 ] && [ "${#key}" -ge 8 ] && [ "${#key}" -le 64 ]
case "$key" in *[![:print:]]*) exit 2;; esac
credential=wpa_passphrase
if [ "${#key}" = 64 ]; then
    case "$key" in *[!0-9a-fA-F]*) exit 2;; esac
    credential=wpa_psk
fi
case "$security:$pmf" in
    psk:0) akm=WPA-PSK ;;
    psk:1) akm='WPA-PSK WPA-PSK-SHA256' ;;
    psk:2) akm=WPA-PSK-SHA256 ;;
    sae:2) akm=SAE ;;
    mixed:1) akm='WPA-PSK SAE' ;;
    *) exit 2 ;;
esac
[ "$security" = psk ] || [ "$credential" = wpa_passphrase ]
# GET_CONFIG can include credentials. Keep only the named public fields
# inside the pipeline and never print the response.
live_identity() {
    [ -L "$member" ] &&
    [ "$(sed -n 's/^bridge=//p' "$config")" = br-lan ] || return 1
    status=$(ubus -t 5 call hostapd.uc-test1 get_status) || return 1
    [ "$(printf '%s' "$status" | jsonfilter -e '@.status')" = ENABLED ] &&
    [ "$(printf '%s' "$status" | jsonfilter -e '@.phy')" = phy1 ] &&
    [ "$(printf '%s' "$status" | jsonfilter -e '@.ssid')" = "$ssid" ] || return 1
    hostapd_cli -i "$iface" get_config | awk -v akm="$akm" '
        $0=="wpa=2" {wpa++}
        /^key_mgmt=/ {
            line=substr($0,10)
            n=split(line, actual, " ")
            m=split(akm, expected, " ")
            if (n==m) {
                for (i in actual) found[actual[i]]++
                good=1
                for (i in expected) if (found[expected[i]]!=1) good=0
                auth+=good
            }
        }
        $0=="rsn_pairwise_cipher=CCMP" {cipher++}
        END {exit !(wpa==1 && auth==1 && cipher==1)}'
}
[ "$ssid" != "$(sed -n 's/^ssid=//p' "$root/pilot/test.conf" 2>/dev/null || :)" ]
"$root/health" "$iface"
existing=0
if [ -e "$device" ]; then
    [ -f "$config" ] && [ -L "$member" ] &&
        grep -Fxq "interface=$iface" "$config" &&
        grep -Fxq "bridge=br-lan" "$config" &&
        [ "$(sed -n "s/^$credential=//p" "$config")" = "$key" ] &&
        [ "$(ubus -t 5 call hostapd.uc-test1 get_status | jsonfilter -e '@.status')" = ENABLED ] &&
        iw dev "$iface" info | grep -Fqx "$(printf '\tssid %s' "$(sed -n 's/^ssid=//p' "$config")")" || exit 1
    if [ "$#" = 1 ]; then grep -Fxq "ssid=$ssid" "$config"; exit; fi
    if options_match && live_identity; then exit 0; fi
    if [ "$#" != 7 ]; then grep -Fxq "ssid=$ssid" "$config" || exit 1; fi
    existing=1
else
    [ ! -e "$config" ]
fi
[ "$1" = --create ] || exit 1
lock="$root/pilot/add-lock"
mkdir "$lock"
attempted=0
committed=0
remove_bss() {
    ubus -t 5 call hostapd config_remove '{"iface":"uc-test1"}' >/dev/null
    [ ! -e "$device" ]
}
add_bss() {
    ubus -t 5 call hostapd config_add "{\"iface\":\"phy1\",\"config\":\"$config\"}" >/dev/null
}
rollback() {
    if [ "$committed" = 0 ] && [ "$attempted" = 1 ]; then
        if [ -e "$device" ]; then remove_bss || return 1; fi
        if [ "$existing" = 1 ]; then
            cp -p "$lock/wireless" "$config" && add_bss || return 1
        else
            rm -f "$config" "$deny"
        fi
    fi
    rm -f "$lock/wireless"
    rmdir "$lock"
}
trap 'rollback || logger -t unicube "Test BSS rollback failed"' EXIT
trap 'exit 1' HUP INT TERM
if [ "$existing" = 1 ]; then
    cp -p "$config" "$lock/wireless"
    # Preserve the existing ACL file and BSSID for option-only changes.
    attempted=1
    remove_bss
fi
attempted=1
while IFS= read -r address; do
    printf '%s\n' "$address" | grep -Eq '^([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}$'
    [ "$existing" = 0 ] || exit 2
    printf '%s\n' "$address" >> "$deny"
done
if [ -f "$deny" ]; then
    chgrp network "$deny"
    chmod 640 "$deny"
fi
{
    cat <<'CONF'
interface=uc-test1
driver=nl80211
ctrl_interface=/var/run/hostapd
hw_mode=g
channel=1
bridge=br-lan
auth_algs=1
wpa=2
rsn_pairwise=CCMP
ap_isolate=1
CONF
    if [ -f "$deny" ]; then
        printf 'macaddr_acl=0\ndeny_mac_file=%s\n' "$deny"
    fi
    if [ "$#" -ge 5 ]; then
        printf 'ignore_broadcast_ssid=%s\ndtim_period=%s\nuapsd_advertisement_enabled=%s\nieee80211w=%s\nwmm_enabled=1\n' \
            "$hidden" "$dtim" "$uapsd" "$pmf"
        if [ "$min_rssi" != 0 ]; then printf 'bss_min_assoc_rssi=%s\n' "$min_rssi"; fi
    fi
    [ -z "$beacon_rate" ] || printf 'bss_beacon_rate=%s\n' "$beacon_rate"
    printf 'wpa_key_mgmt=%s\n' "$akm"
    if [ "$security" != psk ]; then
        # Match OpenWrt's managed BSSes by allowing both SAE PWE methods.
        printf 'sae_require_mfp=1\nsae_pwe=2\nanti_clogging_threshold=5\nsae_sync=5\n'
    fi
    printf 'ssid=%s\n%s=%s\n' "$ssid" "$credential" "$key"
} > "$config"
if [ -f "$root/second-bssid" ]; then
    IFS= read -r bssid < "$root/second-bssid"
    printf '%s\n' "$bssid" | grep -Eq '^[0-9a-fA-F][26aAeE](:[0-9a-fA-F]{2}){5}$'
    ! iw dev | grep -Fiq "addr $bssid"
    printf 'bssid=%s\n' "$bssid" >> "$config"
fi
chgrp network "$config"
chmod 640 "$config"
add_bss
for n in 1 2 3 4 5; do
    if [ -L "$member" ] &&
        [ "$(ubus -t 5 call hostapd.uc-test1 get_status | jsonfilter -e '@.status')" = ENABLED ] &&
        iw dev "$iface" info | grep -Fqx "$(printf '\tssid %s' "$ssid")" &&
        { [ "$#" = 1 ] || live_identity; } &&
        "$root/health" "$iface"; then
        committed=1
        exit 0
    fi
    sleep 1
done
exit 1
