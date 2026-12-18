"""Exercise the production port-profile helper against an isolated switch model."""

import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

SOURCE = Path(__file__).resolve().parents[1] / "lab" / "port-profiles.sh"
MOCK = r"""
sw() {
    case "$1:${3:-}" in
        vlan:get)
            if [ -f "$LAB/$2.$4" ]; then
                cat "$LAB/$2.$4"
            elif [ "$4" = vid ]; then
                echo "$2"
            fi
            ;;
        vlan:set) printf '%s\n' "$5" >"$LAB/$2.$4" ;;
        show:|set:) : ;;
        *) return 1 ;;
    esac
}
flock() { :; }
mv() {
    if [ "${UNICUBE_TEST_FAIL_SNAPSHOT:-0}:$*" = "1:-f $LAB/snapshot.ABC123 $LAB/snapshot" ]; then
        return 1
    fi
    command mv "$@"
}
uci() {
    if [ "$*" = "changes network" ] && [ -f "$LAB/network-trial" ]; then
        echo 'network.lan.dns=192.0.2.53'
    fi
    return 0
}
baseline() { :; }
attest() { :; }
"""


def main():
    with TemporaryDirectory() as directory:
        root = Path(directory)
        source = SOURCE.read_text()
        start = source.index("sw() {")
        end = source.index("plan() {", start)
        source = source[:start] + MOCK + source[end:]
        paths = {
            "/etc/unicube/wlan-edit-config": "snapshot",
            "/etc/unicube/port-profiles": "state",
            "/tmp/unicube-port-profiles": "runtime",
            "/tmp/unicube-management.lock": "lock",
            "/tmp/unicube-controller-port2-vlan99": "legacy-vlan",
            "/tmp/unicube-vlan99": "legacy-trial",
        }
        for original, name in paths.items():
            source = source.replace(original, f"$LAB/{name}")
        helper = root / "helper"
        helper.write_text(source)

        wlan_source = SOURCE.with_name("wlan-edit-apply.sh").read_text()
        commit = wlan_source[wlan_source.rindex('\nstage=commit\n'):]
        commit = commit.replace("/etc/config/wireless", str(root / "wireless"))

        def run_wlan_commit(profile, staged, fail):
            # Run the production WLAN commit and EXIT handler against the
            # real modeled switch transaction. The prior WLAN is captured
            # and its proposed running configuration has already applied.
            finish = wlan_source[
                wlan_source.index("finish() {"):wlan_source.index('trap finish EXIT')
            ]
            setup = r"""set -eu
uci() { :; }
rollback() { printf old >"$LAB/wireless"; }
attest_mock() { :; }
dirty=1
operation=edit
stage=test
attest=attest_mock
root=$LAB/wlan
work=$LAB/wlan-work
lib=$LAB
mkdir -p "$root/candidate" "$work"
touch "$work/expected"
printf new >"$LAB/wireless"
"""
            (root / "port-profiles.sh").write_text("#!/bin/sh\n" + source)
            (root / "port-profiles.sh").chmod(0o700)
            return subprocess.run(
                ["sh", "-s"],
                input=setup + finish + "trap finish EXIT\n" + commit,
                text=True,
                env=dict(os.environ, LAB=directory, port_profile=profile,
                         snapshot=str(staged), UNICUBE_TEST_FAIL_SNAPSHOT=str(int(fail))),
            ).returncode

        def run(action, profile, success=True, **environment):
            result = subprocess.run(
                ["sh", helper, action, profile],
                env=dict(os.environ, LAB=directory, **environment),
            )
            assert (result.returncode == 0) == success, (action, profile, result.returncode)

        def check_combined_health(profile, wlan_healthy, success, *,
                                  channel="", configured="6", running="6",
                                  width="", configured_width="40", running_width="40", channel5=None):
            attestation = root / "attestation"
            attestation.unlink(missing_ok=True)
            attest = root / "attest"
            attest.write_text(
                '#!/bin/sh\n[ "$1" = --attest-lock-wlans ] || exit 2\n'
                'touch "$LAB/attestation"\n[ "$WLAN_HEALTHY" = 1 ]\n'
            )
            attest.chmod(0o700)
            helper.chmod(0o700)
            dispatch = SOURCE.with_name("management-dispatch.sh").read_text()
            for name, substitute in (("port-profiles.sh", helper), ("attest-five-wlans.sh", attest)):
                dispatch = dispatch.replace(f"/usr/libexec/unicube-lab/{name}", str(substitute))
            radio_mock = r"""
uci() {
    case "$*" in
        'get wireless.radio0.channel') echo 36 ;;
        'get wireless.radio0.htmode') echo "VHT$CONFIGURED_WIDTH" ;;
        'get wireless.radio1.channel') echo "$CONFIGURED_CHANNEL" ;;
        *) return 1 ;;
    esac
}
iw() {
    [ "$*" = 'dev' ] || return 1
    printf 'Interface phy0-ap0\nchannel 36 (5180 MHz), width: %s MHz\n' "$RUNNING_WIDTH"
    printf 'Interface phy1-ap0\nchannel %s\n' "$RUNNING_CHANNEL"
}
"""
            dispatch = dispatch.replace("set -eu\n", "set -eu\n" + radio_mock, 1)
            result = subprocess.run(
                ["sh", "-s", "--", "--health-port-profiles", "", "", ("36" if width else "") if channel5 is None else channel5,
                 channel, width, profile],
                input=dispatch,
                text=True,
                env=dict(os.environ, LAB=directory, WLAN_HEALTHY=str(int(wlan_healthy)),
                         CONFIGURED_CHANNEL=configured, RUNNING_CHANNEL=running,
                         CONFIGURED_WIDTH=configured_width, RUNNING_WIDTH=running_width),
            )
            assert (result.returncode == 0) == success
            return attestation.exists()

        run("health", "-:-")
        trial = root / "network-trial"
        trial.touch()
        run("health", "-:-")
        run("apply", "5:5", success=False)
        assert not (root / "state").exists()
        trial.unlink()
        stale_slot = root / "115.ports"
        stale_slot.write_text("0t 5t\n")
        run("apply", "5:5", success=False)
        assert (root / "100.vid").read_text().strip() == "100"
        assert not (root / "100.ports").read_text().strip()
        assert not (root / "state").exists()
        assert not (root / "runtime").exists()
        stale_slot.unlink()

        run("apply", "5:5")
        run("health", "5:5")
        assert check_combined_health("5:5", wlan_healthy=True, success=True)
        assert check_combined_health("5:5", True, True, width="11naht40")
        assert not check_combined_health("5:5", True, False, width="11naht40", channel5="")
        assert not check_combined_health("5:5", True, False, width="11naht40", running_width="80")
        assert not check_combined_health("5:5", True, False, width="11naht40", configured_width="80")
        assert check_combined_health("5:5", True, True, channel="6")
        assert not check_combined_health("5:5", True, False, channel="6", running="1")
        assert not check_combined_health("5:5", True, False, channel="6", configured="auto")
        assert check_combined_health("5:5", True, True, channel="auto", configured="auto", running="11")
        assert check_combined_health("5:5", wlan_healthy=False, success=False)
        assert not check_combined_health("5:-", wlan_healthy=True, success=False)
        run("health", "5:-", success=False)
        stale_slot.write_text("0t 5t\n")
        run("health", "5:5", success=False)
        stale_slot.unlink()
        snapshot = root / "snapshot"
        staged = root / "snapshot.ABC123"
        snapshot.write_text("old")
        staged.write_text("new")
        assert run_wlan_commit("-:-", staged, fail=True) != 0
        assert snapshot.read_text() == "old"
        assert (root / "wireless").read_text() == "old"
        run("health", "5:5")
        assert run_wlan_commit("-:-", staged, fail=False) == 0
        assert snapshot.read_text() == "new"
        assert (root / "wireless").read_text() == "new"
        run("health", "-:-")
        assert not (root / "state").exists()
        assert not (root / "runtime").exists()
    print("Port profile transaction tests passed")


if __name__ == "__main__":
    main()
