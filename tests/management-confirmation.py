"""Exercise management confirmation and its watchdog with isolated UCI state."""

import hashlib
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

SOURCE = Path(__file__).resolve().parents[1] / "lab" / "management-rollback.sh"
MOCK = r"""
flock() { :; }
mv() {
    case "$CASE:$*" in
        failed-snapshot:*snapshot.ABC123*) return 1 ;;
        failed-marker:*confirming*|failed-rollback-reload:*confirming*|ports-failed-marker:*confirming*|*-lock-*-failed-marker:*confirming*|*-lock-failed-marker:*confirming*|dhcp-lock-restore-drift:*confirming*) return 1 ;;
    esac
    command mv "$@"
}
sleep() {
    if [ "$CASE" = dhcp-lock-timeout ] || [ "$CASE" = dhcp-lock-timeout-live-reload ]; then
        if [ "$1" = 90 ]; then
            until [ -e "$LAB/trial-reloaded" ]; do command sleep 0.01; done
        else
            rm "$LAB/hostapd-starting"
        fi
        return 0
    fi
    if [ "$CASE:$1" = dhcp-lock-port-startup-recovery:1 ]; then
        rm "$LAB/hostapd-starting"
        touch "$LAB/waited-for-wlan"
        return 0
    fi
    if [ "$CASE:$1" = dhcp-lock-reload-failed-marker:1 ]; then
        rm "$LAB/hostapd-starting"
        return 0
    fi
    if [ "$1" = 1 ]; then
        return 0
    fi
    case "$CASE" in failed-stage|failed-trial-reload) return 0 ;; esac
    if [ "$CASE" = superseding-dns ] || [ "$CASE" = wrong-version ]; then
        until [ -e "$LAB/trial/confirmed" ]; do command sleep 0.01; done
        return 0
    fi
    # Model an interrupted confirmation after the persistent files changed.
    printf new >"$LAB/network"
    printf new-hash >"$LAB/protected"
    case "$CASE" in
    watchdog-radio|watchdog-snapshot|watchdog-first-snapshot)
        printf '36\n' >"$LAB/trial/prior-channel"
        printf 44 >"$LAB/radio"
        ;;
    esac
    case "$CASE" in
    watchdog-snapshot)
        cp "$LAB/snapshot" "$LAB/trial/snapshot"
        touch "$LAB/trial/snapshot-restore"
        printf 'new snapshot' >"$LAB/snapshot"
        ;;
    watchdog-first-snapshot)
        touch "$LAB/trial/snapshot-absent"
        printf 'new snapshot' >"$LAB/snapshot"
        ;;
    esac
}
uci() {
    case "$1:$2" in
        get:network.lan.device|-q:get)
            case "${3:-$2}" in
                network.lan.device) echo br-lan ;;
                network.lan.proto) case "$CASE" in dhcp-*) echo dhcp ;; *) echo static ;; esac ;;
            esac
            ;;
        get:network.lan.proto)
            case "$CASE" in dhcp-*) echo dhcp ;; *) echo static ;; esac
            ;;
        get:wireless.radio0.channel) cat "$LAB/radio" ;;
        get:wireless.radio0.htmode) echo VHT80 ;;
        commit:network) printf new >"$LAB/network" ;;
        -q:revert) rm -f "$LAB/staged-address" ;;
        set:network.lan.proto=static|set:network.lan.proto=dhcp)
            case "$CASE" in failed-stage|failed-trial-reload) printf staged >"$LAB/network" ;; esac
            if [ -n "${UC_TEST_NETNS:-}" ]; then touch "$LAB/staged-address"; fi
            ;;
        set:network.lan.ipaddr=*)
            [ "$CASE" != failed-stage ]
            ;;
    esac
}
ubus() {
    if [ "$*" = "call network reload" ]; then
        if [ -n "${UC_TEST_NETNS:-}" ]; then
            ip -n "$UC_TEST_NETNS" -4 address flush dev uc-mgmt-test
            if [ ! -e "$LAB/staged-address" ] && [ "$(cat "$LAB/network")" = old ]; then
                ip -n "$UC_TEST_NETNS" address add 192.0.2.1/24 dev uc-mgmt-test
                ip -n "$UC_TEST_NETNS" route replace default via 192.0.2.253 dev uc-mgmt-test
            else
                ip -n "$UC_TEST_NETNS" address add 192.0.2.2/24 dev uc-mgmt-test
                ip -n "$UC_TEST_NETNS" route replace default via 192.0.2.254 dev uc-mgmt-test
            fi
        fi
        case "$CASE" in
        dhcp-lock-timeout|dhcp-lock-timeout-live-reload)
            if [ -e "$LAB/trial-reloaded" ]; then
                touch "$LAB/hostapd-starting"
                printf '02:00:00:00:00:04\n' >"$LAB/regenerated-lock"
            else
                touch "$LAB/trial-reloaded"
            fi
            ;;
        dhcp-lock-port-startup-recovery)
            if [ -e "$LAB/trial/confirming" ]; then touch "$LAB/hostapd-starting"; fi
            ;;
        dhcp-lock-reload-failed-marker)
            if [ -e "$LAB/trial/confirming" ]; then
                touch "$LAB/hostapd-starting"
                printf '02:00:00:00:00:04\n' >"$LAB/regenerated-lock"
            fi
            ;;
        failed-rollback-reload) return 1 ;;
        failed-trial-reload)
            if [ ! -e "$LAB/failed-reload" ]; then
                touch "$LAB/failed-reload"
                return 1
            fi
            ;;
        esac
    fi
    if [ "$*" = "call network.interface.lan status" ]; then
        printf '%s\n' '{"ipv4-address":[{"address":"192.0.2.2"}]}'
        [ "$CASE" != failed-status ]
    fi
}
jsonfilter() {
    case "$*" in
        *'@.proto')
            case "$CASE" in
                dhcp-stale-protocol) echo static ;;
                dhcp-lost-protocol)
                    if [ "$(cat "$LAB/port-profile")" = "-:99" ]; then echo static; else echo dhcp; fi ;;
                dhcp-*) echo dhcp ;;
                *) echo static ;;
            esac
            return ;;
        *'@.up') echo true; return ;;
        *'@.pending')
            if [ "$CASE" = dhcp-health-pending ]; then echo true; else echo false; fi
            return ;;
    esac
    if { [ "$CASE" = lost-after-ports ] || [ "$CASE" = dhcp-lost-lease ]; } &&
       [ "$(cat "$LAB/port-profile")" = "-:99" ]; then
        if [ -n "${UC_TEST_NETNS:-}" ]; then
            ip -n "$UC_TEST_NETNS" address del 192.0.2.2/24 dev uc-mgmt-test
        fi
        return 0
    fi
    if [ -n "${UC_TEST_NETNS:-}" ]; then
        ip -n "$UC_TEST_NETNS" -o -4 address show dev uc-mgmt-test |
            awk '{split($4, address, "/"); print address[1]}'
        return
    fi
    if [ "$CASE" = lost-address ] && [ "$(cat "$LAB/network")" = new ]; then
        return 0
    fi
    if [ "$CASE" = lost-after-radio ] && [ "$(cat "$LAB/radio")" = 44 ]; then
        return 0
    fi
    echo 192.0.2.2
    [ "$CASE" != failed-parser ]
}
ip() {
    if [ "$*" != '-4 route show default dev br-lan' ]; then
        command ip "$@"
        return
    fi
    if [ -n "${UC_TEST_NETNS:-}" ]; then
        ip -n "$UC_TEST_NETNS" -4 route show default dev uc-mgmt-test
        return
    fi
    case "$CASE" in
        dhcp-health-no-gateway) return 0 ;;
        dhcp-lost-gateway) [ "$(cat "$LAB/port-profile")" != "-:99" ] || return 0 ;;
    esac
    echo 'default via 192.0.2.254 dev br-lan proto dhcp'
}
radio_mock() {
    [ "$UNICUBE_RADIO_LOCK_HELD" = 1 ] || return 2
    case "$*" in
        "apply 44 11naht80 auto 0")
            [ "$(cat "$LAB/network")" = new ] || return 2
            touch "$LAB/radio-attempt"
            [ "$CASE" != failed-radio ] || return 1
            printf 44 >"$LAB/radio"
            ;;
        "apply 36 11naht80 auto 0")
            [ "$(cat "$LAB/network")" = old ] || return 2
            printf 36 >"$LAB/radio"
            ;;
        *) return 2 ;;
    esac
}
port_mock() {
    [ "$UNICUBE_PORT_LOCK_HELD" = 1 ] || return 2
    case "$1" in
    health) [ "$(cat "$LAB/port-profile")" = "$2" ] ;;
    apply)
        [ ! -e "$LAB/hostapd-starting" ] || return 1
        printf '%s' "$2" >"$LAB/port-profile"
        printf '%s\n' "$2" >>"$LAB/port-attempts"
        if [ -n "${UC_TEST_NETNS:-}" ] && [ "$CASE:$2" = 'dhcp-lost-gateway:-:99' ]; then
            ip -n "$UC_TEST_NETNS" route del default dev uc-mgmt-test
        fi
        ;;
    *) return 2 ;;
    esac
}
attest_mock() {
    [ "$CASE" != dhcp-lock-port-startup-recovery ] || [ ! -e "$LAB/hostapd-starting" ] || return 1
    [ "$CASE" != failed-check ] || [ "$(cat "$LAB/network")" = old ]
}
lock_mock() {
    [ "$UNICUBE_LOCK_HELD" = 1 ] || return 2
    [ ! -e "$LAB/hostapd-starting" ] || return 1
    file="$LAB/live-lock"
    if [ "$1" = phy1-ap0 ]; then file="$LAB/live-lock-second"; fi
    if [ "${3:-}" = 02:00:00:00:00:04 ]; then
        case "$2" in
            status)
                if [ "$CASE" = dhcp-lock-timeout-live-reload ] && [ -f "$LAB/regenerated-lock" ]; then
                    echo add
                else
                    echo remove
                fi
                ;;
            remove) [ "$CASE" = dhcp-lock-timeout-live-reload ] && rm "$LAB/regenerated-lock" ;;
            file-remove) rm "$LAB/regenerated-lock" ;;
            *) return 2 ;;
        esac
        return
    fi
    case "$2" in
        status) cat "$file" ;;
        file-status)
            if [ -e "$LAB/stale-requested-entry" ]; then echo add; else cat "$file"; fi
            ;;
        file-remove) rm "$LAB/stale-requested-entry" ;;
        list|file-list)
            if [ "$(cat "$file")" = add ]; then
                if [ "$1" = phy1-ap0 ]; then echo 02:00:00:00:00:02; else echo 02:00:00:00:00:01; fi
            fi
            if [ "$CASE" = dhcp-lock-unrelated-drift ] && [ -e "$LAB/unrelated-lock" ]; then
                echo 02:00:00:00:00:03
            fi
            if [ -f "$LAB/regenerated-lock" ] &&
               { [ "$2" = file-list ] || [ "$CASE" = dhcp-lock-timeout-live-reload ]; }; then
                cat "$LAB/regenerated-lock"
            fi
            if [ "$CASE:$2" = dhcp-lock-restore-drift:file-list ] &&
               [ -e "$LAB/trial/locks-attempted" ] && [ "$(cat "$file")" = remove ]; then
                echo 02:00:00:00:00:03
            fi
            ;;
        add|remove) printf '%s' "$2" >"$file" ;;
        *) return 2 ;;
    esac
}
lock_batch_mock() {
    [ "$UNICUBE_MANAGEMENT_LOCK_HELD" = 1 ] && [ "$1" = batch ] || return 2
    printf '%s' "$3" >"$LAB/live-lock"
    if [ "$CASE" = dhcp-lock-reordered-success ]; then
        [ "$#" = 7 ] && [ "$2:$5" = phy0-ap0:phy1-ap0 ] || return 2
        printf '%s' "$6" >"$LAB/live-lock-second"
        printf '%s %s %s\n' "$2" "$3" "$4" "$5" "$6" "$7" >"$LAB/lock-ledger"
        return
    fi
    if [ "$CASE" = dhcp-lock-partial-batch ]; then
        [ "$#" = 7 ] && [ "$7" = 02:00:00:00:00:02 ] || return 2
        printf '%s' "$3" >"$LAB/partial-lock-applied"
        return 1
    fi
    printf '%s %s %s\n' "$2" "$3" "$4" >"$LAB/lock-ledger"
    if [ "$CASE" = dhcp-lock-regenerated-success ]; then
        printf 'phy0-ap0 remove 02:00:00:00:00:04\n' >>"$LAB/lock-ledger"
    fi
}
"""


