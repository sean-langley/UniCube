#!/bin/sh
# Apply an already validated set of changes to existing production BSSes.
set -eu
. /usr/libexec/unicube-lab/wlan-bridge.sh
umask 077
root=/etc/unicube/wireless-cutover
lib=/usr/libexec/unicube-lab
attest=$lib/attest-five-wlans.sh
verify_radio_rates() {
    awk -F= -v override="${2:-0}" -v data="$data_rate" -v beacon="${1:-$beacon_rate}" -v mgmt="$management_rate" -v cck="$cck" -v pureg="$pureg" '
        function minimum(list, rates, i, rate, smallest) {
            split(list, rates, /[[:space:]]+/)
            for (i in rates) {
                rate=rates[i]+0
                if (rate && (!smallest || rate<smallest)) smallest=rate
            }
            return smallest*100
        }
        function mismatch(field, requested, current) {
            printf "%s (requested %d kbps, configured %d kbps)\n", field, requested, current
            exit 1
        }
        /^bss=/ {exit}
        $1=="hw_mode" {mode=$2}
        $1=="supported_rates" {
            has_supported=1
            supported=minimum($2)
            split($2,rates," ")
            for (i in rates) {
                available[rates[i]+0]=1
                if (rates[i]==10 || rates[i]==20 || rates[i]==55 || rates[i]==110) legacy=1
            }
        }
        $1=="basic_rates" {has_basic=1; basic=minimum($2)}
        $1=="beacon_rate" {explicit_beacon=1; advertised=$2 ~ /^[0-9]+$/ ? $2*100 : 0}
        END {
            # hostapd uses 6, 12 and 24 Mbps as the 802.11a basic rates.
            if (mode=="a") {
                if (!has_supported) supported=6000
                if (!has_basic) basic=6000
            }
            effective_beacon=explicit_beacon ? advertised : basic
            if (data && data!=supported) mismatch("minrate_data", data, supported)
            if (beacon && beacon!=effective_beacon) mismatch("beacon_rate", beacon, effective_beacon)
            if (mgmt && mgmt!=basic) mismatch("mgmt_rate", mgmt, basic)
            # UniFi can repeat the OFDM-only flag on the 5 GHz half.
            if (pureg && (!supported || legacy)) {print "pureg"; exit 1}
            if (override && has_supported && !(override in available)) {
                printf "per-SSID beacon rate %d kbps is outside the radio supported-rate set\n", override*100
                exit 1
            }
            if (cck && !legacy) {print "minrate_cck_rates.status"; exit 1}
        }
    ' "$radio_config"
}

supports_bss_beacon_rate() {
    if [ "$band" = 5g ]; then
        [ "$radio" = radio0 ] && [ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ] &&
            [ -w /sys/kernel/debug/ieee80211/phy0/ath10k/set_rates ]
        return
    fi
    [ "$band" = 2g ] || return 1
    [ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ] &&
        grep -Fq '"bss_beacon_rate"' /usr/share/schema/wireless.wifi-iface.json &&
        grep -aq bss_beacon_rate /usr/sbin/wpad &&
        iw phy "phy${radio#radio}" info | grep -q BEACON_RATE_LEGACY
}

supports_5g_rate_preset() {
    [ "$data_rate:$management_rate:$cck" = "$beacon_rate:$beacon_rate:0" ] &&
        grep -Fq "append('bss_min_data_rate'," /usr/share/ucode/wifi/ap.uc &&
        grep -aq bss_min_data_rate /usr/sbin/wpad
}

verify_bss_beacon_rate() {
    case "$1" in
        phy0-ap[0-7])
            # ath10k-ct maps the "beacon" keyword to the vdev management rate.
            # A recreated interface with no override uses the driver default.
            case "$2" in
                0) return 0 ;;
                60) code=0x3 ;;
                120) code=0x2 ;;
                *) return 1 ;;
            esac
            if grep -aq bss_min_data_rate /usr/sbin/wpad; then
                awk -F= -v iface="$1" -v rate="$2" '
                    $1=="interface" || $1=="bss" {selected=$2==iface}
                    selected && $1=="bss_min_data_rate" && $2==rate {found++}
                    END {exit !(found==1)}
                ' /var/run/hostapd-phy0.conf || return 1
            fi
            rates=/sys/kernel/debug/ieee80211/phy0/ath10k/set_rates
            printf '%s beacon 5 %s\n' "$1" "$code" > "$rates"
            return ;;
    esac
    awk -F= -v iface="$1" -v rate="$2" '
        $1=="interface" || $1=="bss" {selected=$2==iface}
        selected && $1=="bss_beacon_rate" {matches+=($2==rate); seen++}
        END {exit !(rate==0 ? seen==0 : seen==1 && matches==1)}
    ' "$radio_config"
}

replay_5g_beacons() {
    for section in $(uci -q show wireless | sed -n 's/^wireless\.\([a-zA-Z0-9_]*\)=wifi-iface$/\1/p'); do
        [ "$(uci -q get "wireless.$section.device")" = radio0 ] || continue
        rate=$(uci -q get "wireless.$section.bss_beacon_rate") || continue
        ssid=$(uci -q get "wireless.$section.ssid") || return 1
        iface=$(iw dev | awk -v wanted="$ssid" '
            $1=="Interface" {iface=$2}
            $1=="ssid" && iface ~ /^phy0-ap[0-7]$/ {
                sub(/^[[:space:]]*ssid /,"")
                if ($0==wanted) {print iface; count++}
            }
            END {if (count!=1) exit 1}') || return 1
        verify_bss_beacon_rate "$iface" "$rate" || return 1
    done
}

if [ "${1:-}" = replay-5g-beacons ]; then
    replay_5g_beacons
    exit
fi

if [ "${1:-}" = check-rates ]; then
    [ "$#" -eq 7 ]
    case "$2" in 5g) radio_config=/var/run/hostapd-phy0.conf ;; 2g) radio_config=/var/run/hostapd-phy1.conf ;; *) exit 2 ;; esac
    data_rate=$3 beacon_rate=$4 management_rate=$5 cck=$6 pureg=$7
    if [ "$2" = 5g ] && { [ "$beacon_rate" = 6000 ] || [ "$beacon_rate" = 12000 ]; } &&
        [ -w /sys/kernel/debug/ieee80211/phy0/ath10k/set_rates ]; then
        if supports_5g_rate_preset; then
            data_rate=0 management_rate=0
        fi
        verify_radio_rates 0 "$((beacon_rate / 100))"
    else
        verify_radio_rates
    fi
    exit
fi
exec 9>>/tmp/unicube-management.lock
flock -x 9
"$attest" --attest-wlans
[ -z "$(uci changes wireless)" ]
command -v hostapd_cli >/dev/null
operation=${1:-edit}
snapshot=${2:-}
shared_minimum=${3:-} shared_basic=${4:-} shared_legacy=${5:-}
port_profile=${6:-}
lock_snapshot=${7:-}
lock_config=/etc/unicube/client-lock-config
shared_radio=radio1
if [ -n "$shared_minimum" ]; then
    case "$operation" in
        edit) ;;
        create) [ "$shared_minimum:$shared_basic:$shared_legacy" = 1000:1000:1 ] ;;
        *) exit 2 ;;
    esac
    case "$shared_minimum:$shared_basic:$shared_legacy" in *[!0-9:]*|*::*|*:) exit 2 ;; esac
    [ "$shared_legacy" = 0 ] || [ "$shared_legacy" = 1 ]
    [ "$(uci -q get "wireless.$shared_radio.band")" = 2g ]
fi

