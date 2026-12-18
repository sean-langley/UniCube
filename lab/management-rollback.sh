#!/bin/sh
# Commit a trial after the same configuration arrives over authenticated inform.
set -eu
umask 077
state=/tmp/unicube-management
network=/etc/config/network
snapshot=/etc/unicube/wlan-edit-config
protected=/etc/unicube/wireless-cutover/protected.sha
helper=/usr/libexec/unicube-lab/attest-five-wlans.sh
port_helper=/usr/libexec/unicube-lab/port-profiles.sh
port_state=/etc/unicube/port-profiles
lock_state=/etc/unicube/client-locks
lock_helper=/usr/libexec/unicube-lab/lock-ap-live.sh
lock_batch=/usr/libexec/unicube-lab/lock-ap-state.sh

client_lock() {
    UNICUBE_LOCK_HELD=1 "$lock_helper" "$@"
}

lock_ledger_matches() {
    [ ! -L "$lock_state" ] || return 1
    if [ -f "$state/lock-ledger" ]; then
        [ -f "$lock_state" ] && cmp -s "$state/lock-ledger" "$lock_state"
    else
        [ -f "$state/lock-ledger-absent" ] && [ ! -e "$lock_state" ]
    fi
}

capture_lock_list() {
    client_lock "$1" list >"$state/unsorted-list" &&
        sort "$state/unsorted-list" >"$state/live-list" &&
        client_lock "$1" file-list >"$state/unsorted-list" &&
        sort "$state/unsorted-list" >"$state/file-list"
}

plan_acl_replay() {
    local iface=$1 list=$2
    [ -f "$state/lock-ledger" ] || return 1
    awk -v iface="$iface" '
        FILENAME == ARGV[1] { if ($1 == iface) decision[$3]=$2; next }
        FILENAME == ARGV[2] { prior[$1]++; next }
        { current[$1]++ }
        END {
            for (mac in prior) if (prior[mac] != current[mac]) {
                if (prior[mac] != 1 || current[mac] != 0 || decision[mac] != "add") exit 1
                print "add", mac
            }
            for (mac in current) if (current[mac] && current[mac] != prior[mac]) {
                if (current[mac] != 1 || prior[mac] != 0 || decision[mac] != "remove") exit 1
                print "remove", mac
            }
        }
    ' "$state/lock-ledger" "$state/$iface.$list.prior" "$state/$list-list" >"$state/$list-replay"
}

reconcile_generated_acl() {
    # netifd can regenerate the file while hostapd retains the effective ACL.
    local iface=$1 action mac
    plan_acl_replay "$iface" file || return 1
    # Verify all decisions against hostapd before modifying the generated file.
    while read -r action mac; do
        [ "$(client_lock "$iface" status "$mac")" = "$action" ] || return 1
    done <"$state/file-replay"
    while read -r action mac; do
        client_lock "$iface" "file-$action" "$mac" || return 1
    done <"$state/file-replay"
    capture_lock_list "$iface" &&
        cmp -s "$state/live-list" "$state/$iface.live.prior" &&
        cmp -s "$state/file-list" "$state/$iface.file.prior"
}

restore_acl_after_reload() {
    local iface=$1 action mac
    capture_lock_list "$iface" || return 1
    if ! cmp -s "$state/live-list" "$state/$iface.live.prior"; then
        # A restart can load the regenerated file into hostapd. Only replay
        # live differences also present in that file and explained by the
        # journaled ledger. Preserve independent changes to the live ACL.
        plan_acl_replay "$iface" live && plan_acl_replay "$iface" file || return 1
        while read -r action mac; do
            grep -Fxq "$action $mac" "$state/file-replay" || return 1
        done <"$state/live-replay"
        while read -r action mac; do
            client_lock "$iface" "$action" "$mac" || return 1
        done <"$state/live-replay"
        capture_lock_list "$iface" &&
            cmp -s "$state/live-list" "$state/$iface.live.prior" || return 1
    fi
    cmp -s "$state/file-list" "$state/$iface.file.prior" || reconcile_generated_acl "$iface"
}

