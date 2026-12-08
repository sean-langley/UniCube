#!/usr/bin/env python3
"""Validate the observed AirCube native-LAN controller layout."""
import re
from pathlib import Path
from runpy import run_path

shared = run_path(str(Path(__file__).with_name("validate-wlan-add.py")))
fields = shared["fields"]


def plan(before, after):
    old, new = fields(before), fields(after)
    expected = dict(old)
    for name, offsets, special in (
        ("wireless", (1, 3), {"ssid", "id", "devname", "l2_isolation"}),
        ("aaa", (1, 3), {"ssid", "id", "devname", "bss_transition", "iapp_key", "wpa.psk"}),
    ):
        source, target = (f"{name}.{index}." for index in offsets)
        for key, value in old.items():
            if key.startswith(source):
                suffix = key[len(source):]
                expected[target + suffix] = new.get(target + suffix) if suffix in special else value
    required = {
        "wireless.3.ssid": "UniCube Second Pilot", "wireless.3.devname": "ath2",
        "wireless.3.l2_isolation": "enabled", "aaa.3.ssid": "UniCube Second Pilot",
        "aaa.3.devname": "ath2", "aaa.3.bss_transition": "enabled",
    }
    if any(new.get(k) != v for k, v in required.items()):
        raise ValueError("new SSID settings differ from the test profile")
    identity = new.get("wireless.3.id", "")
    if (not re.fullmatch(r"[0-9]{1,24}|[a-fA-F0-9]{24}", identity)
            or identity == old.get("wireless.1.id") or identity != new.get("aaa.3.id")):
        raise ValueError("invalid new WLAN identity")

    def copy(source, dest, transform):
        for k, v in old.items():
            if k.startswith(source):
                expected[dest + k[len(source):]] = transform(v)

    for source, target in (("qos.if.3.", "qos.if.4."), ("macacl.1.", "macacl.2."),
                           ("qos.vap.1.", "qos.vap.2.")):
        copy(source, target, lambda value: value)
        copy(source, source, lambda value: "ath2" if value == "ath0" else value)
    expected["qos.vap.2.id"] = "2"
    for i in (1, 2):
        copy(f"qos.ebt.{i}.", f"qos.ebt.{i+2}.", lambda v: v.replace("0x1000", "0x2000"))
        copy(f"qos.ebt.{i}.", f"qos.ebt.{i}.", lambda v: v.replace("ath0", "ath2"))
        copy(f"ebtables.{i}.", f"ebtables.{i+2}.", lambda v: v)
        copy(f"ebtables.{i}.", f"ebtables.{i}.", lambda v: v.replace("ath0", "ath2"))
    copy("netconf.4.", "netconf.6.", lambda value: "ath2" if value == "ath0" else value)
    expected.update({
        "bridge.1.port.5.devname": "ath2", "radio.1.virtual.2.devname": "ath2",
        "radio.1.virtual.2.status": "enabled", "radio.1.virtual.2.mode": "master",
    })
    if expected != new:
        raise ValueError("unexpected live delta: " + ", ".join(sorted(
            k for k in expected.keys() | new.keys() if expected.get(k) != new.get(k))))
    profile = shared["project"](after, "UniCube Second Pilot", "wifi0")
    denied = []
    for key, value in new.items():
        match = re.fullmatch(r"macacl\.1\.acl\.(\d+)\.mac", key)
        if match:
            prefix = "macacl.1.acl." + match[1]
            if (not re.fullmatch(r"(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}", value)
                    or new.get(prefix + ".status") != "enabled"
                    or new.get(prefix + ".type") != "lock2ap"):
                raise ValueError("unsupported ACL entry")
            denied.append(value)
    if not denied or new.get("macacl.1.acl.policy") != "deny":
        raise ValueError("expected the observed controller deny list")
    return profile["aaa.1.wpa.psk"], denied