apply_shared_rates() {
    # A default request leaves the existing shared radio policy in place.
    [ -n "$shared_minimum" ] && [ "$shared_minimum" != 0 ] || return 0
    grep -Fxq "$shared_radio" "$work/radios" || return 1
    list=''
    for rate in 1000 2000 5500 6000 9000 11000 12000 18000 24000 36000 48000 54000; do
        case "$shared_legacy:$rate" in 0:1000|0:2000|0:5500|0:11000) continue ;; esac
        [ "$rate" -lt "$shared_minimum" ] || list="$list $rate"
    done
    case " $list " in *" $shared_basic "*) ;; *) return 1 ;; esac
    for field in supported_rates basic_rate; do
        uci -q delete "wireless.$shared_radio.$field" || :
    done
    for rate in $list; do uci add_list "wireless.$shared_radio.supported_rates=$rate"; done
    uci add_list "wireless.$shared_radio.basic_rate=$shared_basic"
    uci set "wireless.$shared_radio.legacy_rates=$shared_legacy"
}

case "$snapshot" in
    '') ;;
    /etc/unicube/wlan-edit-config.??????) [ -f "$snapshot" ] && [ ! -L "$snapshot" ] ;;
    *) exit 2 ;;
esac
case "$operation" in edit|create|remove|multicast) ;; *) exit 2 ;; esac
work=$(mktemp -d /tmp/unicube-wlan-edit.XXXXXX)
cp -p /etc/config/wireless "$work/wireless"
cp -p "$root/interfaces" "$work/interfaces"
cp -p "$work/interfaces" "$work/expected"
: >"$work/live"
: >"$work/radios"
dirty=0

mode_values() {
    case "$1" in
        psk)
            encryption=psk2+ccmp
            case "${2:-0}" in
                0) akm='^WPA-PSK$' ;;
                1) akm='^WPA-PSK WPA-PSK-SHA256$' ;;
                2) akm='^WPA-PSK-SHA256$' ;;
                *) return 1 ;;
            esac
            ;;
        mixed) encryption=sae-mixed+ccmp; akm='^WPA-PSK( WPA-PSK-SHA256)? SAE$' ;;
        sae) encryption=sae+ccmp; akm='^SAE$' ;;
        eap3) encryption=wpa3; akm='^WPA-EAP-SHA256$' ;;
        eap-mixed) encryption=wpa3-mixed; akm='^(WPA-EAP-SHA256 WPA-EAP|WPA-EAP WPA-EAP-SHA256)$' ;;
        eap)
            encryption=wpa2+ccmp
            case "$2" in
                0) akm='^WPA-EAP$' ;;
                1) akm='^WPA-EAP WPA-EAP-SHA256$' ;;
                2) akm='^WPA-EAP WPA-EAP-SHA256$' ;;
                *) return 1 ;;
            esac
            ;;
        *) return 1 ;;
    esac
}

live() {
    iw dev | awk '/Interface/{i=$2} /^[[:space:]]*ssid / && i ~ /^phy[01]-ap/ {print i, substr($0,index($0,"ssid ")+5)}' |
        sort | cmp -s "$1" - || { live_failure=inventory; return 1; }
    sha256sum -c "$root/protected.sha" >/dev/null || { live_failure=protected_settings; return 1; }
    while read -r iface ssid; do
        wlan_bridge_member "$iface" || { live_failure="bridge membership on $iface"; return 1; }
        ubus -t 2 call "hostapd.$iface" get_status |
            jsonfilter -e '@.status' 2>/dev/null | grep -qx ENABLED || { live_failure="hostapd status on $iface"; return 1; }
    done <"$1"
    while IFS='|' read -r iface mode pmf; do
        mode_values "$mode" "$pmf" || return 1
        wlan_bridge_member "$iface" || { live_failure="bridge membership on $iface"; return 1; }
        hostapd_cli -i "$iface" get_config |
            sed -n 's/^key_mgmt=//p' | grep -Eq "$akm" || { live_failure="authentication on $iface"; return 1; }
        awk -F= -v iface="$iface" -v pmf="$pmf" '
            $1=="interface" || $1=="bss" {selected=$2==iface; found+=selected}
            selected && $1=="ieee80211w" {actual=$2}
            END {exit !(found==1 && actual+0==pmf)}' "/var/run/hostapd-${iface%-ap*}.conf" || { live_failure="PMF on $iface"; return 1; }
    done <"$2"
}

wait_live() {
    for n in $(seq 1 25); do
        if live "$@"; then return 0; fi
        sleep 1
    done
    printf 'UniCube WLAN transaction timed out: %s\n' "${live_failure:-unknown live check}" >&2
    return 1
}

pilot=/tmp/unicube-options-pilot/pilot/second.conf
pilot_name=""
if [ -f /etc/unicube/native-pilot/options-input ]; then
    IFS= read -r pilot_name </etc/unicube/native-pilot/options-input || :
fi
pilot_active=0
remove_pilot=0
[ ! -L /sys/class/net/br-lan/brif/uc-test1 ] || pilot_active=1
stage_pilot_beacon() {
    [ "$pilot_active" = 1 ] && [ -f "$pilot" ] && [ ! -L "$pilot" ]
    grep -Fxq 'interface=uc-test1' "$pilot"
    grep -Fxq "ssid=$pilot_name" "$pilot"
    [ ! -e "$work/pilot.original" ]
    cp -p "$pilot" "$work/pilot.original"
    awk '$0 !~ /^bss_beacon_rate=/' "$pilot" >"$work/pilot.next"
    if [ "$1" != 0 ]; then
        printf 'bss_beacon_rate=%s\n' "$(($1 / 100))" >>"$work/pilot.next"
    fi
    printf '%s\n' "$(($1 / 100))" >"$work/pilot.rate"
    printf '%s\n' radio1 >>"$work/radios"
}

install_pilot_beacon() {
    [ -f "$work/pilot.next" ] || return 0
    cp -p "$pilot" "$pilot.unicube-new" &&
    cat "$work/pilot.next" >"$pilot.unicube-new" &&
    mv -f "$pilot.unicube-new" "$pilot"
}

restart() {
    while read -r radio; do
        wifi down "$radio" || return 1
        for n in $(seq 1 25); do
            if ! iw dev | grep -Eq "Interface phy${radio#radio}-ap[0-9]+\$"; then
                break
            fi
            sleep 1
        done
        ! iw dev | grep -Eq "Interface phy${radio#radio}-ap[0-9]+\$" || return 1
        wifi up "$radio" || return 1
        for n in $(seq 1 25); do
            if ubus -t 2 call "hostapd.phy${radio#radio}-ap0" get_status 2>/dev/null |
                jsonfilter -e '@.status' 2>/dev/null | grep -qx ENABLED; then
                break
            fi
            sleep 1
        done
    done <"$work/radios"
}
restore_pilot() {
    [ "$pilot_active" = 1 ] || return 0
    if [ ! -L /sys/class/net/br-lan/brif/uc-test1 ]; then
        ubus -t 5 call hostapd config_add "{\"iface\":\"phy1\",\"config\":\"$pilot\"}" >/dev/null || return 1
    fi
    [ -L /sys/class/net/br-lan/brif/uc-test1 ] || return 1
    if [ -f /etc/unicube/client-locks ]; then
        while read -r iface action mac extra; do
            [ "$iface" = uc-test1 ] || continue
            [ -z "$extra" ] &&
                UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" "$action" "$mac" || return 1
        done </etc/unicube/client-locks
    fi
}
replay_existing_locks() {
    ledger=/etc/unicube/client-locks
    [ -e "$ledger" ] || return 0
    [ -f "$ledger" ] && [ ! -L "$ledger" ] || return 1
    while read -r locked_iface action mac extra; do
        [ -z "$extra" ] || return 1
        case "$locked_iface:$action" in uc-test1:add|uc-test1:remove) continue ;; phy[01]-ap[0-9]:add|phy[01]-ap[0-9]:remove) ;; *) return 1 ;; esac
        if grep -Fxq "radio$(printf '%s' "$locked_iface" | cut -c4)" "$work/radios"; then
            UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$locked_iface" "$action" "$mac" ||
                return 1
        fi
    done <"$ledger"
}
apply_isolation() {
    "$lib/wlan-isolation-rules.sh" restore "$1"
}

