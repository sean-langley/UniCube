#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline preview for one new WPA2 BSS. Never imports UCI or runs commands."""

import argparse
import json
from pathlib import Path
import re


class Rejected(ValueError):
    pass


def fields(source):
    result = {}
    for line in source.splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        name, separator, value = line.partition("=")
        if not separator or name in result:
            raise Rejected("malformed or duplicate field")
        result[name] = value
    return result


def preview(topology, push, radio, network, protected_bridge):
    topology = fields(topology)
    push = fields(push)
    if not all(re.fullmatch(r"[a-zA-Z0-9_]+", name) for name in (radio, network)):
        raise Rejected("invalid local UCI radio or network name")

    def option(name):
        return topology.get(name, "").strip("'")

    if option(f"wireless.{radio}") != "wifi-device" or option(
        f"wireless.{radio}.disabled"
    ) not in ("", "0"):
        raise Rejected("target radio is missing or disabled")
    if option(f"network.{network}") != "interface":
        raise Rejected("target network does not exist")
    bridge = option(f"network.{network}.device")
    if not bridge or bridge == protected_bridge or network in ("lan", "wan", "wan6"):
        raise Rejected("target would attach the test SSID to management or uplink")
    if not any(
        value == "device" and option(f"{key}.type") == "bridge"
        and option(f"{key}.name") == bridge
        for key, value in topology.items() if key.startswith("network.")
    ):
        raise Rejected("target has no existing bridge")
    if "wireless.unicube_test" in topology:
        raise Rejected("test section already exists")

    allowed = {
        "wireless.1.ssid", "wireless.1.parent", "wireless.1.usage",
        "aaa.1.ssid", "aaa.1.wpa", "aaa.1.wpa.key.1.mgmt", "aaa.1.wpa.psk",
    }
    if set(push) != allowed or push["wireless.1.usage"] != "user":
        raise Rejected("expected a projection containing exactly one user WLAN")
    if not re.fullmatch(r"wifi\d+", push["wireless.1.parent"]):
        raise Rejected("invalid controller radio identifier")
    ssid, key = push["wireless.1.ssid"], push["aaa.1.wpa.psk"]
    if ssid != push["aaa.1.ssid"] or not 1 <= len(ssid.encode()) <= 32:
        raise Rejected("invalid or inconsistent SSID")
    if push["aaa.1.wpa"] != "2" or push["aaa.1.wpa.key.1.mgmt"] != "WPA-PSK":
        raise Rejected("only WPA2 personal is supported")
    if not re.fullmatch(r"[ -~]{8,63}|[0-9a-fA-F]{64}", key):
        raise Rejected("invalid WPA2 key length or encoding")
    return {
        "operation": "add", "package": "wireless", "section": "unicube_test",
        "type": "wifi-iface", "bridge": bridge,
        "options": {"mode": "ap", "device": radio, "network": network,
                    "ssid": ssid, "encryption": "psk2", "key": "[redacted]"},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("topology", type=Path)
    parser.add_argument("push", type=Path)
    parser.add_argument("--radio", required=True, help="operator-selected local UCI radio")
    parser.add_argument("--network", required=True)
    parser.add_argument("--management-bridge", required=True)
    args = parser.parse_args()
    try:
        plan = preview(args.topology.read_text(), args.push.read_text(),
                       args.radio, args.network, args.management_bridge)
    except Rejected as error:
        parser.exit(1, f"Rejected: {error}\n")
    print(json.dumps(plan, indent=2))


if __name__ == "__main__":
    main()