apply_locks() {
    if ! lock_ledger_matches; then
        logger -t unicube 'Management lock confirmation found a changed lock ledger'
        return 1
    fi
    while read -r iface; do
        if ! restore_acl_after_reload "$iface"; then
            logger -t unicube "Management lock confirmation could not verify the original ACLs for $iface"
            return 1
        fi
    done <"$state/lock-interfaces"
    # A stale prior ACL must not be written back over a concurrent change.
    touch "$state/locks-attempted" || return 1
    set --
    while read -r iface action mac; do
        set -- "$@" "$iface" "$action" "$mac"
    done <"$state/locks"
    UNICUBE_MANAGEMENT_LOCK_HELD=1 "$lock_batch" batch "$@" || return 1
    while read -r iface; do
        capture_lock_list "$iface" &&
            cmp -s "$state/live-list" "$state/$iface.live.expected" &&
            cmp -s "$state/file-list" "$state/$iface.file.expected" || return 1
    done <"$state/lock-interfaces"
    "$helper" --attest-lock-wlans
}

port_profile() {
    UNICUBE_PORT_LOCK_HELD=1 "$port_helper" "$@"
}

reload_network() {
    ubus call network reload >/dev/null
}

restore_locks() {
    # The preceding network or radio restore can restart hostapd. Restore
    # the ACLs only once all their control sockets respond again.
    local remaining=25 pending iface action mac
    cp "$state/lock-interfaces" "$state/acl-restore-pending" || return 1
    while ! (
        while read -r iface; do
            capture_lock_list "$iface" || exit 1
        done <"$state/lock-interfaces"
    ); do
        [ "$remaining" -gt 0 ] || return 1
        remaining=$((remaining - 1))
        sleep 1
    done
    if [ -f "$state/locks-attempted" ]; then
        while read -r iface action mac; do
            client_lock "$iface" "$action" "$mac" || return 1
        done <"$state/prior-locks"
    fi
    # A responding socket can still see an ACL from the previous generation.
    # Allow a few passes for netifd and hostapd to finish converging.
    for pending in 3 2 1; do
        : >"$state/acl-restore-retry" || return 1
        while read -r iface; do
            if ! restore_acl_after_reload "$iface"; then
                printf '%s\n' "$iface" >>"$state/acl-restore-retry" || return 1
            fi
        done <"$state/acl-restore-pending"
        [ -s "$state/acl-restore-retry" ] || return 0
        mv "$state/acl-restore-retry" "$state/acl-restore-pending" || return 1
        [ "$pending" = 1 ] || sleep 1
    done
    while read -r iface; do
        logger -t unicube "Management rollback could not verify the original ACLs for $iface"
    done <"$state/acl-restore-pending"
    return 1
}

restore_trial() {
    restored=1
    uci -q revert network || restored=0
    cmp -s "$state/network" "$network" ||
        cp -p "$state/network" "$network" || restored=0
    cmp -s "$state/protected" "$protected" ||
        cp -p "$state/protected" "$protected" || restored=0
    reload_network || restored=0
    if [ -f "$state/ports-attempted" ]; then
        # The port helper attests the live BSSs. Let netifd finish the
        # network reload before starting the switch transaction.
        local remaining=30
        while ! "$helper" --attest-wlans; do
            [ "$remaining" -gt 0 ] || break
            remaining=$((remaining - 1))
            sleep 1
        done
        [ "$remaining" -gt 0 ] &&
            port_profile apply "$(cat "$state/prior-ports")" || restored=0
    fi
    if [ -f "$state/snapshot-restore" ]; then
        cp -p "$state/snapshot" "$snapshot.restore" &&
            mv -f "$snapshot.restore" "$snapshot" || restored=0
    elif [ -f "$state/snapshot-absent" ]; then
        rm -f "$snapshot" || restored=0
    fi
    prior=$(cat "$state/prior-channel" 2>/dev/null || :)
    if [ -n "$prior" ]; then
        apply_channel "$prior" || restored=0
    fi
    if [ -f "$state/locks-attempted" ]; then
        if [ -f "$state/lock-ledger-absent" ]; then
            rm -f "$lock_state" || restored=0
        else
            cp -p "$state/lock-ledger" "$lock_state.restore" &&
                mv -f "$lock_state.restore" "$lock_state" || restored=0
        fi
    fi
    if [ -f "$state/locks" ]; then
        # A reload can regenerate ACL files even when the trial expired
        # before its lock batch. Preserve any unexpected concurrent change.
        if [ "$restored" = 1 ]; then
            touch "$state/acl-recovery" || return 1
        fi
        if ! lock_ledger_matches || ! restore_locks; then
            restored=0
        fi
    fi
    [ "$restored" = 1 ] && touch "$state/rolled-back"
}