verify_isolation() {
    awk -F= -v iface="$1" -v expected="$2" '
        $1=="interface" || $1=="bss" {selected=$2==iface; found+=selected}
        selected && $1=="ap_isolate" {actual=$2}
        END {exit !(found==1 && actual+0==expected)}
    ' "/var/run/hostapd-${1%-ap*}.conf"
}

apply_steering() {
    "$lib/wlan-steering.sh" restore "$1"
}

rollback() {
    restored=1
    uci -q revert wireless || :
    if [ -f "$work/pilot.original" ]; then
        rm -f "$pilot.unicube-new"
        cp -p "$work/pilot.original" "$pilot" || restored=0
    fi
    if [ -f "$work/locks.original" ]; then
        rm -f /etc/unicube/client-locks.unicube-new
        cp -p "$work/locks.original" /etc/unicube/client-locks || restored=0
    fi
    if [ -f "$work/lock-config-replaced" ]; then
        if [ -f "$work/lock-config.original" ]; then
            cp -p "$work/lock-config.original" "$lock_config" || restored=0
        else
            rm -f "$lock_config" || restored=0
        fi
    fi
    cp -p "$work/wireless" /etc/config/wireless &&
    cp -p "$work/wireless" "$root/candidate/wireless" &&
    cp -p "$work/interfaces" "$root/interfaces" &&
    wlan_vlan_guards && restart && wait_live "$work/interfaces" "$work/old-live" &&
    replay_5g_beacons &&
    apply_isolation "$work/interfaces" &&
    apply_steering "$work/interfaces" &&
    replay_existing_locks &&
    { [ ! -f "$work/acl-prior" ] || while read -r iface action mac; do
        UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" "$action" "$mac" || return 1
    done <"$work/acl-prior"; } &&
    restore_pilot && "$attest" --attest-wlans &&
    radius_phase=old verify_edited_radius || restored=0
    [ "$restored" = 1 ]
}
stage=preflight
finish() {
    rc=$?
    if [ "$rc" -ne 0 ]; then
        printf 'UniCube WLAN %s failed during %s (exit %s)\n' "$operation" "$stage" "$rc" >&2
    fi
    if [ "$dirty" = 1 ]; then
        rollback || logger -t unicube "WLAN edit rollback failed"
    fi
    rm -rf "$work"
    exit "$rc"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM
: >"$work/old-live"
: >"$work/changes"

stage_radius_group() {
    local kind=$1 count address port secret quoted n field
    IFS= read -r count
    case "$kind:$count" in auth:[1-4]|acct:[0-4]) ;; *) return 1 ;; esac
    if [ "${2:-}" = replace ]; then
        for field in addr port shared_secret; do
            if uci -q get "wireless.$section.${kind}_server_$field" >/dev/null; then
                printf 'delete wireless.%s.%s_server_%s\n' "$section" "$kind" "$field"
            fi
        done
    fi
    [ "$count" != 0 ] || return 0
    IFS= read -r port
    IFS= read -r secret
    case "$port" in ''|*[!0-9]*) return 1 ;; esac
    [ "${#port}" -le 5 ] && [ "$port" -ge 1 ] && [ "$port" -le 65535 ] || return 1
    case "$secret" in ''|*[![:print:]]*) return 1 ;; esac
    [ "${#secret}" -le 64 ] || return 1
    quoted=$(printf '%s' "$secret" | sed "s/'/'\\\\''/g")
    printf "set wireless.%s.%s_server_port='%s'\n" "$section" "$kind" "$port"
    printf "set wireless.%s.%s_server_shared_secret='%s'\n" "$section" "$kind" "$quoted"
    for n in $(seq 1 "$count"); do
        IFS= read -r address
        case "$address" in ''|*[!0-9a-fA-F:.]*) return 1 ;; esac
        printf "add_list wireless.%s.%s_server_addr='%s'\n" "$section" "$kind" "$address"
        printf '%s_server_addr=%s\n%s_server_port=%s\n%s_server_shared_secret=%s\n' \
            "$kind" "$address" "$kind" "$port" "$kind" "$secret" >>"$work/radius.$iface"
    done
}

verify_enterprise_config() {
    awk -F= -v iface="$1" -v include_okc="${3:-0}" '
        $1=="interface" || $1=="bss" { selected=($2==iface); found+=selected }
        selected && $0=="ieee8021x=1" { eap++ }
        selected && $1 ~ /^(wpa_passphrase|wpa_psk|wpa_psk_file|wpa_psk_radius|sae_password|sae_password_file)$/ { personal++ }
        selected && $1=="okc" { cache=$2 }
        selected && $1 ~ /^(auth|acct)_server_(addr|port|shared_secret)$/ { records=records $0 "\n" }
        END {
            if (found!=1 || eap!=1 || personal) exit 1
            if (include_okc) printf "okc=%d\n", cache
            printf "%s", records
        }
    ' "$2"
}

