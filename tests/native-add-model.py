#!/usr/bin/env python3
"""Exercise the second-BSS apply and rollback with mock hostapd and netdev state."""
from pathlib import Path
import os
import subprocess
import tempfile

source = Path(__file__).resolve().parents[1] / "lab/native-add-wlan.sh"
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for name in ("pilot", "bin", "sys/br-lan/brif"):
        (root / name).mkdir(parents=True, exist_ok=True)
    (root / "board").write_text("ubnt,aircube-ac\n")
    pilot = root / "pilot/test.conf"
    pilot.write_text("ssid=Existing Pilot\n")
    (root / "health").write_text('#!/bin/sh\n[ "$1" = uc-test1 ] && [ -f "$LAB/pilot/test.conf" ]\n')
    (root / "health").chmod(0o700)
    for command, script in {
        "chgrp": "exit 0",
        "sleep": "exit 0",
        "jsonfilter": """case "$*" in
            *status*) cat ;;
            *phy*) cat >/dev/null; echo phy1 ;;
            *ssid*) cat >/dev/null; sed -n 's/^ssid=//p' "$LAB/pilot/second.conf" ;;
            *) exit 2 ;;
        esac""",
        "hostapd_cli": """printf 'wpa=2\\nrsn_pairwise_cipher=CCMP\\n'
            sed -n 's/^wpa_key_mgmt=/key_mgmt=/p' "$LAB/pilot/second.conf" """,
        "iw": """printf '\\tssid '; sed -n 's/^ssid=//p' "$LAB/pilot/second.conf" """,
        "ubus": """case "$*" in
            *config_add*) touch "$LAB/sys/uc-test1"
                ln -s "$LAB/sys/uc-test1" "$LAB/sys/br-lan/brif/uc-test1" ;;
            *config_remove*) rm "$LAB/sys/br-lan/brif/uc-test1" "$LAB/sys/uc-test1" ;;
            *get_status*) [ ! -e "$LAB/fail" ] && echo ENABLED || echo DISABLED ;;
            *) exit 2 ;;
        esac""",
    }.items():
        binary = root / "bin" / command
        binary.write_text("#!/bin/sh\n" + script + "\n")
        binary.chmod(0o700)
    helper = root / "helper"
    helper.write_text(source.read_text()
                      .replace("/tmp/sysinfo/board_name", str(root / "board"))
                      .replace("/sys/class/net", str(root / "sys"))
                      .replace("PATH=/usr/sbin:/usr/bin:/sbin:/bin", f"PATH={root}/bin:/usr/bin:/bin"))
    helper.chmod(0o700)
    env = dict(os.environ, LAB=tmp)

    def run(ssid, *options):
        return subprocess.run([str(helper), "--create", *options], input=f"{ssid}\nsynthetic-key\n",
                              text=True, env=env, timeout=5).returncode

    assert run("Existing Pilot") != 0
    (root / "fail").touch()
    assert run("Second Pilot") != 0
    assert not (root / "sys/uc-test1").exists()
    assert not (root / "pilot/second.conf").exists()
    assert not (root / "pilot/add-lock").exists()
    (root / "fail").unlink()
    assert run("Second Pilot") == 0
    assert run("Second Pilot") == 0
    assert pilot.read_text() == "ssid=Existing Pilot\n"
    conf = root / "pilot/second.conf"
    for mode, pmf, akm in (("sae", "2", "SAE"), ("mixed", "1", "WPA-PSK SAE")):
        options = ("1", "2", "1", pmf, "0", mode)
        assert run("Second Pilot", *options) == 0
        generated = conf.read_text()
        assert f"wpa_key_mgmt={akm}\n" in generated
        assert f"ieee80211w={pmf}\n" in generated
        assert "sae_pwe=2\n" in generated
        conf.write_text(generated.replace("sae_pwe=2\n", ""))
        assert run("Second Pilot", *options) == 0
        assert conf.read_text() == generated
    print("Passed SAE-only and mixed-mode password-element configuration and migration")
    print("Passed second WLAN activation, replay, and failed-activation rollback")

from runpy import run_path
validate = run_path(str(source.parents[1] / "tools/validate-wlan-add.py"))["validate"]
baseline = """wireless.1.ssid=Existing Pilot
wireless.1.parent=wifi0
wireless.1.status=enabled
wireless.1.usage=user
wireless.1.devname=ath0
wireless.1.id=6
aaa.1.ssid=Existing Pilot
aaa.1.status=enabled
aaa.1.devname=ath0
aaa.1.wpa=2
aaa.1.wpa.key.1.mgmt=WPA-PSK
aaa.1.wpa.1.pairwise=CCMP
aaa.1.pmf.status=disabled
aaa.1.ft.status=disabled
aaa.1.radius.macacl.status=disabled
aaa.1.wpa.psk=synthetic-key
"""
added = baseline.replace("wireless.1.", "wireless.2.").replace("aaa.1.", "aaa.2.")
added = added.replace("Existing Pilot", "Second Pilot").replace("ath0", "ath1").replace("id=6", "id=7")
validate(baseline, baseline + added, "Existing Pilot", "Second Pilot")
for push in (baseline + added + "netconf.5.ip=192.0.2.10\n",
             baseline + added.replace("wifi0", "wifi1"),
             baseline + added.replace("id=7", "id=6")):
    try:
        validate(baseline, push, "Existing Pilot", "Second Pilot")
    except ValueError:
        continue
    raise AssertionError("out-of-scope push accepted")
print("Passed strict second-WLAN delta validation and rejection checks")
