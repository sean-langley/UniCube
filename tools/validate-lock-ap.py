#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate and map a one-client Lock to AP ACL delta."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re

ENTRY = re.compile(r"(macacl\.[0-9]+)\.acl\.([0-9]+)\.(status|type|mac)")
MAC = re.compile(r"(?:[0-9a-f]{2}:){5}[0-9a-f]{2}")


def split_config(config):
    other = Counter()
    entries = {}
    rows = {}
    for line in config.splitlines():
        match = ENTRY.fullmatch(line.partition("=")[0])
        if not match:
            other[line] += 1
            key, _, value = line.partition("=")
            if re.fullmatch(r"macacl\.[0-9]+\.(?:status|devname|acl\.status|acl\.policy)", key):
                if key in rows:
                    raise ValueError("duplicate ACL row field")
                rows[key] = value
            continue
        row, index, field = match.groups()
        entry = entries.setdefault((row, index), {})
        if field in entry:
            raise ValueError("duplicate ACL entry field")
        entry[field] = line.partition("=")[2]
    denied = set()
    for (row, _), entry in entries.items():
        if (set(entry) != {"status", "type", "mac"} or
                entry["status"] != "enabled" or entry["type"] != "lock2ap"):
            raise ValueError("unexpected ACL entry")
        mac = entry["mac"].lower()
        if not MAC.fullmatch(mac) or int(mac[:2], 16) & 1 or mac == "00:00:00:00:00:00":
            raise ValueError("invalid client MAC")
        if any(rows.get(f"{row}.{key}") != expected for key, expected in
               (("status", "enabled"), ("acl.status", "enabled"), ("acl.policy", "deny"))):
            raise ValueError("expected an enabled deny ACL")
        device = rows.get(row + ".devname", "")
        if not re.fullmatch(r"ath[0-9]+", device) or sum(
                key.endswith(".devname") and value == device for key, value in rows.items()
        ) != 1 or (device, mac) in denied:
            raise ValueError("ambiguous ACL device or duplicate client")
        denied.add((device, mac))
    return other, denied


def preview(before, after):
    old_rows, old_acl = split_config(before)
    new_rows, new_acl = split_config(after)
    if old_rows != new_rows:
        raise ValueError("configuration changed outside lock entries")
    return acl_delta(old_acl, new_acl)


def acl_delta(old_acl, new_acl):
    removed, added = old_acl - new_acl, new_acl - old_acl
    if len({mac for _, mac in removed | added}) > 1:
        raise ValueError("expected changes for at most one client")
    return {"add_deny": sorted(added), "remove_deny": sorted(removed)}


def live_plan(before, after, inventory, applied=None):
    """Resolve controller VAP names against a fresh local SSID/band inventory."""
    # First validate the immutable settings against the approved baseline.
    approved, old_acl = split_config(before)
    incoming, desired_acl = split_config(after)
    if approved != incoming:
        raise ValueError("configuration changed outside lock entries")
    if applied is not None:
        applied_rows, old_acl = split_config(applied)
        if applied_rows != approved:
            raise ValueError("saved ACL state does not match the approved configuration")
    delta = acl_delta(old_acl, desired_acl)
    controller = {}
    for line in after.splitlines():
        key, _, value = line.partition("=")
        match = re.fullmatch(r"wireless\.([0-9]+)\.(devname|parent|ssid)", key)
        if match:
            index, field = match.groups()
            row = controller.setdefault(index, {})
            if field in row:
                raise ValueError("duplicate controller WLAN field")
            row[field] = value

    plan = []
    for field, action in (("add_deny", "add"), ("remove_deny", "remove")):
        for device, mac in delta[field]:
            rows = [row for row in controller.values() if row.get("devname") == device]
            if len(rows) != 1 or rows[0].get("parent") not in ("wifi0", "wifi1") or not rows[0].get("ssid"):
                raise ValueError("unknown or ambiguous controller WLAN")
            row = rows[0]
            phy = "phy1" if row["parent"] == "wifi0" else "phy0"
            matches = [entry["interface"] for entry in inventory
                       if entry["ssid"] == row["ssid"] and
                       re.fullmatch(phy + r"-ap[0-2]", entry["interface"])]
            if len(matches) != 1:
                raise ValueError("unknown or ambiguous live WLAN")
            plan.append({"interface": matches[0], "action": action, "mac": mac})
    return plan


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("approved", type=Path)
    parser.add_argument("incoming", type=Path)
    parser.add_argument("--inventory", type=Path, help="JSON list of live interface and SSID pairs")
    parser.add_argument("--applied", type=Path, help="last applied configuration for sequential lock deltas")
    args = parser.parse_args()
    try:
        if args.applied and not args.inventory:
            raise ValueError("--applied requires --inventory")
        before, after = args.approved.read_text(), args.incoming.read_text()
        result = (live_plan(before, after, json.loads(args.inventory.read_text()),
                            args.applied.read_text() if args.applied else None)
                  if args.inventory else preview(before, after))
        print(json.dumps(result, indent=2))
    except (ValueError, OSError, KeyError, TypeError) as error:
        parser.exit(1, f"Rejected: {error}\n")