verify_edited_radius() {
    [ "$operation" = edit ] || return 0
    for expected in "$work"/radius.phy*-ap*; do
        [ -f "$expected" ] || continue
        iface=${expected##*.}
        live_failure="RADIUS settings on $iface"
        verify_enterprise_config "$iface" "${1:-/var/run}/hostapd-${iface%-ap*}.conf" 1 \
            >"$work/radius.actual" || return 1
        if [ "${radius_phase:-next}" = old ] && [ -f "$work/old-radius.$iface" ]; then
            expected=$work/old-radius.$iface
        fi
        cmp -s "$expected" "$work/radius.actual" || return 1
    done
}

stage_creation() {
    # The caller passes the credential on stdin, never as a process argument.
    IFS='|' read -r band section ssid mode pmf rrm transition hidden uapsd dtim eapol rekey data_rate beacon_rate management_rate cck pureg deny_count isolation_id steering vid
    network=lan
    case "${vid:-0}" in
        0) ;;
        *) wlan_vlan_ready "$vid" || { echo "Tagged WLAN uplink is unavailable" >&2; exit 2; }
           network="ucv$vid" ;;
    esac
    case "$steering:$band" in
        :2g|:5g|0:2g|0:5g) ;;
        1:2g) [ -x "$lib/usteerd" ] ;;
        *) exit 2 ;;
    esac
    case "$isolation_id" in *[!0-9a-fA-F]*) exit 2 ;; esac
    [ "${#isolation_id}" -le 24 ]
    case "$deny_count" in [0-9]|[12][0-9]|3[012]) ;; *) exit 2 ;; esac
    case "$cck:$pureg" in 0:[01]|1:0) ;; *) exit 2 ;; esac
    if [ "$transition" = 1 ] && ! grep -aq bss_transition /usr/sbin/wpad; then
        printf '%s\n' 'UniCube WLAN creation requires a hostapd build with BSS Transition support' >&2
        exit 1
    fi
    case "$rrm:$transition:$hidden:$uapsd:$eapol" in [01]:[01]:[01]:[01]:[12]) ;; *) exit 2 ;; esac
    case "$dtim" in [1-9]|[1-9][0-9]|1[0-9][0-9]|2[0-4][0-9]|25[0-5]) ;; *) exit 2 ;; esac
    case "$rekey" in ""|*[!0-9]*) exit 2 ;; esac
    if [ "$rekey" -gt 86400 ]; then
        printf 'UniCube WLAN creation: group rekey interval out of range on %s\n' "$band" >&2
        exit 1
    fi
    IFS= read -r key
    case "$band" in 2g|5g) ;; *) exit 2 ;; esac
    case "$section" in uc_*) ;; *) exit 2 ;; esac
    case "$section$ssid" in *[!a-zA-Z0-9_\ -]*) exit 2 ;; esac
    case "$section" in *[!a-zA-Z0-9_]*) exit 2 ;; esac
    case "$mode:$pmf" in psk:[012]|mixed:1|sae:2|eap:[012]|eap3:2|eap-mixed:1) ;; *) exit 2 ;; esac
    LC_ALL=C; export LC_ALL
    case "$key" in *[![:print:]]*) exit 2 ;; esac
    quoted_key=$(printf "%s" "$key" | sed "s/'/'\\\\''/g")
    if [ "${mode#eap}" != "$mode" ]; then
        [ -z "$key" ]
        grep -aq auth_server_addr /usr/sbin/wpad
    else
        [ "${#key}" -ge 8 ] && [ "${#key}" -le 63 ]
    fi
    [ "${#ssid}" -ge 1 ] && [ "${#ssid}" -le 32 ]
    if [ "$(wc -l <"$work/expected")" -ge 8 ]; then
        printf 'UniCube WLAN creation: native interface limit reached\n' >&2
        exit 1
    fi
    if uci -q get "wireless.$section" >/dev/null; then
        printf 'UniCube WLAN creation: section already exists on %s\n' "$band" >&2
        exit 2
    fi
    if grep -Fxq "$section" "$work/sections"; then return 1; fi
    printf '%s\n' "$section" >>"$work/sections"
    radio=''
    for device in radio0 radio1; do
        [ "$(uci -q get "wireless.$device.band")" != "$band" ] || radio=$device
    done
    [ -n "$radio" ]
    # A per-WLAN disabled country beacon requires a radio without 802.11d.
    radio_config="/var/run/hostapd-phy${radio#radio}.conf"
    if ! grep -Fxq "driver=nl80211" "$radio_config" ||
        grep -q '^ieee80211d=1$' "$radio_config"; then
        printf 'UniCube WLAN creation: driver or country beacon mismatch on %s\n' "$band" >&2
        exit 1
    fi
    beacon_override=0
    case "$beacon_rate" in
        6000|12000)
            if supports_bss_beacon_rate; then beacon_override=$((beacon_rate / 100)); fi ;;
    esac
    radio_beacon=$beacon_rate
    [ "$beacon_override" = 0 ] || radio_beacon=0
    if [ "$band:$shared_minimum" = 2g:1000 ] && [ "$operation" = create ]; then
        [ "$data_rate:$beacon_rate:$management_rate:$cck:$pureg" = 1000:1000:1000:1:0 ]
    elif [ "$band" = 5g ] && [ "$beacon_override" != 0 ]; then
        if ! supports_5g_rate_preset ||
            ! (data_rate=0 management_rate=0; verify_radio_rates 0 "$beacon_override"); then
            printf 'UniCube WLAN creation: unsupported 5 GHz rate preset\n' >&2
            exit 1
        fi
    elif ! mismatch=$(verify_radio_rates "$radio_beacon" "$beacon_override"); then
        printf 'UniCube WLAN creation radio rate mismatch on %s: %s\n' "$band" "$mismatch" >&2
        exit 1
    fi
    phy="phy${radio#radio}-ap"
    if awk -v phy="$phy" -v ssid="$ssid" '
        index($1,phy)==1 && substr($0,length($1)+2)==ssid {found=1}
        END {exit !found}' "$work/expected"; then
        printf 'UniCube WLAN creation: SSID already exists on %s\n' "$band" >&2
        exit 2
    fi
    iface=''
    for slot in 0 1 2 3 4 5 6 7; do
        if ! grep -q "^${phy}${slot} " "$work/expected"; then
            iface="$phy$slot"
            break
        fi
    done
    [ -n "$iface" ] || return 1
    deny_file="$work/deny.$iface"
    : >"$deny_file"
    for entry in $(seq 1 "$deny_count"); do
        IFS= read -r mac
        if [ "$mac" = 00:00:00:00:00:00 ] ||
            ! printf '%s\n' "$mac" | grep -Eq '^[0-9a-f][02468ace](:[0-9a-f]{2}){5}$'; then
            printf 'UniCube WLAN creation: invalid ACL entry %s on %s\n' "$entry" "$band" >&2
            exit 1
        fi
        printf '%s\n' "$mac" >>"$deny_file"
        [ "$(wc -l <"$deny_file")" -le 32 ]
    done
    printf '%s\n' "$radio" >>"$work/radios"
    printf '%s %s\n' "$iface" "$ssid" >>"$work/expected"
    sort "$work/expected" >"$work/sorted"
    mv "$work/sorted" "$work/expected"
    printf '%s|%s|%s\n' "$iface" "$mode" "$pmf" >>"$work/live"
    mode_values "$mode" "$pmf"
    {
        printf 'set wireless.%s=wifi-iface\n' "$section"
        printf "set wireless.%s.device='%s'\n" "$section" "$radio"
        printf "set wireless.%s.mode='ap'\n" "$section"
        printf "set wireless.%s.network='%s'\n" "$section" "$network"
        printf "set wireless.%s.ssid='%s'\n" "$section" "$ssid"
        printf "set wireless.%s.encryption='%s'\n" "$section" "$encryption"
        printf "set wireless.%s.ieee80211w='%s'\n" "$section" "$pmf"
        if [ -n "$isolation_id" ]; then
            printf "set wireless.%s.isolate='1'\n" "$section"
            printf "set wireless.%s.unicube_isolation='%s'\n" "$section" "$isolation_id"
        fi
        printf "set wireless.%s.ieee80211k='%s'\n" "$section" "$rrm"
        if [ "$transition" = 1 ]; then
            printf "set wireless.%s.bss_transition='1'\n" "$section"
        fi
        if [ "$steering" = 1 ]; then
            printf "set wireless.%s.unicube_steering='1'\n" "$section"
        fi
        printf "set wireless.%s.ifname='%s'\n" "$section" "$iface"
        printf "set wireless.%s.hidden='%s'\n" "$section" "$hidden"
        printf "set wireless.%s.uapsd_advertisement_enabled='%s'\n" "$section" "$uapsd"
        if [ "$beacon_override" != 0 ]; then
            printf "set wireless.%s.bss_beacon_rate='%s'\n" "$section" "$beacon_override"
        fi
        printf "set wireless.%s.dtim_period='%s'\n" "$section" "$dtim"
        printf "set wireless.%s.eapol_version='%s'\n" "$section" "$eapol"
        printf "set wireless.%s.wpa_group_rekey='%s'\n" "$section" "$rekey"
        if [ "${mode#eap}" != "$mode" ]; then
            IFS= read -r okc
            case "$okc" in 0|1) ;; *) exit 2 ;; esac
            printf "set wireless.%s.okc='%s'\n" "$section" "$okc"
            printf 'okc=%s\n' "$okc" >"$work/radius.$iface"
            stage_radius_group auth
            stage_radius_group acct
        else
            printf "set wireless.%s.key='%s'\n" "$section" "$quoted_key"
        fi
        printf "set wireless.%s.macfilter='deny'\n" "$section"
        while IFS= read -r mac; do
            printf "add_list wireless.%s.maclist='%s'\n" "$section" "$mac"
        done <"$deny_file"
    } >>"$work/create.batch"
    printf '%s\n' "$iface|$rrm|$transition|$hidden|$uapsd|$dtim|$eapol|$rekey|$data_rate|$beacon_rate|$management_rate|$cck|$pureg|$beacon_override|${vid:-0}" >>"$work/created"
    unset key quoted_key
}

