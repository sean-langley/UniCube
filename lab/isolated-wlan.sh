#!/bin/sh
# Runtime-only AirCube pilot. The operator creates the isolated bridge first.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
dir=/tmp/unicube-pilot-wlan
bridge=br-uc-test
iface=uc-test0
service=unicube-pilot-rollback
state_dir=/etc/unicube-isolated-wlan
state_tool=$(dirname "$0")/wlan-state.sh

timer_running() {
    [ "$(ubus call service list '{"name":"unicube-pilot-rollback"}' |
        jsonfilter -e '@["unicube-pilot-rollback"].instances.timer.running')" = true ]
}

tagged_member() {
    local member="$1" vid
    case "$member" in eth0.*) ;; *) return 1 ;; esac
    vid=${member#eth0.}
    case "$vid" in ''|0*|*[!0-9]*) return 1 ;; esac
    [ "${#vid}" -le 4 ] && [ "$vid" -ge 3 ] && [ "$vid" -le 4094 ] &&
        [ -L "/sys/class/net/$bridge/brif/$member" ] &&
        awk -v member="$member" -v vid="$vid" '
            $1 == member && $2 == "VID:" && $3 == vid { id = 1 }
            $1 == "Device:" && $2 == "eth0" { parent = 1 }
            END { exit !(id && parent) }
        ' "/proc/net/vlan/$member" &&
        unnumbered "$member" && unnumbered "$bridge"
}

unnumbered() {
    local addresses
    addresses=$(ip -o addr show dev "$1") || return 1
    ! printf '%s\n' "$addresses" | grep -Eq ' inet6? '
}

five_ghz_channel() {
    iw dev "$1" info | grep -Fq 'channel 36 (5180 MHz), width: 80 MHz, center1: 5210 MHz'
}

healthy() {
    local members="$iface" member
    if [ -f "$dir/tagged-member" ]; then
        IFS= read -r member < "$dir/tagged-member" && tagged_member "$member" || return 1
        members=$(printf '%s\n' "$iface" "$member" | sort)
    fi
    if [ -f "$dir/five-ghz" ]; then
        five_ghz_channel phy0-ap0 && five_ghz_channel "$iface" || return 1
    fi
    [ -f "$dir/route" ] &&
        [ "$(cat "$dir/route")" = "$(ip -4 route show default)" ] &&
        [ "$(ls -A "/sys/class/net/$bridge/brif")" = "$members" ] &&
        [ "$(ubus call "hostapd.$iface" get_status | jsonfilter -e '@.status')" = ENABLED ]
}

promote() {
    [ ! -e "$dir/tagged-member" ] && [ ! -e "$dir/five-ghz" ] &&
        [ -f "$dir/lease-active" ] && [ ! -e "$dir/stop" ] &&
        [ ! -e "$dir/expiring" ] && timer_running && healthy || return 1
    # The watchdog confirms promotion before the state is saved.
    : > "$dir/committed"
    for i in 1 2 3 4; do
        [ ! -e "$dir/durable-active" ] || return 0
        sleep 1
    done
    [ -e "$dir/durable-active" ]
}

umask 077
tagged=
five_ghz=0
if [ "$#" -eq 1 ] && [ "$1" = --5ghz ]; then
    five_ghz=1
    shift
fi
if [ "${1:-}" = --tagged-bridge ]; then
    [ "$#" -eq 2 ] && [ -n "$2" ] || exit 1
    tagged=$2
    shift 2
fi
if [ "$#" -gt 0 ]; then
    [ "$#" -eq 1 ]
    case "$1" in
        --confirm)
            [ -f "$dir/ready" ] && [ ! -e "$dir/stop" ] &&
                [ ! -e "$dir/expiring" ] && timer_running && healthy || exit 1
            : > "$dir/confirm"
            for i in 1 2 3; do
                [ ! -f "$dir/lease-active" ] || exit 0
                sleep 1
            done
            [ -f "$dir/lease-active" ]
            ;;
        --commit)
            [ ! -e "$dir/tagged-member" ] && [ ! -e "$dir/five-ghz" ] &&
                [ -f "$dir/lease-active" ] && [ ! -e "$dir/stop" ] &&
                [ ! -e "$dir/expiring" ] && timer_running && healthy || exit 1
            ssid=$(sed -n 's/^ssid=//p' "$dir/test.conf")
            key=$(sed -n 's/^wpa_passphrase=//p; s/^wpa_psk=//p' "$dir/test.conf")
            if ! promote || ! printf '%s\n%s\n' "$ssid" "$key" | "$state_tool" save "$state_dir"; then
                [ ! -d "$dir" ] || : > "$dir/stop"
                exit 1
            fi
            unset key
            ;;
        --restore)
            record=$("$state_tool" load "$state_dir")
            printf '%s\n' "$record" | "$0"
            unset record
            if ! "$0" --confirm || ! promote; then
                [ ! -d "$dir" ] || : > "$dir/stop"
                exit 1
            fi
            ;;
        --attest|--attest-5ghz)
            if [ "$1" = --attest-5ghz ]; then
                [ -f "$dir/five-ghz" ] && [ -f "$dir/lease-active" ] || exit 1
            else
                [ ! -e "$dir/five-ghz" ] && [ -f "$dir/durable-active" ] || exit 1
            fi
            [ ! -e "$dir/stop" ] &&
                [ ! -e "$dir/expiring" ] && timer_running && healthy || exit 1
            IFS= read -r ssid
            IFS= read -r key
            if [ ! -f "$dir/five-ghz" ]; then
                saved=$("$state_tool" load "$state_dir")
                [ "$(printf '%s\n%s' "$ssid" "$key")" = "$saved" ] || exit 1
            fi
            [ "$ssid" = "$(sed -n 's/^ssid=//p' "$dir/test.conf")" ] || exit 1
            [ "$key" = "$(sed -n 's/^wpa_passphrase=//p; s/^wpa_psk=//p' "$dir/test.conf")" ] || exit 1
            [ "$ssid" = "$(iw dev "$iface" info | sed -n 's/^[[:space:]]*ssid //p')" ] || exit 1
            ;;
        --stop)
            [ -d "$dir" ] && timer_running || exit 1
            : > "$dir/stop"
            ;;
        *) exit 2 ;;
    esac
    exit
