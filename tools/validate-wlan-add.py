#!/usr/bin/env python3
"""Validate a pilot-only delta. Reject unreviewed controller dependencies."""
import argparse
from pathlib import Path
import re

from runpy import run_path

project = run_path(str(Path(__file__).with_name("project-wlan.py")))["project"]


def fields(raw):
    result = {}
    for line in raw.splitlines():
        if not line or line.startswith("#"):
            continue
        name, sep, value = line.partition("=")
        if not sep or not name or name in result:
            raise ValueError("malformed or duplicate controller field")
        result[name] = value
    return result


def validate(before, after, pilot, new):
    old, updated = fields(before), fields(after)
    if pilot == new or new in (v for k, v in old.items() if k.endswith(".ssid")):
        raise ValueError("new SSID must be distinct and absent from the baseline")
    if any(updated.get(k) != v for k, v in old.items()):
        raise ValueError("the push changes an existing controller field")
    rows = {}
    for table in ("wireless", "aaa"):
        def row(config, name):
            matches = [m[1] for k, v in config.items() if v == name and
                       (m := re.fullmatch(rf"({table}\.\d+)\.ssid", k))]
            if len(matches) != 1:
                raise ValueError("expected exactly one row for each pilot")
            return matches[0]
        rows[table] = row(old, pilot), row(updated, new)
    additions = updated.keys() - old.keys()
    for table, (previous, added) in rows.items():
        if any(k.startswith(added + ".") for k in old):
            raise ValueError("the push extends an existing WLAN row")
        optional_changes = {"ssid", "devname", "wpa.psk"} if table == "aaa" else {"ssid", "devname", "id"}
        prior = {k[len(previous) + 1:]: v for k, v in old.items() if k.startswith(previous + ".")}
        current = {k[len(added) + 1:]: v for k, v in updated.items() if k.startswith(added + ".")}
        if prior.keys() != current.keys() or any(
            current[k] != v for k, v in prior.items() if k not in optional_changes
        ):
            raise ValueError("the new WLAN differs from the approved pilot profile")
    wl, auth = rows["wireless"][1], rows["aaa"][1]
    dev, wlan_id = updated.get(wl + ".devname", ""), updated.get(wl + ".id", "")
    if (not re.fullmatch(r"ath\d{1,3}", dev) or updated.get(auth + ".devname") != dev
            or not re.fullmatch(r"[0-9]{1,24}|[0-9a-fA-F]{24}", wlan_id)
            or any((k.endswith(".devname") and v == dev) or
                   (re.fullmatch(r"wireless\.\d+\.id", k) and v == wlan_id) for k, v in old.items())):
        raise ValueError("the new WLAN has an invalid or reused identity")
    dependencies = {k: updated[k] for k in additions
                    if not any(k.startswith(row + ".") for _, row in rows.values())}
    if dependencies:
        # Exact native-LAN dependency layout observed on the AirCube.
        # These values describe intent; no controller command is executed.
        if (old.get("bridge.1.devname") != "br0" or old.get("radio.1.phyname") != "wifi0"
                or old.get("bridge.1.port.3.devname") != "ath0" or dev != "ath1"
                or updated.get(auth + ".br.devname") != "br0"):
            raise ValueError("the push is outside the observed native-LAN layout")
        expected = {
            "bridge.1.port.4.devname": dev,
            "radio.1.virtual.1.devname": dev,
            "radio.1.virtual.1.mode": "master",
            "radio.1.virtual.1.status": "enabled",
            "netconf.5.autoip.status": "disabled",
            "netconf.5.devname": dev,
            "netconf.5.ip": "0.0.0.0",
            "netconf.5.promisc": "enabled",
            "netconf.5.status": "enabled",
            "netconf.5.up": "disabled",
            "qos.if.4.devname": dev,
            "qos.if.4.devspeed": "300",
            "qos.vap.2.devname": dev,
            "qos.vap.2.dwnlink.minspeed": "300",
            "qos.vap.2.id": "2",
            "qos.vap.2.uplink.1.devname": "eth0",
            "qos.vap.2.uplink.1.minspeed": "300",
            "qos.vap.2.uplink.2.devname": "eth1",
            "qos.vap.2.uplink.2.minspeed": "300",
            "qos.ebt.3.cmd": "PREROUTING --in-interface ath1 -j mark --mark-or 0x2000 --mark-target CONTINUE",
            "qos.ebt.4.cmd": "POSTROUTING --out-interface ath1 -j mark --mark-or 0x2000 --mark-target CONTINUE",
            "ebtables.3.cmd": "-t nat -A PREROUTING --in-interface ath1 -d BGA -j DROP",
            "ebtables.4.cmd": "-t nat -A POSTROUTING --out-interface ath1 -d BGA -j DROP",
        }
        if dependencies != expected:
            raise ValueError("unreviewed controller dependency")
    return project(after, new, "wifi0")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--pilot", required=True)
    parser.add_argument("--new", required=True)
    args = parser.parse_args()
    try:
        validate(args.baseline.read_text(), args.candidate.read_text(), args.pilot, args.new)
    except ValueError as error:
        parser.exit(1, f"Rejected: {error}\n")
    print("Validated one new WPA2 WLAN")