def check(case):
    with TemporaryDirectory() as directory:
        root = Path(directory)
        trial = root / "trial"
        candidate = root / "candidate"
        candidate.write_text(
            "set network.lan.proto=dhcp\n" if case.startswith("dhcp-") or case == "watchdog-dhcp-no-lease" else
            "set network.lan.proto=static\nset network.lan.ipaddr=192.0.2.2/24\n"
        )
        (root / "network").write_text("old")
        (root / "radio").write_text("36")
        (root / "port-profile").write_text("-:-")
        initial_lock = "add" if case.startswith("static-lock-") and not case.startswith("static-lock-add-") else "remove"
        requested_lock = "remove" if initial_lock == "add" else "add"
        (root / "live-lock").write_text(initial_lock)
        partial_lock = case == "dhcp-lock-partial-batch"
        reordered_locks = case == "dhcp-lock-reordered-success"
        if partial_lock or reordered_locks:
            (root / "live-lock-second").write_text(initial_lock)
        first_lock = case.startswith("dhcp-lock-first-")
        regenerated = case.startswith("dhcp-lock-regenerated-")
        reload_rollback = case == "dhcp-lock-reload-failed-marker"
        lock_timeout = case in ("dhcp-lock-timeout", "dhcp-lock-timeout-live-reload")
        prior_ledger = ("phy0-ap0 remove 02:00:00:00:00:04\n" if regenerated or reload_rollback or lock_timeout else "original ledger\n")
        if case == "dhcp-lock-stale-at-trial-success":
            prior_ledger = "phy0-ap0 remove 02:00:00:00:00:01\n"
            (root / "stale-requested-entry").touch()
        if not first_lock:
            (root / "lock-ledger").write_text(prior_ledger)
        (root / "protected").write_text("old-hash\n")
        snapshot = root / "snapshot"
        pending = root / "snapshot.ABC123"
        if case not in ("snapshot-new", "watchdog-first-snapshot"):
            snapshot.write_text("old snapshot")
        pending.write_text("new snapshot")
        (root / "uuid").write_text("test-token\n")

        source = SOURCE.read_text()
        paths = {
            "/tmp/unicube-management.lock": root / "lock",
            "/tmp/unicube-management": trial,
            "/etc/config/network": root / "network",
            "/etc/unicube/wlan-edit-config": snapshot,
            "/etc/unicube/wireless-cutover/protected.sha": root / "protected",
            "/proc/sys/kernel/random/uuid": root / "uuid",
            "/usr/libexec/unicube-lab/attest-five-wlans.sh": "attest_mock",
            "/usr/libexec/unicube-lab/radio5-apply.sh": "radio_mock",
            "/usr/libexec/unicube-lab/port-profiles.sh": "port_mock",
            "/etc/unicube/port-profiles": root / "port-profile",
            "/etc/unicube/client-locks": root / "lock-ledger",
            "/usr/libexec/unicube-lab/lock-ap-live.sh": "lock_mock",
            "/usr/libexec/unicube-lab/lock-ap-state.sh": "lock_batch_mock",
        }
        for original, replacement in paths.items():
            source = source.replace(original, str(replacement))
        source = source.replace('case "${1:-}" in', MOCK + '\ncase "${1:-}" in', 1)

        snapshot_cases = ("snapshot-new", "failed-snapshot", "failed-marker", "failed-rollback-reload")
        combined = case in ("radio-success", "failed-radio", "wrong-channel",
                            "lost-after-radio", *snapshot_cases)
        watchdog = case.startswith("watchdog")
        lock_case = case.startswith(("dhcp-lock-", "static-lock-"))
        lock_plan = f"phy0-ap0 {requested_lock} 02:00:00:00:00:01\n"
        prior_locks = f"phy0-ap0 {initial_lock} 02:00:00:00:00:01\n"
        if partial_lock or reordered_locks:
            lock_plan += f"phy1-ap0 {requested_lock} 02:00:00:00:00:02\n"
            prior_locks += f"phy1-ap0 {initial_lock} 02:00:00:00:00:02\n"
        retry = case in ("same-failed-request", "different-channel-retry", "new-version-retry",
                         "same-port-retry", "different-port-retry")
        immediate_failure = case in ("failed-stage", "failed-trial-reload")
        port_cases = ("ports-success", "lost-after-ports", "ports-failed-marker",
                      "dhcp-ports-success", "dhcp-lost-lease", "dhcp-lost-protocol", "dhcp-lost-gateway",
                      "dhcp-stale-protocol")
        interrupted = case == "interrupted-journal"
        if interrupted:
            trial.mkdir()
            (trial / "token.next").write_text("abandoned-token\n")
            (trial / "candidate").write_text("partial journal\n")
            args = ["trial", str(candidate)]
            source = source.replace("sleep 90", "exit 0", 1)
        elif immediate_failure:
            args = ["trial", str(candidate)]
            # Suppress the watchdog so only synchronous rollback can pass.
            source = source.replace("sleep 90", "exit 0", 1)
        elif retry:
            trial.mkdir()
            (trial / "candidate").write_bytes(candidate.read_bytes())
            (trial / "channel").write_text("44\n")
            (trial / "version").write_text("0123456789abcdef\n")
            (trial / "rolled-back").touch()
            if case in ("same-port-retry", "different-port-retry"):
                (trial / "ports").write_text("-:99\n")
                (trial / "expected-ports").write_text("-:99\n")
                source = source.replace("sleep 90", "exit 0", 1)
            args = ["trial", str(candidate)]
            source += "\nwait\n"
        elif watchdog:
            args = ["trial", str(candidate)]
            source += "\nwait\n"
        else:
            trial.mkdir()
            if case != "confirm-incomplete-journal":
                (trial / "token").write_text("test-token\n")
            for name in ("network", "protected", "candidate"):
                (trial / name).write_bytes((root / name).read_bytes())
            (trial / "version").write_text("0123456789abcdef\n")
            if combined:
                (trial / "channel").write_text("44\n")
            if case in port_cases:
                (trial / "prior-ports").write_text("-:-\n")
                (trial / "ports").write_text("-:99\n")
                (trial / "expected-ports").write_text("-:99\n")
            if case in ("radio-success", "missing-required-snapshot", "wrong-snapshot", *port_cases) or lock_case:
                (trial / "snapshot-required").write_text(
                    hashlib.sha256(pending.read_bytes()).hexdigest() + "\n"
                )
                if case == "wrong-snapshot":
                    pending.write_text("different contents for the same version")
            if lock_case:
                (trial / "locks").write_text(lock_plan)
                (trial / "prior-locks").write_text(prior_locks)
            if case == "superseding-ports":
                (trial / "ports").write_text("-:99\n")
                (trial / "expected-ports").write_text("-:99\n")
                (trial / "prior-ports").write_text("-:-\n")
                (trial / "ports-attempted").touch()
                (root / "port-profile").write_text("-:99")
                (root / "network").write_text("pending network")
            superseded = case in ("superseding-dns", "superseding-dns-wrong-source")
            if superseded:
                with candidate.open("a") as request:
                    request.write("add_list network.lan.dns=192.0.2.53\n")
                # Model the earlier trial having reached the persistent
                # network write before its confirmation was interrupted.
                (root / "network").write_text("pending network")
            source_ip = "192.0.2.3" if case == "superseding-dns-wrong-source" else "192.0.2.2"
            args = ["confirm", str(candidate), source_ip]

        result_env = dict(
                os.environ, LAB=directory, CASE=case,
                UNICUBE_MANAGEMENT_SNAPSHOT=(
                    str(pending) if lock_case or case in ("radio-success", "wrong-snapshot", "watchdog-dhcp-no-lease",
                                                          *snapshot_cases, *port_cases) else ""
                ),
                UNICUBE_MANAGEMENT_LOCKS=lock_plan if lock_case else "",
                UNICUBE_MANAGEMENT_EXPECTED_PORTS="-:99" if case == "dhcp-lock-port-startup-recovery" else "-:-" if lock_case else "",
                UNICUBE_MANAGEMENT_PORTS=(
                    "-:99" if case in (*port_cases, "same-port-retry", "watchdog-dhcp-no-lease",
                                           "dhcp-lock-port-startup-recovery") else
                    "-:5" if case in ("different-port-retry", "superseding-ports") else ""
                ),
                UNICUBE_MANAGEMENT_CHANNEL=(
                    "36" if case in ("wrong-channel", "different-channel-retry") else
                    "44" if combined or retry else ""
                ),
                UNICUBE_CONFIG_VERSION=(
                    "fedcba9876543210" if case in ("wrong-version", "new-version-retry") else "0123456789abcdef"
                ),
            )
        if interrupted:
            status = subprocess.run(
                ["sh", "-s", "--", "status"], input=source, text=True,
                env=result_env, capture_output=True, check=True,
            )
            assert not status.stdout
        namespace = os.environ.get("UC_TEST_NETNS")
        if (namespace and case in port_cases) or lock_case:
            # Start on the old address and let the production trial create
            # its own rollback journal before moving the interface.
            for entry in trial.iterdir():
                entry.unlink()
            trial.rmdir()
            if namespace:
                ip = ["ip", "-n", namespace]
                subprocess.run([*ip, "-4", "address", "flush", "dev", "uc-mgmt-test"], check=True)
                subprocess.run([*ip, "address", "add", "192.0.2.1/24", "dev", "uc-mgmt-test"], check=True)
            trial_source = source + "\nwait\n" if lock_timeout else source.replace("sleep 90", "exit 0", 1)
            staged = subprocess.run(
                ["sh", "-s", "--", "trial", str(candidate)],
                input=trial_source, text=True, env=result_env, timeout=10,
            )
            assert staged.returncode == 0
            if lock_case:
                assert not (root / "stale-requested-entry").exists()
                if case == "dhcp-lock-port-startup-recovery":
                    assert (trial / "ports").read_text() == "-:99\n"
                else:
                    assert not (trial / "ports").exists()
                    assert (trial / "expected-ports").read_text() == "-:-\n"
                assert (trial / "locks").read_text() == lock_plan
                assert (trial / "prior-locks").read_text() == prior_locks
                if first_lock:
                    assert (trial / "lock-ledger-absent").exists()
                else:
                    assert (trial / "lock-ledger").read_text() == prior_ledger
                assert (root / "live-lock").read_text() == initial_lock
                assert not (trial / "locks-attempted").exists()
            if lock_timeout:
                assert (trial / "rolled-back").exists()
                assert not (trial / "confirmed").exists()
                assert not (root / "regenerated-lock").exists()
                assert (root / "network").read_text() == "old"
                assert snapshot.read_text() == "old snapshot"
                return
        if namespace and (case in port_cases or lock_case):
            live = subprocess.check_output(
                [*ip, "-o", "-4", "address", "show", "dev", "uc-mgmt-test"], text=True,
            )
            assert live.split()[3] == "192.0.2.2/24"
            assert (root / "network").read_text() == "old"
            assert not (trial / "confirmed").exists()
            from_old_address = subprocess.run(
                ["sh", "-s", "--", "confirm", str(candidate), "192.0.2.1"],
                input=source, text=True, env=result_env,
            )
            assert from_old_address.returncode != 0
            assert (root / "network").read_text() == "old"
            assert (root / "port-profile").read_text() == "-:-"
            assert not (trial / "confirmed").exists()
            assert not (trial / "rolled-back").exists()
        mode, _, state = case.partition("-health-")
        if state:
            expected = state == "ready"
            source_ip = "192.0.2.3" if state == "wrong-address" else "192.0.2.2"
            result = subprocess.run(
                ["sh", "-s", "--", f"health-{mode}", source_ip], input=source, text=True, env=result_env,
            )
            assert (result.returncode == 0) == expected
            assert not (trial / "confirmed").exists()
            assert (root / "network").read_text() == "old"
            return
        mismatched_lock = case == "dhcp-lock-mismatched-plan"
        changed_live_lock = case == "dhcp-lock-drift"
        unrelated_live_lock = case == "dhcp-lock-unrelated-drift"
        unrelated_generated = case == "dhcp-lock-regenerated-unrelated"
        if changed_live_lock:
            (root / "live-lock").write_text(requested_lock)
        if unrelated_live_lock:
            (root / "unrelated-lock").touch()
        if regenerated:
            (root / "regenerated-lock").write_text(
                "02:00:00:00:00:04\n" + ("02:00:00:00:00:03\n" if unrelated_generated else "")
            )
        if case == "dhcp-lock-port-startup-recovery":
            (trial / "confirming").touch()
            (trial / "ports-attempted").touch()
            (trial / "locks-attempted").touch()
            (root / "network").write_text("new")
            (root / "protected").write_text("new-hash\n")
            (root / "port-profile").write_text("-:99")
            (root / "live-lock").write_text(requested_lock)
            (root / "lock-ledger").write_text(lock_plan)
            result = subprocess.run(["sh", "-s", "--", "recover"], input=source,
                                    text=True, env=result_env)
            assert result.returncode == 0
            assert (root / "waited-for-wlan").exists()
            assert (trial / "rolled-back").exists()
            assert not (trial / "confirmed").exists()
            assert (root / "network").read_text() == "old"
            assert (root / "port-profile").read_text() == "-:-"
            assert (root / "live-lock").read_text() == initial_lock
            assert (root / "lock-ledger").read_text() == prior_ledger
            assert snapshot.read_text() == "old snapshot"
            return
        if case == "dhcp-lock-interrupted-confirmation":
            (trial / "confirming").touch()
            (trial / "locks-attempted").touch()
            (root / "network").write_text("new")
            (root / "protected").write_text("new-hash\n")
            (root / "live-lock").write_text(requested_lock)
            (root / "lock-ledger").write_text(lock_plan)
        confirm_env = result_env
        if mismatched_lock:
            confirm_env = dict(result_env, UNICUBE_MANAGEMENT_LOCKS=lock_plan.replace(":01", ":02"))
        elif reordered_locks:
            confirm_env = dict(result_env, UNICUBE_MANAGEMENT_LOCKS="".join(reversed(lock_plan.splitlines(keepends=True))))
        result = subprocess.run(
            ["sh", "-s", "--", *args], input=source, text=True, env=confirm_env,
        )
        if lock_case:
            success = case.endswith("-success")
            assert (result.returncode == 0) == success
            assert (trial / "locks-attempted").exists() == (not (mismatched_lock or changed_live_lock or unrelated_live_lock or unrelated_generated))
            unexplained_drift = changed_live_lock or unrelated_live_lock or unrelated_generated or case == "dhcp-lock-restore-drift"
            assert (trial / ("confirmed" if success else "rolled-back")).exists() == (not unexplained_drift)
            assert (trial / "confirmed").exists() == success
            assert (root / "live-lock").read_text() == (requested_lock if success or changed_live_lock else initial_lock)
            if partial_lock:
                assert (root / "partial-lock-applied").read_text() == requested_lock
                assert (root / "live-lock-second").read_text() == initial_lock
            if reordered_locks:
                assert (root / "live-lock-second").read_text() == requested_lock
            if unrelated_live_lock:
                assert (root / "unrelated-lock").exists()
            if first_lock and not success:
                assert not (root / "lock-ledger").exists()
            else:
                expected_ledger = lock_plan + (prior_ledger if regenerated else "") if success else prior_ledger
                assert (root / "lock-ledger").read_text() == expected_ledger
            if regenerated:
                assert (root / "regenerated-lock").exists() == unrelated_generated
            if reload_rollback:
                assert not (root / "hostapd-starting").exists()
                assert not (root / "regenerated-lock").exists()
            assert (root / "network").read_text() == ("new" if success else "old")
            assert snapshot.read_text() == ("new snapshot" if success else "old snapshot")
            if namespace:
                live = subprocess.check_output(
                    [*ip, "-o", "-4", "address", "show", "dev", "uc-mgmt-test"], text=True,
                )
                assert live.split()[3] == ("192.0.2.2/24" if success else "192.0.2.1/24")
            if unrelated_live_lock:
                assert (trial / "acl-recovery").exists()
                recovery = subprocess.run(["sh", "-s", "--", "recover"], input=source,
                                          text=True, env=result_env)
                assert recovery.returncode != 0
                assert (root / "unrelated-lock").exists()
                (root / "unrelated-lock").unlink()
                recovery = subprocess.run(["sh", "-s", "--", "recover"], input=source,
                                          text=True, env=result_env)
                assert recovery.returncode == 0
                assert (trial / "rolled-back").exists()
                assert not (trial / "confirmed").exists()
                assert (root / "network").read_text() == "old"
            return
        if case == "dhcp-stale-protocol":
            assert result.returncode != 0
            assert not (trial / "confirmed").exists()
            assert not (root / "port-attempts").exists()
            assert (root / "network").read_text() == "old"
            assert snapshot.read_bytes() == b"old snapshot"
            return
        if case == "watchdog-dhcp-no-lease":
            assert result.returncode == 0
            assert (trial / "ports").read_text() == "-:99\n"
            assert (trial / "rolled-back").exists()
            assert not (trial / "confirmed").exists()
            assert not (root / "port-attempts").exists()
            assert (root / "port-profile").read_text() == "-:-"
            assert (root / "network").read_text() == "old"
            assert (root / "protected").read_text() == "old-hash\n"
            assert snapshot.read_bytes() == b"old snapshot"
            return
        if case == "superseding-ports":
            assert result.returncode == 1
            assert (trial / "rolled-back").exists()
            assert not (trial / "confirmed").exists()
            assert (root / "port-attempts").read_text().splitlines() == ["-:-"]
            assert (root / "port-profile").read_text() == "-:-"
            assert (root / "network").read_text() == "old"
            assert snapshot.read_bytes() == b"old snapshot"
            return
        if case in port_cases:
            success = case in ("ports-success", "dhcp-ports-success")
            assert (result.returncode == 0) == success
            assert (trial / ("confirmed" if success else "rolled-back")).exists()
            assert (root / "port-attempts").read_text().splitlines() == (
                ["-:99"] if success else ["-:99", "-:-"]
            )
            assert (root / "port-profile").read_text() == ("-:99" if success else "-:-")
            assert (root / "network").read_text() == ("new" if success else "old")
            assert snapshot.read_bytes() == (b"new snapshot" if success else b"old snapshot")
            if case == "ports-failed-marker":
                # The new snapshot was moved into place before the marker
                # failed, so rollback had to restore its original bytes.
                assert not pending.exists()
            namespace = os.environ.get("UC_TEST_NETNS")
            if namespace:
                addr = subprocess.check_output(
                    ["ip", "-n", namespace, "-o", "-4", "address", "show",
                     "dev", "uc-mgmt-test"], text=True,
                )
                assert addr.split()[3] == ("192.0.2.2/24" if success else "192.0.2.1/24")
                route = subprocess.check_output(
                    ["ip", "-n", namespace, "-4", "route", "show", "default"], text=True,
                )
                gateway = "192.0.2.254" if success else "192.0.2.253"
                assert route.split()[:5] == ["default", "via", gateway, "dev", "uc-mgmt-test"]
            if not success:
                assert (root / "protected").read_text() == "old-hash\n"
                assert not (trial / "confirmed").exists()
            return
        if interrupted:
            assert result.returncode == 0
            assert (trial / "token").read_text() == "test-token\n"
            assert not (trial / "token.next").exists()
            assert (trial / "candidate").read_bytes() == candidate.read_bytes()
            assert (trial / "network").read_text() == "old"
            assert (trial / "protected").read_text() == "old-hash\n"
            return
        if immediate_failure:
            assert result.returncode == 1
            assert (trial / "rolled-back").exists()
            assert not (trial / "confirmed").exists()
            assert (root / "network").read_text() == "old"
            assert (root / "protected").read_text() == "old-hash\n"
            return
        if retry:
            assert (result.returncode == 0) == (case not in ("same-failed-request", "same-port-retry"))
            if case in ("same-port-retry", "different-port-retry"):
                changed = case == "different-port-retry"
                assert (trial / "ports").read_text().strip() == ("-:5" if changed else "-:99")
                assert (trial / "rolled-back").exists() != changed
                assert (trial / "token").exists() == changed
            assert (trial / "channel").read_text().strip() == (
                "36" if case == "different-channel-retry" else "44"
            )
            assert (root / "network").read_text() == "old"
            return
        assert (result.returncode == 0) == (watchdog or case in ("success", "radio-success", "snapshot-new"))
        assert (root / "radio-attempt").exists() == (case in ("radio-success", "failed-radio", "lost-after-radio", *snapshot_cases))
        if case == "superseding-dns-wrong-source":
            assert not (trial / "confirmed").exists()
            assert not (trial / "rolled-back").exists()
            assert (root / "network").read_text() == "pending network"
            return
        if case in ("confirm-incomplete-journal", "failed-status",
                    "failed-parser", "missing-required-snapshot", "wrong-snapshot"):
            assert not (trial / "confirmed").exists()
            assert not (trial / "rolled-back").exists()
            assert (root / "network").read_text() == "old"
            return
        assert (root / "radio").read_text() == ("44" if case in ("radio-success", "snapshot-new") else "36")
        confirmed = case in ("success", "radio-success", "snapshot-new")
        if case == "wrong-channel":
            assert (trial / "rolled-back").exists()
        if case == "watchdog-first-snapshot":
            assert not snapshot.exists()
        else:
            expected_snapshot = "new snapshot" if case in ("radio-success", "snapshot-new") else "old snapshot"
            assert snapshot.read_text() == expected_snapshot
        assert (trial / ("confirmed" if confirmed else "rolled-back")).exists() == (case != "failed-rollback-reload")
        assert (root / "network").read_text() == ("new" if confirmed else "old")
        if not confirmed:
            assert (root / "protected").read_text() == "old-hash\n"

        if case in ("superseding-dns", "wrong-version"):
            env = dict(result_env, UNICUBE_CONFIG_VERSION="fedcba9876543210")
            # Keep the modeled watchdog waiting while a separate authenticated
            # inform confirms the replacement trial.
            process = subprocess.Popen(
                ["sh", "-s", "--", "trial", str(candidate)],
                stdin=subprocess.PIPE, text=True, env=env,
            )
            try:
                process.stdin.write(source)
                process.stdin.close()
                assert process.wait(timeout=5) == 0
                assert not (trial / "rolled-back").exists()
                assert (trial / "version").read_text().strip() == env["UNICUBE_CONFIG_VERSION"]
                assert (root / "network").read_text() == "old"
                confirmed_retry = subprocess.run(
                    ["sh", "-s", "--", "confirm", str(candidate), "192.0.2.2"],
                    input=source, text=True, env=env, timeout=5,
                )
                assert confirmed_retry.returncode == 0
                assert (trial / "confirmed").exists()
                assert (root / "network").read_text() == "new"
            finally:
                (trial / "confirmed").touch()
                if process.poll() is None:
                    process.kill()
                    process.wait()


