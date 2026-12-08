#!/usr/bin/env python3
"""Model native SSID rename and rollback without an AP or a root shell."""
from pathlib import Path
import os
import subprocess
import tempfile

source = Path(__file__).resolve().parents[1] / "lab/native-wlan.sh"
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    (root / "pilot").mkdir()
    (root / "bin").mkdir()
    (root / "sys/br-lan/brif").mkdir(parents=True)
    config = root / "pilot/test.conf"
    config.write_text("interface=uc-test0\nbridge=br-lan\nssid=Lab Before\nwpa_passphrase=synthetic-key\n")
    board = root / "board"
    board.write_text("ubnt,aircube-ac\n")
    member = root / "sys/br-lan/brif/uc-test0"
    device = root / "sys/uc-test0"
    device.write_text("Lab Before\n")
    member.symlink_to(device)
    mock = """#!/bin/sh
set -eu
if [ "${0##*/}" = iw ]; then
    printf '\\tssid '
    cat "$LAB/sys/uc-test0"
    exit 0
fi
case "$*" in
  *config_remove*) rm -f "$LAB/sys/br-lan/brif/uc-test0" "$LAB/sys/uc-test0" ;;
  *config_add*)
    ssid=$(sed -n 's/^ssid=//p' "$LAB/pilot/test.conf")
    if [ "$ssid" = "Lab Rejected" ]; then exit 1; fi
    printf '%s\\n' "$ssid" > "$LAB/sys/uc-test0"
    ln -s "$LAB/sys/uc-test0" "$LAB/sys/br-lan/brif/uc-test0"
    ;;
  *) exit 2 ;;
esac
"""
    for filename in ("iw", "ubus"):
        path = root / "bin" / filename
        path.write_text(mock)
        path.chmod(0o700)
    chgrp = root / "bin/chgrp"
    chgrp.write_text("#!/bin/sh\nexit 0\n")
    chgrp.chmod(0o700)
    health = root / "health"
    health.write_text('#!/bin/sh\n[ -L "$LAB/sys/br-lan/brif/uc-test0" ]\n')
    health.chmod(0o700)
    helper = root / "native-wlan.sh"
    helper.write_text(source.read_text()
                      .replace("/tmp/sysinfo/board_name", str(board))
                      .replace("/sys/class/net", str(root / "sys"))
                      .replace("PATH=/usr/sbin:/usr/bin:/sbin:/bin", f"PATH={root}/bin:/usr/bin:/bin"))
    helper.chmod(0o700)
    env = dict(os.environ, LAB=str(root))

    def run(action, text, ok=True):
        result = subprocess.run([str(helper), action], input=text,
                                text=True, env=env, capture_output=True, timeout=12)
        assert (result.returncode == 0) == ok, result.stderr
        return result.stderr

    original = config.read_bytes()
    assert run("--attest", "Lab Before\nsynthetic-key\n") == ""
    run("--rename", "Lab Before\nLab After\nwrong-key\n", ok=False)
    assert config.read_bytes() == original
    run("--rename", "Lab Before\nLab After\nsynthetic-key\n")
    run("--attest", "Lab After\nsynthetic-key\n")
    assert "bridge=br-lan\n" in config.read_text()
    before_failed = config.read_bytes()
    assert "Restored" in run("--rename", "Lab After\nLab Rejected\nsynthetic-key\n", ok=False)
    assert config.read_bytes() == before_failed
    run("--attest", "Lab After\nsynthetic-key\n")
    assert not (root / "pilot/rename").exists()
    print("Verified native pilot rename, key gate, and rollback after failed hostapd activation")

    guard = root / "native-guard.sh"
    guard.write_text(source.with_name(guard.name).read_text().replace("sleep 1", ":"))
    guard.chmod(0o700)
    protected = root / "protected"
    protected.write_text('#!/bin/sh\n[ ! -f "$LAB/protected-failed" ]\n')
    protected.chmod(0o700)
    restore = root / "restore"
    restore.write_text('#!/bin/sh\n: > "$LAB/restored"\n')
    restore.chmod(0o700)
    (root / "pilot/rename").mkdir()
    for protected_failed in (False, True):
        (root / "restored").unlink(missing_ok=True)
        if protected_failed:
            (root / "protected-failed").touch()
        result = subprocess.run([str(guard)], env=env, capture_output=True, timeout=10)
        assert result.returncode != 0
        assert (root / "restored").exists()
    print("Verified independent rollback on a stalled rename or protected-state failure")