fi

IFS= read -r ssid
IFS= read -r key
[ "${#ssid}" -le 32 ]
case "$ssid" in ''|*[!a-zA-Z0-9\ -]*) exit 1;; esac
[ "${#key}" -ge 8 ] && [ "${#key}" -le 64 ] || exit 1
case "$key" in *[![:print:]]*) exit 1;; esac
key_option=wpa_passphrase
if [ "${#key}" -eq 64 ]; then
    case "$key" in *[!0-9a-fA-F]*) exit 1;; esac
    key_option=wpa_psk
fi

[ "$(cat /tmp/sysinfo/board_name)" = ubnt,aircube-ac ]
[ -d "/sys/class/net/$bridge/bridge" ]
[ "$(ls -A "/sys/class/net/$bridge/brif")" = "$tagged" ]
[ -z "$tagged" ] || tagged_member "$tagged"
unnumbered "$bridge"
[ ! -e "/sys/class/net/$iface" ]
phy=phy1
radio_config='hw_mode=g
channel=1'
if [ "$five_ghz" = 1 ]; then
    five_ghz_channel phy0-ap0
    phy=phy0
    radio_config='hw_mode=a
channel=36
ieee80211n=1
ht_capab=[HT40+]
ieee80211ac=1
vht_oper_chwidth=1
vht_oper_centr_freq_seg0_idx=42'
else
    iw dev phy1-ap0 info | grep -q 'channel 1 (2412 MHz)'
fi
umask 077
mkdir "$dir"
armed=0
failed() {
    if [ "$armed" = 0 ]; then
        rm -f "$dir/test.conf" "$dir/rollback.sh" "$dir/route" "$dir/tagged-member" "$dir/five-ghz"
        rmdir "$dir" || true
    fi
}
trap failed EXIT

route=$(ip -4 route show default)
case "$route " in *' dev br-lan '*) ;; *) exit 1;; esac
printf '%s\n' "$route" > "$dir/route"
if [ -n "$tagged" ]; then
    printf '%s\n' "$tagged" > "$dir/tagged-member"
fi
[ "$five_ghz" = 0 ] || : > "$dir/five-ghz"
cat > "$dir/test.conf" <<CONFIG
interface=$iface
driver=nl80211
ctrl_interface=/var/run/hostapd
$radio_config
ssid=$ssid
bridge=$bridge
auth_algs=1
wpa=2
wpa_key_mgmt=WPA-PSK
rsn_pairwise=CCMP
$key_option=$key
ap_isolate=1
CONFIG
unset key
chgrp network "$dir" "$dir/test.conf"
chmod 750 "$dir"
chmod 640 "$dir/test.conf"
cat > "$dir/rollback.sh" <<'ROLLBACK'
#!/bin/sh
set -eu
dir=/tmp/unicube-pilot-wlan
finish() {
    : > "$dir/expiring"
    ubus call hostapd config_remove '{"iface":"uc-test0"}' >/dev/null 2>&1 || true
    if [ -e /sys/class/net/uc-test0 ]; then
        sleep 1
        ubus call hostapd config_remove '{"iface":"uc-test0"}' >/dev/null 2>&1 || true
    fi
    rm -f "$dir/test.conf" "$dir/rollback.sh" "$dir/route" "$dir/ready" \
        "$dir/confirm" "$dir/stop" "$dir/lease-active" "$dir/expiring" \
        "$dir/committed" "$dir/durable-active" "$dir/tagged-member" "$dir/five-ghz"
    rmdir "$dir"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM
left=35
while [ "$left" -gt 0 ] && [ ! -e "$dir/stop" ]; do
    if [ -f "$dir/confirm" ] && [ ! -e "$dir/lease-active" ]; then
        : > "$dir/lease-active"
        left=180
    fi
    if [ -f "$dir/committed" ]; then
        : > "$dir/durable-active"
        while [ ! -e "$dir/stop" ]; do sleep 2; done
        break
    fi
    sleep 1
    left=$((left - 1))
done
ROLLBACK
ubus call service set '{"name":"unicube-pilot-rollback","instances":{"timer":{"command":["/bin/sh","/tmp/unicube-pilot-wlan/rollback.sh"]}}}'
armed=1
timer_running
ubus call hostapd config_add "{\"iface\":\"$phy\",\"config\":\"$dir/test.conf\"}" >/dev/null
for i in 1 2 3 4 5; do
    [ ! -L "/sys/class/net/$bridge/brif/$iface" ] || break
    sleep 1
done
healthy
: > "$dir/ready"