finish_acl_recovery() {
    # Retry only the unfinished ACL restoration. Repeating the network
    # reload would restart the radios and open the same failure window.
    [ -z "$(uci changes network)" ] &&
        cmp -s "$state/network" "$network" &&
        cmp -s "$state/protected" "$protected" &&
        lock_ledger_matches && restore_locks && touch "$state/rolled-back"
}

verify_source() {
    [ -n "$1" ] || return 1
    interface_status=$(ubus call network.interface.lan status) || return 1
    addresses=$(printf '%s\n' "$interface_status" |
        jsonfilter -e '@["ipv4-address"][*].address') || return 1
    printf '%s\n' "$addresses" | grep -Fxq "$1" || return 1
    [ "${2:-}" = dhcp ] || return 0
    # An old static address may still be present during netifd reload.
    [ "$(printf '%s\n' "$interface_status" | jsonfilter -e '@.proto')" = dhcp ] &&
        [ "$(printf '%s\n' "$interface_status" | jsonfilter -e '@.up')" = true ] &&
        [ "$(printf '%s\n' "$interface_status" | jsonfilter -e '@.pending')" = false ] &&
        verify_dhcp_gateway
}

verify_dhcp_gateway() {
    # A same-subnet inform also succeeds when DHCP supplies no default route.
    routes=$(ip -4 route show default dev br-lan) || return 1
    # iproute2 may omit the device when it is already a query filter.
    printf '%s\n' "$routes" | grep -Eq '^default via [0-9.]+( |$)'
}

apply_channel() {
    case "$1" in 36|44) ;; *) return 1 ;; esac
    case "$(uci get wireless.radio0.htmode)" in
        VHT40) mode=11naht40 ;;
        VHT80) mode=11naht80 ;;
        *) return 1 ;;
    esac
    case "$(uci -q get wireless.radio0.txpower || :)" in
        '') power=auto; dbm=0 ;;
        12) power=custom; dbm=12 ;;
        *) return 1 ;;
    esac
    UNICUBE_RADIO_LOCK_HELD=1 /usr/libexec/unicube-lab/radio5-apply.sh apply "$1" "$mode" "$power" "$dbm"
}

snapshot_digest() {
    case "$1" in "$snapshot".??????) ;; *) return 1 ;; esac
    [ -f "$1" ] && [ ! -L "$1" ] || return 1
    hash=$(sha256sum <"$1") || return 1
    printf '%s\n' "${hash%% *}"
}

prepare_snapshot_commit() {
    [ -n "$pending_snapshot" ] || return 0
    case "$pending_snapshot" in "$snapshot".??????) ;; *) return 1 ;; esac
    [ -f "$pending_snapshot" ] && [ ! -L "$pending_snapshot" ] || return 1
    [ ! -L "$snapshot" ] || return 1
    if [ ! -f "$state/snapshot-restore" ] && [ ! -f "$state/snapshot-absent" ]; then
        if [ -f "$snapshot" ]; then
            cp -p "$snapshot" "$state/snapshot" && touch "$state/snapshot-restore"
        elif [ ! -e "$snapshot" ]; then
            touch "$state/snapshot-absent"
        else
            return 1
        fi
    fi
}

commit_snapshot() {
    [ -z "$pending_snapshot" ] || mv -f "$pending_snapshot" "$snapshot"
}

