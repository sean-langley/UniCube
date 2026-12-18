"""Exercise rollback after the lock snapshot moves but the WLAN snapshot does not."""

from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

source = (Path(__file__).resolve().parents[1] / "lab/wlan-edit-apply.sh").read_text()
rollback = source[source.index("rollback() {"):source.index("stage=preflight")]
finish = source[source.index("finish() {"):source.index("trap finish EXIT")]
start = source.index("    uci commit wireless", source.index("stage=multicast-acl"))
commit = source[start:source.index("\nfi", start)]
program = r"""
set -eu
work=work
root=root
lock_config=lock-config
lock_snapshot=next-lock
port_profile=${TEST_PORT_PROFILE:-}
snapshot=next-wlan
dirty=1
operation=multicast
stage=test
attest=pass
lib=.
uci() { :; }
pass() { :; }
restart() { :; }
wait_live() { :; }
replay_5g_beacons() { :; }
apply_isolation() { :; }
apply_steering() { :; }
replay_existing_locks() { :; }
restore_pilot() { :; }
verify_edited_radius() { :; }
cp() {
    if [ "$FAIL_LOCK_RESTORE" = 1 ] && [ "$2" = work/lock-config.original ]; then
        return 1
    fi
    command cp "$@"
}
logger() { printf '%s\n' "$*" > recovery-log; }
mv() {
    if [ "$2" = next-wlan ] && [ "$1" = -f ]; then
        touch reached-wlan-save
        test "$FAIL_SAVE" = 0 || return 1
    fi
    command mv "$@"
}
""" + rollback + finish + "trap finish EXIT\n" + commit
for original, replacement in (
    ("/etc/config/wireless", "wireless"),
    ("/etc/unicube/client-locks", "ledger"),
    ("/etc/unicube/wlan-edit-config", "saved-wlan"),
):
    program = program.replace(original, replacement)

for prior_lock, fail, fail_restore, port_profile in (
    (True, True, False, ""), (False, True, False, ""),
    (True, False, False, ""), (True, True, True, ""),
    (True, True, False, "-:99"), (True, False, False, "-:99"),
):
    with TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "work").mkdir()
        (root / "root/candidate").mkdir(parents=True)
        for name, value in {
            "work/wireless": "old radio", "work/interfaces": "old WLANs",
            "work/locks.original": "old ledger", "work/acl-prior": "",
            "wireless": "new radio", "ledger": "new ledger",
            "saved-wlan": "old WLAN snapshot", "next-wlan": "new WLAN snapshot",
            "next-lock": "new lock snapshot",
        }.items():
            (root / name).write_text(value)
        if prior_lock:
            (root / "work/lock-config.original").write_text("old lock snapshot")
            (root / "lock-config").write_text("old lock snapshot")
        helper = root / "port-profiles.sh"
        helper.write_text(
            '#!/bin/sh\nset -eu\n'
            'test "$*" = "apply -:99"\n'
            'test "$UNICUBE_PORT_LOCK_HELD" = 1\n'
            'test "$(cat lock-config)" = "new lock snapshot"\n'
            'touch reached-wlan-save\n'
            'test "$FAIL_SAVE" = 0\n'
            'mv -f "$UNICUBE_PORT_SNAPSHOT" saved-wlan\n'
        )
        helper.chmod(0o700)
        result = subprocess.run(
            ["sh", "-s"], input=(
                f"export FAIL_SAVE={int(fail)} FAIL_LOCK_RESTORE={int(fail_restore)} "
                f"TEST_PORT_PROFILE='{port_profile}'\n" + program
            ),
            cwd=root, text=True,
        )
        assert (result.returncode != 0) == fail
        assert (root / "reached-wlan-save").exists()
        assert (root / "saved-wlan").read_text() == (
            "old WLAN snapshot" if fail else "new WLAN snapshot"
        )
        assert (root / "wireless").read_text() == ("old radio" if fail else "new radio")
        assert (root / "ledger").read_text() == ("old ledger" if fail else "new ledger")
        lock = root / "lock-config"
        if fail_restore:
            assert "WLAN edit rollback failed" in (root / "recovery-log").read_text()
            assert lock.read_text() == "new lock snapshot"
        elif fail and not prior_lock:
            assert not lock.exists()
        else:
            assert lock.read_text() == ("old lock snapshot" if fail else "new lock snapshot")
print("Combined WLAN and client-lock snapshot rollback passed")
