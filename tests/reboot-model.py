#!/usr/bin/env python3
"""Model reboot by discarding runtime bridge, hostapd, and watchdog state."""
from pathlib import Path
import json
import os
import shutil
import subprocess
import tempfile
import time

LAB = Path(__file__).resolve().parents[1] / "lab"
MOCK = r'''
import json, os, pathlib, subprocess, sys
root = pathlib.Path(os.environ["UC_TEST_ROOT"])
name, *args = sys.argv
dev = root / "sys/class/net"
bridge = dev / "br-uc-test"
member = bridge / "brif/uc-test0"
iface = dev / "uc-test0"
name = pathlib.Path(name).name
if name == "ip":
    if "route" in args:
        print("default via 192.0.2.1 dev br-lan")
    if "addr" in args and (root / ("address-" + args[-1])).exists():
        print(f"8: {args[-1]}    inet 192.0.2.10/24")
    if "add" in args:
        (bridge / "bridge").mkdir(parents=True)
        (bridge / "brif").mkdir()
elif name == "iw":
    config = root / "tmp/unicube-pilot-wlan/test.conf"
    on_five = args[1] == "phy0-ap0" or (
        args[1] == "uc-test0" and config.exists() and "hw_mode=a" in config.read_text()
    )
    if on_five and not (root / "wrong-channel").exists():
        print("channel 36 (5180 MHz), width: 80 MHz, center1: 5210 MHz")
    else:
        print("channel 1 (2412 MHz)")
    if args[1] == "uc-test0":
        print("ssid UniCube-Reboot")
elif name == "jsonfilter":
    data = json.load(sys.stdin)
    val = data.get("status", data.get("running"))
    print(json.dumps(val) if isinstance(val, bool) else val)
elif name == "ubus":
    _, obj, method, *params = args
    if obj == "service" and method == "set":
        command = json.loads(params[0])["instances"]["timer"]["command"]
        subprocess.Popen(command, stdin=subprocess.DEVNULL,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    elif obj == "service" and method == "list":
        print(json.dumps({"running": True}))
    elif obj == "hostapd" and method == "config_add":
        conf = pathlib.Path(json.loads(params[0])["config"])
        assert "ssid=UniCube-Reboot" in conf.read_text()
        iface.mkdir()
        member.symlink_to(iface)
    elif obj == "hostapd" and method == "config_remove":
        member.unlink(missing_ok=True)
        if iface.exists():
            iface.rmdir()
    elif obj == "hostapd.uc-test0" and method == "get_status":
        print(json.dumps({"status": "ENABLED" if member.exists() else "DISABLED"}))
'''