valid_version() {
    ports=${UNICUBE_MANAGEMENT_PORTS:-}
    expected_ports=${UNICUBE_MANAGEMENT_EXPECTED_PORTS:-$ports}
    [ -z "$ports" ] || [ "$ports" = "$expected_ports" ] || return 1
    channel=${UNICUBE_MANAGEMENT_CHANNEL:-}
    case "$channel" in ''|36|44) ;; *) return 1 ;; esac
    version=${UNICUBE_CONFIG_VERSION:-}
    [ "${#version}" = 16 ] || return 1
    case "$version" in *[!0-9a-f]*) return 1 ;; esac
}
case "${1:-}" in
trial)
    valid_version
    [ "$#" = 2 ] && [ -f "$2" ] && [ "$(uci get network.lan.device)" = br-lan ]
    "$helper" --attest-wlans
    flock -x 9
    [ -z "$(uci changes network)" ]
    if [ -f "$state/rolled-back" ] && cmp -s "$2" "$state/candidate" &&
        [ "$(cat "$state/version" 2>/dev/null || :)" = "$version" ] &&
        [ "$(cat "$state/channel" 2>/dev/null || :)" = "$channel" ] &&
        [ "$(cat "$state/expected-ports" 2>/dev/null || :)" = "$expected_ports" ] &&
        [ "$(cat "$state/ports" 2>/dev/null || :)" = "$ports" ]; then
        exit 1
    fi
    if [ -d "$state" ] &&
        { [ -f "$state/confirmed" ] || [ -f "$state/rolled-back" ] ||
          [ ! -f "$state/token" ]; }; then
        rm -rf "$state"
    fi
    pending_snapshot=${UNICUBE_MANAGEMENT_SNAPSHOT:-}
    digest=
    if [ -n "$pending_snapshot" ]; then
        digest=$(snapshot_digest "$pending_snapshot") || exit 1
    fi
    mkdir -m 700 "$state"
    token=$(cat /proc/sys/kernel/random/uuid)
    cp -p "$network" "$state/network"
    cp -p "$protected" "$state/protected"
    cp -p "$2" "$state/candidate"
    printf '%s\n' "$version" >"$state/version"
    printf '%s\n' "$channel" >"$state/channel"
    if [ -n "$ports" ]; then
        prior_ports=-:-
        if [ -f "$port_state" ]; then prior_ports=$(cat "$port_state"); fi
        port_profile health "$prior_ports"
        printf '%s\n' "$prior_ports" >"$state/prior-ports"
        printf '%s\n' "$ports" >"$state/ports"
    fi
    if [ -n "$expected_ports" ]; then
        printf '%s\n' "$expected_ports" >"$state/expected-ports"
    fi
    if [ -n "$digest" ]; then
        printf '%s\n' "$digest" >"$state/snapshot-required"
    fi
    if [ -n "${UNICUBE_MANAGEMENT_LOCKS:-}" ]; then
        [ -n "$digest" ] && [ ! -L "$lock_state" ] || exit 1
        printf '%s' "$UNICUBE_MANAGEMENT_LOCKS" | LC_ALL=C sort >"$state/locks"
        if [ -f "$lock_state" ]; then
            cp -p "$lock_state" "$state/lock-ledger"
        elif [ ! -e "$lock_state" ]; then
            touch "$state/lock-ledger-absent"
        else
            exit 1
        fi
        while read -r iface action mac rest; do
            [ -z "$rest" ] || exit 1
            case "$action" in add|remove) ;; *) exit 1 ;; esac
            prior=$(client_lock "$iface" status "$mac")
            case "$prior" in add|remove) ;; *) exit 1 ;; esac
            generated=$(client_lock "$iface" file-status "$mac") || exit 1
            if [ "$prior" != "$generated" ]; then
                # A previous network transition may already have regenerated
                # this entry. Repair only a journaled override still effective
                # in hostapd, before recording the trial baseline.
                [ -f "$state/lock-ledger" ] &&
                    grep -Fxq "$iface $prior $mac" "$state/lock-ledger" &&
                    client_lock "$iface" "file-$prior" "$mac" || exit 1
            fi
            printf '%s %s %s\n' "$iface" "$prior" "$mac"
        done <"$state/locks" >"$state/prior-locks"
        awk '{print $1}' "$state/locks" | sort -u >"$state/lock-interfaces"
        [ -s "$state/lock-interfaces" ]
        while read -r iface; do
            case "$iface" in phy[01]-ap[0-9]|uc-test1) ;; *) exit 1 ;; esac
            capture_lock_list "$iface"
            for list in live file; do
                cp "$state/$list-list" "$state/$iface.$list.prior"
                awk -v iface="$iface" '
                    FILENAME==ARGV[1] {if ($1==iface) change[$3]=$2; next}
                    !($1 in change) {print $1}
                    END {for (mac in change) if (change[mac]=="add") print mac}
                ' "$state/locks" "$state/$list-list" >"$state/expected-list"
                sort "$state/expected-list" >"$state/$iface.$list.expected"
            done
        done <"$state/lock-interfaces"
    fi
    # Publish the token only after the rollback journal is complete.
    printf '%s\n' "$token" >"$state/token.next"
    mv "$state/token.next" "$state/token"
    # Keep the working boot configuration on disk until the new address is confirmed.
    (
        trap '' HUP
        sleep 90
        flock -x 9
        [ -f "$state/token" ] && [ "$(cat "$state/token")" = "$token" ] || exit 0
        [ ! -f "$state/confirmed" ] && [ ! -f "$state/rolled-back" ] || exit 0
        if [ -f "$state/acl-recovery" ]; then
            finish_acl_recovery || logger -t unicube 'Management ACL watchdog rollback still pending'
        else
            restore_trial || logger -t unicube 'Management network watchdog rollback failed'
        fi
    ) </dev/null >"$state/watchdog.log" 2>&1 9>>/tmp/unicube-management.lock &
    stage_network() {
        while IFS=' ' read -r verb value; do
            case "$verb" in
                delete) uci -q delete "$value" || true ;;
                set|add_list) uci "$verb" "$value" || return 1 ;;
                *) return 1 ;;
            esac
        done <"$state/candidate"
    }
    if ! stage_network; then
        restore_trial || logger -t unicube 'Management trial staging rollback failed'
        exit 1
    fi
    if ! reload_network; then
        restore_trial || logger -t unicube 'Management trial reload rollback failed'
        exit 1
    fi
    ;;