if [ "$operation" = multicast ]; then
    stage=multicast-preflight
    if [ -n "$lock_snapshot" ]; then
        case "$lock_snapshot" in "$lock_config".??????) ;; *) exit 2 ;; esac
        [ -f "$lock_snapshot" ] && [ ! -L "$lock_snapshot" ] &&
            [ ! -L "$lock_config" ]
        if [ -e "$lock_config" ]; then
            [ -f "$lock_config" ]
            cp -p "$lock_config" "$work/lock-config.original"
        fi
    fi
    grep -Fq 'UniCube keeps isolation independent' /usr/share/ucode/wifi/ap.uc
    : >"$work/multicast"
    : >"$work/acl"
    channel= channel24= width= power= rssi5= rssi24=
    while read -r kind iface value mac extra; do
        if [ "$kind" = rssi ]; then
            [ -z "$mac$extra" ]
            case "$value" in 0|-[3-9][0-9]) [ "$value" -ge -94 ] ;; *) exit 2 ;; esac
            case "$iface" in
                radio0) [ -z "$rssi5" ]; rssi5=$value ;;
                radio1) [ -z "$rssi24" ]; rssi24=$value ;;
                *) exit 2 ;;
            esac
            printf '%s\n' "$iface" >>"$work/radios"
            continue
        fi
        if [ "$kind" = power ]; then
            [ -z "$power$mac$extra" ]
            case "$iface:$value" in
                radio0:auto|radio0:12) power=$value ;;
                *) exit 2 ;;
            esac
            printf '%s\n' radio0 >>"$work/radios"
            continue
        fi
        if [ "$kind" = width ]; then
            [ -z "$width$mac$extra" ]
            case "$iface:$value" in
                radio0:11naht40|radio0:11naht80) width=${value#11naht} ;;
                *) exit 2 ;;
            esac
            printf '%s\n' radio0 >>"$work/radios"
            continue
        fi
        if [ "$kind" = channel ]; then
            [ -z "$mac$extra" ]
            case "$iface:$value" in
                radio0:36|radio0:44) [ -z "$channel" ]; channel=$value ;;
                radio1:auto|radio1:1|radio1:6|radio1:11) [ -z "$channel24" ]; channel24=$value ;;
                *) exit 2 ;;
            esac
            printf '%s\n' "$iface" >>"$work/radios"
            continue
        fi
        case "$iface" in phy[01]-ap[0-9]) ;; *) exit 2 ;; esac
        awk -v i="$iface" '$1==i {n++} END {exit n!=1}' "$work/interfaces"
        case "$kind:$value:$extra" in
            multicast:[01]:)
                [ -z "$mac" ]
                printf '%s %s\n' "$iface" "$value" >>"$work/multicast"
                printf 'radio%s\n' "$(printf '%s' "$iface" | cut -c4)" >>"$work/radios"
                ;;
            lock:add:|lock:remove:)
                printf '%s %s %s\n' "$iface" "$value" "$mac" >>"$work/acl"
                ;;
            *) exit 2 ;;
        esac
    done
    [ -n "$channel$channel24$width$power$rssi5$rssi24$port_profile" ] || [ -s "$work/multicast" ]
    if [ -n "$channel24" ]; then
        [ "$(uci get wireless.radio1.htmode)" = HT20 ]
        if [ "$channel24" != auto ]; then
            iw phy phy1 channels | awk -v ch="$channel24" '
                /MHz \[/ {selected=$4=="["ch"]"; found+=selected}
                selected && tolower($0) ~ /disabled|radar|no ir/ {bad=1}
                END {exit !(found==1 && !bad)}'
        fi
    fi
    if [ -n "$channel" ]; then
        case "$(uci get wireless.radio0.htmode)" in VHT40|VHT80) ;; *) exit 2 ;; esac
        iw phy phy0 channels | awk -v ch="$channel" '
            /MHz \[/ {selected=$4=="["ch"]"; found+=selected}
            selected && tolower($0) ~ /disabled|radar|no ir/ {bad=1}
            END {exit !(found==1 && !bad)}'
    fi
    : >"$work/multicast-live"
    sort -u "$work/radios" -o "$work/radios"
    ledger=/etc/unicube/client-locks
    [ -f "$ledger" ] && [ ! -L "$ledger" ]
    cp -p "$ledger" "$work/locks.original"
    stage=multicast-stage
    : >"$work/acl-prior"
    while read -r iface action mac; do
        prior=$(UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" status "$mac")
        printf '%s %s %s\n' "$iface" "$prior" "$mac" >>"$work/acl-prior"
    done <"$work/acl"
    dirty=1
    if [ -n "$channel" ]; then uci set "wireless.radio0.channel=$channel"; fi
    if [ -n "$width" ]; then uci set "wireless.radio0.htmode=VHT$width"; fi
    case "$power" in
        auto) uci -q delete wireless.radio0.txpower || : ;;
        12) uci set wireless.radio0.txpower=12 ;;
    esac
    if [ -n "$channel24" ]; then uci set "wireless.radio1.channel=$channel24"; fi
    for target in "0:$rssi5" "1:$rssi24"; do
        radio=${target%:*}
        threshold=${target#*:}
        case "$threshold" in
            '') ;;
            0) uci -q delete "wireless.radio$radio.rssi_reject_assoc_rssi" || : ;;
            *) uci set "wireless.radio$radio.rssi_reject_assoc_rssi=$threshold" ;;
        esac
    done
    while read -r iface value; do
        radio="radio$(printf '%s' "$iface" | cut -c4)"
        ssid=$(awk -v i="$iface" '$1==i {print substr($0,length($1)+2)}' "$work/interfaces")
        section=''
        for item in $(uci -q show wireless | sed -n 's/^wireless\.\([a-zA-Z0-9_]*\)=wifi-iface$/\1/p'); do
            [ "$(uci -q get "wireless.$item.device" || :)" = "$radio" ] || continue
            [ "$(uci -q get "wireless.$item.ssid" || :)" = "$ssid" ] || continue
            [ -z "$section" ]
            section=$item
        done
        [ -n "$section" ]
        isolated=$(uci -q get "wireless.$section.isolate" || printf 0)
        uci set "wireless.$section.multicast_to_unicast=$value"
        printf '%s %s %s\n' "$iface" "$value" "$isolated" >>"$work/multicast-live"
    done <"$work/multicast"
    stage=multicast-reload
    restart
    wait_live "$work/interfaces" "$work/old-live"
    stage=multicast-verify
    for target in "0:$rssi5" "1:$rssi24"; do
        radio=${target%:*}
        threshold=${target#*:}
        [ -n "$threshold" ] || continue
        [ "$(uci -q get "wireless.radio$radio.rssi_reject_assoc_rssi" || printf 0)" = "$threshold" ]
        awk -v threshold="$threshold" '
            /^bss=/ { exit }
            /^interface=/ { interface=1 }
            /^rssi_reject_assoc_rssi=/ {
                seen++
                if ($0 != "rssi_reject_assoc_rssi=" threshold) invalid=1
            }
            END { exit (!interface || invalid || seen > 1 || (!seen && threshold != "0")) }
        ' "/var/run/hostapd-phy$radio.conf"
    done
    if [ -n "$power" ]; then
        [ "$(uci -q get wireless.radio0.txpower || :)" = "${power#auto}" ]
        iw dev | awk -v power="$power" '
            $1=="Interface" {selected=$2 ~ /^phy0-ap[0-9]+$/; expected+=selected}
            selected && $1=="txpower" {seen++; if (power=="auto" ? $2<=0 : $2!=power) bad=1}
            END {exit !(expected && seen==expected && !bad)}'
    fi
    if [ -n "$channel$width" ]; then
        iw dev | awk -v ch="$channel" -v width="$width" '
            $1=="Interface" {selected=$2 ~ /^phy0-ap[0-9]+$/}
            selected && $1=="channel" {found++; if ((ch!="" && $2!=ch) || (width!="" && $6!=width)) bad=1}
            END {exit !(found && !bad)}'
    fi
    if [ -n "$channel24" ]; then
        [ "$(uci get wireless.radio1.channel)" = "$channel24" ]
        iw dev | awk -v ch="$channel24" '
            $1=="Interface" {selected=$2 ~ /^phy1-ap[0-9]+$/}
            selected && $1=="channel" {found++; if (ch!="auto" && $2!=ch) bad=1}
            END {exit !(found && !bad)}'
    fi
    while read -r iface value isolated; do
        awk -F= -v i="$iface" -v v="$value" -v iso="$isolated" '
            $1=="interface" || $1=="bss" {active=$2==i; found+=active}
            active && $1=="multicast_to_unicast" {m=$2}
            active && $1=="ap_isolate" {a=$2}
            END {exit !(found==1 && m+0==v && a+0==iso)}
        ' "/var/run/hostapd-${iface%-ap*}.conf"
    done <"$work/multicast-live"
    replay_5g_beacons
    apply_isolation "$work/interfaces"
    apply_steering "$work/interfaces"
    replay_existing_locks
    restore_pilot
    stage=multicast-acl
    while read -r iface action mac; do
        UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" "$action" "$mac"
    done <"$work/acl"
    awk 'FILENAME==ARGV[1] {replace[$1 FS $3]=1; next} !(($1 FS $3) in replace)' \
        "$work/acl" "$ledger" >"$work/locks.next"
    cat "$work/acl" >>"$work/locks.next"
    cp -p "$work/locks.next" "$ledger.unicube-new"
    mv -f "$ledger.unicube-new" "$ledger"
    while read -r iface action mac; do
        [ "$(UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" status "$mac")" = "$action" ]
    done <"$work/acl"
    "$attest" --attest-lock-wlans
    uci commit wireless
    cp -p /etc/config/wireless "$root/candidate/wireless"
    if [ -n "$lock_snapshot" ]; then
        touch "$work/lock-config-replaced"
        mv -f "$lock_snapshot" "$lock_config"
    fi
    if [ -n "$port_profile" ]; then
        stage=port-profile-commit
        [ -n "$snapshot" ]
        UNICUBE_PORT_LOCK_HELD=1 UNICUBE_PORT_SNAPSHOT="$snapshot" \
            "$lib/port-profiles.sh" apply "$port_profile"
    else
        [ -z "$snapshot" ] || mv -f "$snapshot" /etc/unicube/wlan-edit-config
    fi
    dirty=0
    exit 0
fi
if [ "$operation" = create ]; then
    IFS= read -r create_count
    case "$create_count" in [1-8]) ;; *) exit 2 ;; esac
    : >"$work/created"
    : >"$work/sections"
    : >"$work/create.batch"
    for item in $(seq 1 "$create_count"); do
        stage="creation preflight for BSS $item of $create_count"
        stage_creation
    done
    if IFS= read -r unexpected; then exit 2; fi
    sort -u "$work/radios" >"$work/sorted"
    mv "$work/sorted" "$work/radios"
    stage=staging
    dirty=1
    uci batch <"$work/create.batch" >/dev/null
