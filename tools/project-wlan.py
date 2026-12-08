#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Extract one named WPA2 WLAN on one explicitly selected controller radio."""
import argparse
from pathlib import Path
import re


def project(raw, ssid, parent):
    entries = {}
    for line in raw.split("\n"):
        key, sep, value = line.partition("=")
        if not sep or not re.match(r"^(wireless|aaa)\.\d+\.", key):
            continue
        if key in entries:
            raise ValueError("duplicate WLAN field")
        entries[key] = value

    wireless = []
    for key, value in entries.items():
        match = re.fullmatch(r"(wireless\.\d+)\.ssid", key)
        if match and value == ssid and entries.get(match[1] + ".parent") == parent:
            wireless.append(match[1])
    if len(wireless) != 1:
        raise ValueError("expected one matching WLAN on the selected radio")
    wlan = wireless[0]
    devname = entries.get(wlan + ".devname")
    auth = [key[:-8] for key, value in entries.items()
            if key.endswith(".devname") and key.startswith("aaa.")
            and devname and value == devname and entries.get(key[:-8] + ".ssid") == ssid]
    if len(auth) != 1:
        raise ValueError("expected one matching authentication section")
    aaa = auth[0]
    required = {
        wlan: {"status": "enabled", "usage": "user"},
        aaa: {"status": "enabled", "wpa": "2", "wpa.key.1.mgmt": "WPA-PSK",
              "wpa.1.pairwise": "CCMP", "pmf.status": "disabled",
              "ft.status": "disabled", "radius.macacl.status": "disabled"},
    }
    if any(entries.get(prefix + "." + key) != value
           for prefix, checks in required.items() for key, value in checks.items()):
        raise ValueError("WLAN does not match the supported WPA2 lab profile")
    key = entries.get(aaa + ".wpa.psk", "")
    if not re.fullmatch(r"[ -~]{8,63}|[0-9a-fA-F]{64}", key) or not re.fullmatch(
        r"[A-Za-z0-9 -]{1,32}", ssid
    ):
        raise ValueError("unsupported lab SSID or key encoding")
    return {
        "wireless.1.ssid": ssid, "wireless.1.parent": parent, "wireless.1.usage": "user",
        "aaa.1.ssid": ssid, "aaa.1.wpa": "2", "aaa.1.wpa.key.1.mgmt": "WPA-PSK",
        "aaa.1.wpa.psk": key,
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--ssid", required=True)
    parser.add_argument("--radio", required=True, choices=("wifi0", "wifi1"))
    args = parser.parse_args()
    try:
        fields = project(args.capture.read_text(), args.ssid, args.radio)
    except ValueError as error:
        parser.exit(1, f"Rejected: {error}\n")
    for key, value in fields.items():
        print(f"{key}={value}")
