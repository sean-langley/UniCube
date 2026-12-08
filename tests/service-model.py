#!/usr/bin/env python3
"""Check procd command construction without changing the host's services."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
MOCK = r'''
config_load() { :; }
config_get() {
    eval "value=\${opt_$3-\${4-}}"
    export "$1=$value"
}
config_get_bool() { config_get "$@"; }
procd_open_instance() { echo instance; }
procd_set_param() { printf '%s\n' "$*"; }
procd_append_param() { printf '%s\n' "$*"; }
procd_close_instance() { :; }
logger() { :; }
'''

with tempfile.TemporaryDirectory() as directory:
    tx = Path(directory)
    state = tx / "state"
    state.mkdir()
    board = tx / "board"
    board.write_text("ubnt,aircube-ac\n")
    helper = tx / "managed-wlan.sh"
    helper.touch(mode=0o700)
    saved_wlan = tx / "wlan"
    saved_wlan.touch()
    init = (ROOT / "openwrt/files/unicube.init").read_text()
    init = init.replace("/etc/unicube", str(state))
    init = init.replace("/tmp/sysinfo/board_name", str(board))
    init = init.replace("/usr/libexec/unicube-lab/managed-wlan.sh", str(helper))
    restore = (ROOT / "lab/unicube-isolated-wlan.init").read_text()
    restore = restore.replace("/etc/unicube-isolated-wlan/wlan", str(saved_wlan))

    def run(service, ok=True, **options):
        defaults = {
            "controller": "192.0.2.1", "address": "192.0.2.2", "mac": "02:00:00:00:00:01",
            "managed_ssid": "Lab-Before", "managed_rename": "Lab-After",
        }
        defaults.update(options)
        import os
        env = dict(os.environ, **{f"opt_{k}": str(v) for k, v in defaults.items()})
        result = subprocess.run(["sh", "-c", MOCK + service + "\nstart_service"],
                                capture_output=True, text=True, env=env)
        assert (result.returncode == 0) == ok, (result.returncode, result.stderr)
        return result.stdout

    assert not run(init)
    assert "-d " not in run(init, enabled=1)
    assert "command -R" in run(init, enabled=1)
    assert "command -R" not in run(init, enabled=1, radio_stats=0)
    assert "command -R" in run(init, enabled=1, radio_stats=1)
    assert not run(init, ok=False, enabled=1, managed=1)
    (state / "session").write_text("lab\n")
    (state / "managed-baseline").write_text("lab\n")
    (state / "managed-baseline.mgmt").touch()
    assert not run(init, ok=False, enabled=1, managed=1, enroll=1)
    assert not run(init, ok=False, enabled=1, managed=1, led=1)
    assert "command -r -p Lab-Before " in run(init, enabled=1, managed=1)
    assert "command -N Lab-After" in run(init, enabled=1, managed=1)
    assert "command -b" not in run(init, enabled=1, managed=1)
    assert not run(init, ok=False, enabled=1, allow_restart=1)
    assert "command -b /sbin/reboot" in run(init, enabled=1, managed=1, allow_restart=1)
    board.write_text("example,other-board\n")
    assert not run(init, ok=False, enabled=1, managed=1)
    assert not run(restore, enabled=1, managed=1)
    assert not run(restore, enabled=0, managed=1, managed_restore=1)
    assert "restore-isolated-wlan.sh" in run(restore, enabled=1, managed=1, managed_restore=1)
    print("Verified disabled defaults, legacy inform, managed prerequisites, and independent restore opt-in")