elif [ "$operation" = remove ]; then
    : >"$work/remove.batch"
    : >"$work/removed-ifaces"
    : >"$work/remove-acl"
    while IFS='|' read -r band section ssid; do
        if [ "$band" = acl ] && [ -z "$section$ssid" ]; then
            cat >"$work/remove-acl"
            break
        fi
        case "$section" in uc_*_[25]) ;; *) exit 2 ;; esac
        case "$section" in *[!a-zA-Z0-9_]*) exit 2 ;; esac
        case "$band:$section" in 2g:*_2) radio=radio1 ;; 5g:*_5) radio=radio0 ;; *) exit 2 ;; esac
        [ "$(uci -q get "wireless.$radio.band")" = "$band" ]
        if [ -n "$pilot_name" ] && [ "$band:$ssid" = "2g:$pilot_name" ] &&
           ! uci -q get "wireless.$section" >/dev/null; then
            stage="legacy pilot identity"
            [ "$remove_pilot" = 0 ] && [ "$pilot_active" = 1 ]
            [ -f "$pilot" ] && [ ! -L "$pilot" ]
            grep -Fxq 'interface=uc-test1' "$pilot"
            grep -Fxq "ssid=$pilot_name" "$pilot"
            iw dev uc-test1 info | sed -n 's/^[[:space:]]*ssid //p' | grep -Fxq "$pilot_name"
            printf "%s\n" uc-test1 >>"$work/removed-ifaces"
            remove_pilot=1
            continue
        fi
        [ "$(uci -q get "wireless.$section")" = wifi-iface ]
        [ "$(uci -q get "wireless.$section.device")" = "$radio" ]
        case "$(uci -q get "wireless.$section.network")" in
            lan) ;;
            ucv*) wlan_bridge_member "$(uci -q get "wireless.$section.ifname")" ;;
            *) exit 2 ;;
        esac
        [ "$(uci -q get "wireless.$section.ssid")" = "$ssid" ]
        iface=$(awk -v phy="phy${radio#radio}-ap" -v ssid="$ssid" '
            index($1,phy)==1 && substr($0,length($1)+2)==ssid {print $1}' "$work/expected")
        case "$iface" in phy[01]-ap[0-7]) ;; *) exit 2 ;; esac
        printf '%s\n' "$iface" >>"$work/removed-ifaces"
        awk -v iface="$iface" '$1!=iface' "$work/expected" >"$work/new"
        mv "$work/new" "$work/expected"
        printf 'delete wireless.%s\n' "$section" >>"$work/remove.batch"
        printf '%s\n' "$radio" >>"$work/radios"
    done
    { [ -s "$work/remove.batch" ] || [ "$remove_pilot" = 1 ]; } &&
        [ -s "$work/expected" ]
    sort -u "$work/radios" >"$work/sorted"
    mv "$work/sorted" "$work/radios"
    # OpenWrt advances its automatic index even for explicitly named BSSes.
    # Pin any affected managed survivor to its live name before removing a slot.
    while read -r radio; do
        phy="phy${radio#radio}-ap"
        awk -v phy="$phy" '
            index($1,phy)==1 {if (FNR==NR) old++; else kept++}
            END {exit (!kept || kept>=old)}
        ' "$work/interfaces" "$work/expected" || exit 2
        awk -v phy="$phy" '
            FNR==NR {if (index($1,phy)==1) ifaces[$1]=++old; next}
            index($1,phy)==1 {
                if (ifaces[$1]!=++kept) print
            }
        ' "$work/interfaces" "$work/expected" >"$work/pin"
        while read -r iface ssid; do
            section=''
            for candidate in $(uci -q show wireless | sed -n 's/^wireless\.\(uc_[a-zA-Z0-9_]*_[25]\)=wifi-iface$/\1/p'); do
                [ "$(uci -q get "wireless.$candidate.device")" = "$radio" ] || continue
                [ "$(uci -q get "wireless.$candidate.ssid")" = "$ssid" ] || continue
                [ -z "$section" ] || exit 2
                section=$candidate
            done
            [ -n "$section" ] || exit 2
            existing=$(uci -q get "wireless.$section.ifname" || :)
            case "$existing" in
                '') printf "set wireless.%s.ifname='%s'\n" "$section" "$iface" >>"$work/remove.batch" ;;
                "$iface") ;;
                *) exit 2 ;;
            esac
        done <"$work/pin"
    done <"$work/radios"
    if [ -s "$work/remove-acl" ]; then
        [ -f /etc/unicube/client-locks ] && [ ! -L /etc/unicube/client-locks ]
        awk 'NF!=3 || seen[$1 FS $3]++ {exit 1}' "$work/remove-acl"
        : >"$work/acl-prior"
        while read -r iface action mac; do
            case "$iface:$action" in phy[01]-ap[0-7]:add|phy[01]-ap[0-7]:remove) ;; *) exit 2 ;; esac
            grep -Eq "^$iface " "$work/expected"
            printf '%s\n' "$mac" | grep -Eq '^[0-9a-f][02468ace](:[0-9a-f]{2}){5}$'
            prior=$(UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" status "$mac")
            stored=$(UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" file-status "$mac")
            [ "$prior" = "$stored" ] && [ "$prior" != "$action" ]
            printf '%s %s %s\n' "$iface" "$prior" "$mac" >>"$work/acl-prior"
        done <"$work/remove-acl"
    fi
    stage=staging
    dirty=1
    if [ -s "$work/remove.batch" ]; then
        uci batch <"$work/remove.batch" >/dev/null
    fi
    if [ "$remove_pilot" = 1 ]; then
        stage="legacy pilot removal"
        ubus -t 5 call hostapd config_remove '{"iface":"uc-test1"}' >/dev/null
        [ ! -e /sys/class/net/uc-test1 ]
    fi
else
    : >"$work/changes"
    while IFS='|' read -r band old mode pmf next next_mode next_pmf isolation_id isolation radius_change steering next_beacon; do
        stage="edit plan band and PMF"
        case "$band" in 2g|5g) ;; *) exit 2 ;; esac
        case "$pmf:$next_pmf" in [012]:[012]) ;; *) exit 2 ;; esac
        stage="edit isolation record on $band"
        if [ -n "$isolation_id" ]; then
            case "$isolation_id:$isolation" in *[!0-9a-fA-F:]*|*:*:*) exit 2 ;; *:[01]) ;; *) exit 2 ;; esac
            [ "${#isolation_id}" -le 24 ]
        fi
        case "$steering:$band" in :2g|:5g|0:2g|1:2g) ;; *) exit 2 ;; esac
        if [ "$steering" = 1 ] && [ ! -x "$lib/usteerd" ]; then
            stage="steering daemon availability"
            exit 1
        fi
        stage="edit SSID fields on $band"
        for ssid in "$old" "$next"; do
            case "$ssid" in ''|*[!a-zA-Z0-9\ -]*) exit 2 ;; esac
            [ "${#ssid}" -le 32 ]
        done
        stage="edit radio mapping on $band"
        radio=''
        for device in radio0 radio1; do
            [ "$(uci -q get "wireless.$device.band")" != "$band" ] || radio=$device
        done
        [ -n "$radio" ]
        case "$next_beacon" in
            ''|-1) next_beacon=-1 ;;
            0|6000|12000)
                supports_bss_beacon_rate
                if [ "$band" = 5g ]; then
                    grep -Fq "append('bss_min_data_rate'," /usr/share/ucode/wifi/ap.uc
                    grep -aq bss_min_data_rate /usr/sbin/wpad
                fi ;;
            *) exit 2 ;;
        esac
        if [ -n "$pilot_name" ] && [ "$band:$old:$next" = "2g:$pilot_name:$pilot_name" ] &&
           [ "$next_beacon" != -1 ]; then
            stage="edit temporary Options Pilot beacon"
            [ "$mode:$pmf" = "$next_mode:$next_pmf" ]
            [ -z "$isolation_id$steering" ] && [ "$radius_change" = 0 ]
            stage_pilot_beacon "$next_beacon"
            continue
        fi
        stage="edit UCI section on $band"
        section=''
        for item in $(uci -q show wireless | sed -n 's/^wireless\.\([a-zA-Z0-9_]*\)=wifi-iface$/\1/p'); do
            [ "$(uci -q get "wireless.$item.device")" = "$radio" ] || continue
            [ "$(uci -q get "wireless.$item.ssid")" = "$old" ] || continue
            [ -z "$section" ]
            section=$item
        done
        [ -n "$section" ]
        stage="edit network on $band"
        case "$(uci -q get "wireless.$section.network")" in
            lan) ;;
            ucv*) wlan_bridge_member "$(uci -q get "wireless.$section.ifname")" ;;
            *) exit 2 ;;
        esac
        stage="edit saved encryption on $band"
        mode_values "$mode" "$pmf"
        [ "$(uci -q get "wireless.$section.encryption")" = "$encryption" ]
        stage="edit saved PMF on $band"
        [ "$(uci -q get "wireless.$section.ieee80211w" || printf 0)" = "$pmf" ]
        stage="edit live BSS mapping on $band"
        iface=$(awk -v phy="phy${radio#radio}-ap" -v ssid="$old" '
            index($1,phy)==1 && substr($0,length($1)+2)==ssid {print $1}' "$work/interfaces")
        case "$iface" in phy[01]-ap[0-9]) ;; *) exit 2 ;; esac
        grep -Fq "$iface|" "$work/live" && exit 2
        stage="edit authentication dependencies on $band"
        case "$mode:$next_mode" in
            eap*:eap*)
                verify_enterprise_config "$iface" "/var/run/hostapd-${iface%-ap*}.conf" 1 \
                    >"$work/radius.$iface"
                grep -q '^auth_server_addr=' "$work/radius.$iface"
                if [ "$radius_change" = 1 ]; then
                    cp "$work/radius.$iface" "$work/old-radius.$iface"
                    sed -n '1p' "$work/old-radius.$iface" >"$work/radius.$iface"
                    {
                        stage_radius_group auth replace || exit 1
                        stage_radius_group acct replace || exit 1
                    } >>"$work/radius-edit.batch"
                fi
                ;;
            eap*:*|*:eap*) exit 2 ;;
        esac
        printf '%s|%s|%s\n' "$iface" "$mode" "$pmf" >>"$work/old-live"
        printf '%s|%s|%s\n' "$iface" "$next_mode" "$next_pmf" >>"$work/live"
        mode_values "$next_mode" "$next_pmf"
        printf '%s|%s|%s|%s|%s|%s|%s|%s|%s\n' "$section" "$next" "$encryption" "$next_pmf" "$isolation_id" "$isolation" "$iface" "$steering" "$next_beacon" >>"$work/changes"
        printf '%s\n' "$radio" >>"$work/radios"
        awk -v iface="$iface" -v ssid="$next" '$1==iface {$0=iface " " ssid} {print}' "$work/expected" >"$work/new"
        mv "$work/new" "$work/expected"
    done
    [ -s "$work/changes" ] || [ -f "$work/pilot.next" ]
    sort -u "$work/radios" >"$work/sorted"
    mv "$work/sorted" "$work/radios"
    stage=edit-live-preflight
    live "$work/interfaces" "$work/old-live" || { stage=${live_failure:-$stage}; exit 1; }
    stage=staging
    dirty=1
    while IFS='|' read -r section next encryption pmf isolation_id isolation iface steering next_beacon; do
        uci set "wireless.$section.ssid=$next"
        uci set "wireless.$section.encryption=$encryption"
        uci set "wireless.$section.ieee80211w=$pmf"
        case "$next_beacon" in
            0) uci -q delete "wireless.$section.bss_beacon_rate" || : ;;
            6000|12000) uci set "wireless.$section.bss_beacon_rate=$((next_beacon / 100))" ;;
        esac
        if [ "$next_beacon" != -1 ]; then
            printf '%s %s\n' "$iface" "$((next_beacon / 100))" >>"$work/beacon-edits"
        fi
        case "$steering" in
            1) uci set "wireless.$section.unicube_steering=1" ;;
            0) uci -q delete "wireless.$section.unicube_steering" || : ;;
        esac
        if [ -n "$isolation_id" ]; then
            uci set "wireless.$section.isolate=$isolation"
            if [ "$isolation" = 1 ]; then
                uci set "wireless.$section.unicube_isolation=$isolation_id"
            else
                uci -q delete "wireless.$section.unicube_isolation" || :
            fi
            printf '%s %s\n' "$iface" "$isolation" >>"$work/isolation-edits"
        fi
    done <"$work/changes"
    install_pilot_beacon
    if [ -f "$work/radius-edit.batch" ]; then uci batch <"$work/radius-edit.batch" >/dev/null; fi