if __name__ == "__main__":
    if os.environ.get("UC_TEST_NETNS"):
        check("ports-success")
        check("lost-after-ports")
        check("dhcp-ports-success")
        check("dhcp-lost-lease")
        check("dhcp-lost-gateway")
        check("dhcp-lock-success")
        check("dhcp-lock-failed-marker")
        check("dhcp-lock-partial-batch")
        check("dhcp-lock-interrupted-confirmation")
        check("static-lock-success")
        check("static-lock-failed-marker")
        print("Isolated IPv4 and LAN apply and rollback passed")
        raise SystemExit

    for scenario in ("success", "failed-stage", "failed-trial-reload", "interrupted-journal", "ports-success", "lost-after-ports", "ports-failed-marker", "dhcp-ports-success", "dhcp-lost-lease", "dhcp-lost-protocol", "dhcp-stale-protocol", "confirm-incomplete-journal", "failed-check", "watchdog", "watchdog-radio", "watchdog-snapshot",
                     "watchdog-first-snapshot", "watchdog-dhcp-no-lease", "wrong-version", "lost-address",
                     "dhcp-health-ready", "dhcp-health-pending", "dhcp-health-wrong-address",
                     "dhcp-health-no-gateway", "dhcp-lost-gateway",
                     "dhcp-lock-success", "dhcp-lock-failed-marker",
                     "dhcp-lock-first-success", "dhcp-lock-first-failed-marker",
                     "dhcp-lock-mismatched-plan",
                     "dhcp-lock-reordered-success",
                     "dhcp-lock-interrupted-confirmation", "dhcp-lock-port-startup-recovery",
                     "dhcp-lock-drift",
                     "dhcp-lock-unrelated-drift",
                     "dhcp-lock-regenerated-success", "dhcp-lock-regenerated-unrelated",
                     "dhcp-lock-stale-at-trial-success",
                     "dhcp-lock-reload-failed-marker",
                     "dhcp-lock-timeout", "dhcp-lock-timeout-live-reload",
                     "dhcp-lock-partial-batch",
                     "dhcp-lock-restore-drift",
                     "static-lock-success", "static-lock-failed-marker",
                     "static-lock-add-success", "static-lock-add-failed-marker",
                     "static-health-ready", "static-health-wrong-address",
                     "failed-status", "failed-parser", "radio-success", "failed-radio",
                     "wrong-channel", "lost-after-radio", "snapshot-new", "failed-snapshot", "failed-marker",
                     "failed-rollback-reload", "same-failed-request", "different-channel-retry", "new-version-retry",
                     "same-port-retry", "different-port-retry", "superseding-ports", "superseding-dns", "superseding-dns-wrong-source", "missing-required-snapshot", "wrong-snapshot"):
        check(scenario)
    print("Management confirmation and watchdog tests passed")