with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    mocks = root / "bin"
    mocks.mkdir()
    (root / "tmp/sysinfo").mkdir(parents=True)
    (root / "etc").mkdir()
    (root / "tmp/sysinfo/board_name").write_text("ubnt,aircube-ac\n")
    dev = root / "sys/class/net"
    bridge = dev / "br-uc-test"
    (bridge / "bridge").mkdir(parents=True)
    (bridge / "brif").mkdir()
    for name in ("ip", "iw", "ubus", "jsonfilter"):
        target = mocks / name
        target.write_text("#!/usr/bin/env python3\n" + MOCK)
        target.chmod(0o755)
    (mocks / "chgrp").write_text("#!/bin/sh\nexit 0\n")
    (mocks / "chgrp").chmod(0o755)
    for source in LAB.glob("*.sh"):
        code = source.read_text().replace("/sys/class/net", str(dev))
        code = code.replace("/proc/net/vlan", f"{root}/proc/net/vlan")
        code = code.replace("/tmp/", f"{root}/tmp/").replace(
            "/etc/unicube-isolated-wlan", f"{root}/etc/unicube-isolated-wlan")
        code = code.replace("PATH=/usr/sbin:/usr/bin:/sbin:/bin",
                            f"PATH={mocks}:" + os.environ["PATH"])
        dest = root / source.name
        dest.write_text(code)
        dest.chmod(0o755)

    env = dict(os.environ, UC_TEST_ROOT=str(root))
    def invoke(script, *args, data=None, ok=True):
        result = subprocess.run([str(root / script), *args], input=data, text=True,
                                capture_output=True, env=env, timeout=15)
        assert (result.returncode == 0) == ok, result.stderr
        return result.stdout

    def await_removal():
        for _ in range(40):
            if not (root / "tmp/unicube-pilot-wlan").exists():
                return
            time.sleep(0.1)
        raise AssertionError("watchdog did not remove runtime state")

    helper = "isolated-wlan.sh"
    records = "UniCube-Reboot\nsynthetic-wpa2-key\n"
    state_dir = root / "etc/unicube-isolated-wlan"
    saved = state_dir / "wlan"
    invoke(helper, "--commit", ok=False)
    assert not saved.exists()
    invoke(helper, data=records)
    invoke(helper, "--commit", ok=False)
    assert not saved.exists()
    invoke(helper, "--confirm")
    invoke(helper, "--commit")
    assert saved.read_text() == records and saved.stat().st_mode & 0o777 == 0o600
    invoke("wlan-state.sh", "save", str(state_dir), data="a\nshort\n", ok=False)
    assert saved.read_text() == records
    invoke(helper, "--stop")
    await_removal()
    shutil.rmtree(bridge)
    assert not (dev / "uc-test0").exists()

    invoke("restore-isolated-wlan.sh")
    assert (bridge / "brif/uc-test0").is_symlink()
    assert (root / "tmp/unicube-pilot-wlan/durable-active").exists()
    invoke(helper, "--stop")
    await_removal()
    saved.write_text("UniCube-Reboot\nshort\n")
    invoke("restore-isolated-wlan.sh", ok=False)
    assert not (dev / "uc-test0").exists()
    print("Passed confirmation gate, atomic replacement, simulated reboot restore, and corruption rejection")

    vlan_dir = root / "proc/net/vlan"
    vlan_dir.mkdir(parents=True)
    tagged = dev / "eth0.70"
    tagged.mkdir()
    member = bridge / "brif/eth0.70"
    member.symlink_to(tagged)
    vlan_info = vlan_dir / "eth0.70"
    vlan_info.write_text("eth0.70  VID: 70\nDevice: eth1\n")
    invoke(helper, "--tagged-bridge", "eth0.70", data=records, ok=False)
    vlan_info.write_text("eth0.70  VID: 71\nDevice: eth0\n")
    invoke(helper, "--tagged-bridge", "eth0.70", data=records, ok=False)
    vlan_info.write_text("eth0.70  VID: 70\nDevice: eth0\n")
    invoke(helper, data=records, ok=False)
    invoke(helper, "--tagged-bridge", "eth0.1", data=records, ok=False)
    unexpected = bridge / "brif/unexpected"
    unexpected.symlink_to(tagged)
    invoke(helper, "--tagged-bridge", "eth0.70", data=records, ok=False)
    unexpected.unlink()
    for name in ("br-uc-test", "eth0.70"):
        address = root / ("address-" + name)
        address.touch()
        invoke(helper, "--tagged-bridge", "eth0.70", data=records, ok=False)
        address.unlink()
    invoke(helper, "--tagged-bridge", "eth0.70", data=records)
    assert (bridge / "brif/uc-test0").is_symlink()
    member.unlink()
    invoke(helper, "--confirm", ok=False)
    member.symlink_to(tagged)
    invoke(helper, "--confirm")
    previous = saved.read_text()
    invoke(helper, "--commit", ok=False)
    invoke(helper, "--attest", data=records, ok=False)
    assert saved.read_text() == previous
    invoke(helper, "--stop")
    await_removal()
    assert list((bridge / "brif").iterdir()) == [member]
    print("Passed tagged bridge identity, isolation, temporary lease and cleanup checks")

    member.unlink()
    mismatch = root / "wrong-channel"
    mismatch.touch()
    invoke(helper, "--5ghz", data=records, ok=False)
    mismatch.unlink()
    invoke(helper, "--5ghz", data=records)
    invoke(helper, "--attest-5ghz", data=records, ok=False)
    invoke(helper, "--confirm")
    invoke(helper, "--attest", data=records, ok=False)
    invoke(helper, "--attest-5ghz", data=records)
    invoke(helper, "--commit", ok=False)
    mismatch.touch()
    invoke(helper, "--attest-5ghz", data=records, ok=False)
    invoke(helper, "--stop")
    await_removal()
    assert saved.read_text() == previous
    print("Passed 5 GHz channel checks, lease-only attestation, and cleanup")