fi
stage=shared-radio-rates
apply_shared_rates
stage=tagged-wlan-guards
wlan_vlan_guards
stage=radio-reload
restart
stage=live-inventory-and-security
wait_live "$work/expected" "$work/live"
verify_edited_radius || { stage=${live_failure:-RADIUS verification}; exit 1; }
if [ "$operation" = create ]; then
    while IFS='|' read -r iface rrm transition hidden uapsd dtim eapol rekey data_rate beacon_rate management_rate cck pureg beacon_override vid; do
        if [ "$vid" != 0 ]; then
            stage="live VLAN $vid membership on $iface"
            wlan_vlan_ready "$vid" && [ -L "/sys/class/net/br-ucv$vid/brif/$iface" ] || exit 1
        fi
        stage="live options on $iface"
        if [ -f "$work/radius.$iface" ]; then
            stage="live RADIUS settings on $iface"
            verify_enterprise_config "$iface" "/var/run/hostapd-${iface%-ap*}.conf" 1 \
                >"$work/radius.actual"
            cmp -s "$work/radius.$iface" "$work/radius.actual"
        fi
        radio_config="/var/run/hostapd-${iface%-ap*}.conf"
        deny_reply=$(hostapd_cli -i "$iface" deny_acl SHOW) || exit 1
        case "$deny_reply" in
            FAIL*|UNKNOWN*) printf 'UniCube WLAN ACL query failed on %s\n' "$iface" >&2; exit 1 ;;
        esac
        printf '%s\n' "$deny_reply" | awk 'length($1)==17 && $1 ~ /^[0-9a-f:]+$/ {print $1}' | sort >"$work/live-deny"
        if ! sort "$work/deny.$iface" | cmp -s - "$work/live-deny"; then
            printf 'UniCube WLAN deny list mismatch on %s\n' "$iface" >&2
            exit 1
        fi
        grep -Fxq "driver=nl80211" "$radio_config" && ! grep -q '^ieee80211d=1$' "$radio_config"
        radio_beacon=$beacon_rate
        if [ "$beacon_override" != 0 ]; then
            case "$iface" in phy1-*) verify_bss_beacon_rate "$iface" "$beacon_override" ;; esac
            radio_beacon=0
        fi
        if [ "${iface#phy0-}" != "$iface" ] && [ "$beacon_override" != 0 ] &&
            supports_5g_rate_preset; then
            verify_bss_beacon_rate "$iface" "$beacon_override"
        elif ! mismatch=$(verify_radio_rates "$radio_beacon" "$beacon_override"); then
            printf 'UniCube WLAN creation radio rate mismatch on %s: %s\n' "$iface" "$mismatch" >&2
            exit 1
        fi
        awk -F= -v iface="$iface" -v rrm="$rrm" -v transition="$transition" -v hidden="$hidden" -v uapsd="$uapsd" -v dtim="$dtim" -v eapol="$eapol" -v rekey="$rekey" '
            $1=="interface" || $1=="bss" {selected=$2==iface; found+=selected}
            selected && $1=="rrm_neighbor_report" {neighbor=$2}
            selected && $1=="rrm_beacon_report" {beacon=$2}
            selected && $1=="bss_transition" {bt=$2}
            selected && $1=="ignore_broadcast_ssid" {hide=$2}
            selected && $1=="uapsd_advertisement_enabled" {apsd=$2}
            selected && $1=="dtim_period" {dt=$2}
            selected && $1=="eapol_version" {ev=$2}
            selected && $1=="wpa_group_rekey" {rk=$2}
            END {
                if (found!=1) field="BSS"
                else if (rk=="" || rk!=rekey) field="wpa_group_rekey"
                else if (neighbor+0!=rrm) field="rrm_neighbor_report"
                else if (beacon+0!=rrm) field="rrm_beacon_report"
                else if (bt+0!=transition) field="bss_transition"
                else if (hide+0!=hidden) field="ignore_broadcast_ssid"
                else if (apsd+0!=uapsd) field="uapsd_advertisement_enabled"
                else if (dt!=dtim) field="dtim_period"
                else if (ev!=eapol) field="eapol_version"
                if (field!="") {
                    printf "UniCube WLAN live verification failed on %s: %s\n", iface, field > "/dev/stderr"
                    exit 1
                }
            }
        ' "/var/run/hostapd-${iface%-ap*}.conf"
    done <"$work/created"
