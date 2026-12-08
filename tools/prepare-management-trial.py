#!/usr/bin/env python3
"""Validate an authenticated push against an approved five-WLAN baseline."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import runpy

planner = runpy.run_path(str(Path(__file__).with_name("plan-aircube-management.py")))
management = re.compile(
    r"netconf\.1\.(?:ip|netmask)|dhcpc\.1\.(?:status|devname)|"
    r"route\.1\.(?:status|devname|ip|netmask|gateway)|"
    r"resolv\.nameserver\.[1-4]\.(?:ip|status)"
)


def split_config(text):
    addressing, remaining = [], []
    for line in text.splitlines():
        key = line.partition("=")[0]
        (addressing if management.fullmatch(key) else remaining).append(line)
    return addressing, Counter(remaining)


def plan(approved, incoming):
    _, previous = split_config(approved["system_cfg"])
    addressing, current = split_config(incoming["system_cfg"])
    if previous != current:
        raise ValueError("unexpected change outside management addressing")
    def stable_management(config):
        return [line for line in config["mgmt_cfg"].splitlines()
                if not line.startswith("cfgversion=")]
    if stable_management(approved) != stable_management(incoming):
        raise ValueError("controller enrollment settings changed")
    seen = set()
    for line in addressing:
        key, _, value = line.partition("=")
        if key in seen:
            raise ValueError("duplicate management field")
        seen.add(key)
        if key.endswith(".status") and key.startswith("resolv."):
            if value != "disabled" or key.removesuffix(".status") + ".ip" in {
                item.partition("=")[0] for item in addressing
            }:
                raise ValueError("unsupported resolver status")
    required = ["bridge.1.devname", "dhcpc.status", "netconf.1.devname",
                "netconf.1.status", "netconf.1.up", "netconf.1.autoip.status"]
    for key in required:
        matches = [line for line in current if line.startswith(key + "=")]
        if len(matches) != 1 or current[matches[0]] != 1:
            raise ValueError("missing or ambiguous bridge field")
        addressing.extend(matches)
    desired = planner["desired_management"]("\n".join(addressing))
    commands = ["delete network.lan." + key
                for key in ("ipaddr", "netmask", "gateway", "dns", "peerdns", "defaultroute")]
    commands.append("set network.lan.proto=" + desired["proto"])
    if desired["proto"] == "dhcp":
        commands.extend(["set network.lan.peerdns=1", "set network.lan.defaultroute=1"])
    else:
        commands.extend("set network.lan." + key + "=" + desired[key]
                        for key in ("ipaddr", "gateway"))
        commands.extend("add_list network.lan.dns=" + addr for addr in desired["dns"])
    return "\n".join(commands) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("approved", type=Path)
    parser.add_argument("incoming", type=Path)
    args = parser.parse_args()
    try:
        print(plan(json.loads(args.approved.read_text()),
                   json.loads(args.incoming.read_text())), end="")
    except (KeyError, ValueError, OSError) as exc:
        parser.exit(1, f"Rejected: {exc}\n")