confirm)
    valid_version
    [ "$#" = 3 ] && [ -n "$3" ]
    flock -x 9
    [ ! -f "$state/rolled-back" ] && [ ! -f "$state/confirmed" ]
    if [ -f "$state/acl-recovery" ]; then
        finish_acl_recovery || logger -t unicube 'Management ACL rollback still pending'
        exit 1
    fi
    verify_source "$3"
    [ -f "$state/token" ] || exit 1
    trial_version=$(cat "$state/version")
    mismatch=
    cmp -s "$2" "$state/candidate" || mismatch="$mismatch network"
    [ "$(cat "$state/channel" 2>/dev/null || :)" = "$channel" ] || mismatch="$mismatch channel"
    [ "$(cat "$state/ports" 2>/dev/null || :)" = "$ports" ] || mismatch="$mismatch ports"
    [ "$(cat "$state/expected-ports" 2>/dev/null || :)" = "$expected_ports" ] ||
        mismatch="$mismatch expected-ports"
    [ "$trial_version" = "$version" ] || mismatch="$mismatch version"
    requested_locks=$(printf '%s' "${UNICUBE_MANAGEMENT_LOCKS:-}" | LC_ALL=C sort)
    [ "$(cat "$state/locks" 2>/dev/null || :)" = "$requested_locks" ] || mismatch="$mismatch locks"
    if [ -n "$mismatch" ]; then
        # A different authenticated request supersedes the pending trial.
        # Restore first and let the next inform start a fresh trial.
        logger -t unicube "Management trial $trial_version superseded by request $version (changed:$mismatch)"
        restore_trial || logger -t unicube 'Superseded management trial rollback failed'
        exit 1
    fi
    if [ -f "$state/confirming" ]; then
        # A previous process may have stopped after committing some fields.
        # Restore the journal before accepting another confirmation.
        logger -t unicube "Management trial $trial_version interrupted during confirmation"
        restore_trial || logger -t unicube 'Interrupted management confirmation rollback failed'
        exit 1
    fi
    mode=$(sed -n 's/^set network.lan.proto=//p' "$state/candidate")
    [ "$(uci get network.lan.proto)" = "$mode" ]
    if [ "$mode" = dhcp ]; then
        verify_source "$3" dhcp
    elif [ "$mode" = static ]; then
        expected=$(sed -n 's/^set network.lan.ipaddr=//p' "$state/candidate")
        [ "${expected%/*}" = "$3" ]
    fi
    "$helper" --attest-wlans
    if [ -n "$expected_ports" ] && [ -z "$ports" ]; then
        port_profile health "$expected_ports"
    fi
    if [ -n "$channel" ] && [ ! -f "$state/prior-channel" ]; then
        prior=$(uci get wireless.radio0.channel)
        case "$prior" in 36|44) ;; *) exit 1 ;; esac
        # Journal the previous channel before making either persistent change.
        printf '%s\n' "$prior" >"$state/prior-channel.next"
        mv "$state/prior-channel.next" "$state/prior-channel"
    fi
    pending_snapshot=${UNICUBE_MANAGEMENT_SNAPSHOT:-}
    if [ -f "$state/snapshot-required" ]; then
        if ! digest=$(snapshot_digest "$pending_snapshot") ||
           [ "$digest" != "$(cat "$state/snapshot-required")" ]; then
            logger -t unicube "Management confirmation snapshot did not match trial $trial_version"
            exit 1
        fi
    fi
    if ! { prepare_snapshot_commit &&
           touch "$state/confirming" &&
           uci commit network &&
           { sha256sum "$network" && awk '$2 != "/etc/config/network"' "$state/protected"; } >"$state/protected.next" &&
           cat "$state/protected.next" >"$protected" &&
           "$helper" --attest-wlans &&
           verify_source "$3" &&
           { [ -z "$channel" ] || apply_channel "$channel"; } &&
           { [ -z "$ports" ] ||
             { touch "$state/ports-attempted" && port_profile apply "$ports"; }; } &&
           { [ ! -f "$state/locks" ] || apply_locks; } &&
           { [ -z "$expected_ports" ] || port_profile health "$expected_ports"; } &&
           verify_source "$3" "$mode" &&
           commit_snapshot &&
           mv "$state/confirming" "$state/confirmed"; }; then
        restore_trial || logger -t unicube 'Management network rollback failed'
        exit 1
    fi
    ;;
recover)
    [ "$#" = 1 ]
    # Another helper or the watchdog may already be restoring the journal.
    flock -xn 9 || exit 0
    if [ -f "$state/token" ] && [ ! -f "$state/confirmed" ] &&
       [ ! -f "$state/rolled-back" ]; then
        if [ -f "$state/acl-recovery" ]; then
            finish_acl_recovery
        elif [ -f "$state/confirming" ]; then
            logger -t unicube "Recovering interrupted management trial $(cat "$state/version")"
            restore_trial
        fi
    fi
    ;;
status)
    for result in confirmed rolled-back; do
        if [ -f "$state/$result" ]; then echo "$result"; exit 0; fi
    done
    [ ! -f "$state/token" ] || echo pending
    ;;
health-dhcp|health-static)
    [ "$#" = 2 ]
    flock -x 9
    mode=${1#health-}
    [ -z "$(uci changes network)" ] &&
        [ "$(uci -q get network.lan.device)" = br-lan ] &&
        [ "$(uci -q get network.lan.proto)" = "$mode" ] &&
        verify_source "$2" "$mode"
    ;;
*) exit 2 ;;
esac 9>> /tmp/unicube-management.lock