fi
if [ -n "$shared_minimum" ] && [ "$shared_minimum" != 0 ]; then
    stage=live-shared-radio-rates
    radio_config=/var/run/hostapd-phy1.conf
    data_rate=$shared_minimum beacon_rate=0 management_rate=$shared_basic
    cck=$shared_legacy pureg=$((1 - shared_legacy))
    verify_radio_rates
fi
if [ -f "$work/beacon-edits" ]; then
    stage=live-beacon-rate
    while read -r iface rate; do
        radio_config="/var/run/hostapd-${iface%-ap*}.conf"
        case "$iface" in phy1-*) verify_bss_beacon_rate "$iface" "$rate" ;; esac
    done <"$work/beacon-edits"
fi
stage=live-5g-beacon-replay
replay_5g_beacons
stage=live-isolation
if [ -f "$work/isolation-edits" ]; then
    while read -r iface isolation; do
        verify_isolation "$iface" "$isolation"
    done <"$work/isolation-edits"
fi
apply_isolation "$work/expected"
stage=live-steering
apply_steering "$work/expected"
stage=client-lock-replay
if [ "$operation" = remove ]; then
    ledger=/etc/unicube/client-locks
    if [ -e "$ledger" ]; then
        [ -f "$ledger" ] && [ ! -L "$ledger" ]
        cp -p "$ledger" "$work/locks.original"
        awk 'FNR==NR {removed[$1]=1; next} !($1 in removed)' \
            "$work/removed-ifaces" "$work/locks.original" >"$work/locks.next"
        cp -p "$ledger" "$ledger.unicube-new"
        cat "$work/locks.next" >"$ledger.unicube-new"
        mv -f "$ledger.unicube-new" "$ledger"
    fi
fi
replay_existing_locks
if [ "$operation" = remove ] && [ -s "$work/remove-acl" ]; then
    stage=survivor-acl
    while read -r iface action mac; do
        UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" "$action" "$mac"
        [ "$(UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" status "$mac")" = "$action" ]
        [ "$(UNICUBE_LOCK_HELD=1 "$lib/lock-ap-live.sh" "$iface" file-status "$mac")" = "$action" ]
    done <"$work/remove-acl"
    awk 'FILENAME==ARGV[1] {replace[$1 FS $3]=1; next} !(($1 FS $3) in replace)' \
        "$work/remove-acl" "$ledger" >"$work/locks.next"
    cat "$work/remove-acl" >>"$work/locks.next"
    cp -p "$ledger" "$ledger.unicube-new"
    cat "$work/locks.next" >"$ledger.unicube-new"
    mv -f "$ledger.unicube-new" "$ledger"
fi
stage=pilot-restore
if [ "$remove_pilot" = 0 ]; then
    restore_pilot
else
    [ ! -e /sys/class/net/uc-test1 ]
fi
if [ -f "$work/pilot.rate" ]; then
    stage=live-pilot-beacon-rate
    radio_config=$pilot
    verify_bss_beacon_rate uc-test1 "$(cat "$work/pilot.rate")"
    [ "$(ubus -t 3 call hostapd.uc-test1 get_status | jsonfilter -e '@.status')" = ENABLED ]
fi
stage=commit
uci commit wireless
cp -p /etc/config/wireless "$root/candidate/wireless"
cp -p "$work/expected" "$root/interfaces"
"$attest" --attest-wlans
if [ -n "$port_profile" ]; then
    stage=port-profile-commit
    [ -n "$snapshot" ]
    UNICUBE_PORT_LOCK_HELD=1 UNICUBE_PORT_SNAPSHOT="$snapshot" \
        "$lib/port-profiles.sh" apply "$port_profile"
else
    [ -z "$snapshot" ] || mv -f "$snapshot" /etc/unicube/wlan-edit-config
fi
dirty=0
