#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare controller config pushes and report section counts without values."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re


def parse(text):
    values = {}
    for line in text.splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        key, sep, value = line.partition("=")
        if not sep or not re.fullmatch(r"[A-Za-z][A-Za-z0-9_.-]*", key):
            raise ValueError("malformed configuration field")
        if key in values:
            raise ValueError("duplicate configuration field")
        values[key] = value
    return values


def changes(before, desired):
    return {key for key in before.keys() | desired.keys()
            if before.get(key) != desired.get(key)}


def compare(before, desired):
    before, desired = parse(before), parse(desired)
    sections = {}
    for key in changes(before, desired):
        section = key.partition(".")[0]
        counts = sections.setdefault(section, Counter())
        if key not in before:
            counts["added"] += 1
        elif key not in desired:
            counts["removed"] += 1
        else:
            counts["changed"] += 1
    return dict(sorted((section, dict(counts)) for section, counts in sections.items()))


def rename_only(before, desired, old, new, radio):
    """Admit only an in-place rename of one enabled WPA2 WLAN."""
    if old == new or not all(re.fullmatch(r"[A-Za-z0-9 -]{1,32}", name)
                              for name in (old, new)):
        return False
    before, desired = parse(before), parse(desired)
    wlan = [key.removesuffix(".ssid") for key, value in before.items()
            if re.fullmatch(r"wireless\.\d+\.ssid", key) and value == old
            and before.get(key.removesuffix(".ssid") + ".parent") == radio]
    if len(wlan) != 1:
        return False
    wlan = wlan[0]
    dev = before.get(wlan + ".devname")
    auth = [key.removesuffix(".ssid") for key, value in before.items()
            if re.fullmatch(r"aaa\.\d+\.ssid", key) and value == old
            and dev and before.get(key.removesuffix(".ssid") + ".devname") == dev]
    if len(auth) != 1:
        return False
    auth = auth[0]
    required = {
        wlan: {"status": "enabled", "usage": "user"},
        auth: {"status": "enabled", "wpa": "2", "wpa.key.1.mgmt": "WPA-PSK",
               "wpa.1.pairwise": "CCMP", "pmf.status": "disabled",
               "ft.status": "disabled", "radius.macacl.status": "disabled"},
    }
    if any(before.get(f"{row}.{key}") != value
           for row, fields in required.items() for key, value in fields.items()):
        return False
    credential = before.get(auth + ".wpa.psk", "")
    if not re.fullmatch(r"[ -~]{8,63}|[0-9a-fA-F]{64}", credential):
        return False
    permitted = {wlan + ".ssid", auth + ".ssid"}
    return changes(before, desired) == permitted and all(
        desired.get(key) == new for key in permitted
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("desired", type=Path)
    parser.add_argument("--baseline", type=Path,
                        help="previous controller push whose effect was independently verified")
    parser.add_argument("--rename", nargs=2, metavar=("OLD_SSID", "NEW_SSID"))
    parser.add_argument("--radio", choices=("wifi0", "wifi1"), default="wifi0")
    args = parser.parse_args()
    if args.rename and not args.baseline:
        parser.error("--rename requires a verified baseline")
    try:
        baseline = args.baseline.read_text() if args.baseline else ""
        desired = args.desired.read_text()
        report = {"baseline_supplied": args.baseline is not None,
                  "section_deltas": compare(baseline, desired)}
        if args.rename:
            report["rename_only"] = rename_only(baseline, desired, *args.rename, args.radio)
    except ValueError as error:
        parser.exit(1, f"Rejected: {error}\n")
    print(json.dumps(report, indent=2, sort_keys=True))
    if args.rename and not report["rename_only"]:
        raise SystemExit(1)
