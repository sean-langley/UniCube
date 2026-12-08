#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Translate one UniFi management interface into a read-only OpenWrt plan."""
import argparse
from ipaddress import IPv4Address, IPv4Interface
import json
from pathlib import Path
import re


class Rejected(ValueError):
    pass


def fields(text):
    result = {}
    for line in text.splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        key, separator, value = line.partition("=")
        if not separator or key in result or not re.fullmatch(r"[A-Za-z][A-Za-z0-9_.-]*", key):
            raise Rejected("malformed or duplicate controller field")
        result[key] = value
    return result


def rows(config, label):
    return sorted({key.rsplit(".", 1)[0] for key in config
                   if re.fullmatch(rf"{label}\.[0-9]+\.devname", key)})


def address(value):
    result = IPv4Address(value)
    if result.is_unspecified or result.is_loopback or result.is_multicast or result.is_link_local:
        raise Rejected("unsupported management IPv4 address")
    return result


def desired_management(push):
    config = fields(push)
    if config.get("bridge.1.devname") != "br0":
        raise Rejected("expected the AirCube controller management bridge")
    interfaces = [row for row in rows(config, "netconf") if config[row + ".devname"] == "br0"]
    if len(interfaces) != 1:
        raise Rejected("expected exactly one controller management interface")
    row = interfaces[0]
    if any(config.get(row + "." + option) != value for option, value in (
        ("status", "enabled"), ("up", "enabled"), ("autoip.status", "disabled")
    )):
        raise Rejected("unsupported management interface status or automatic fallback")

    dhcp = [row for row in rows(config, "dhcpc") if config.get(row + ".status") == "enabled"]
    dhcp_fields = {key for key in config if key.startswith("dhcpc.")}
    routes = [route for route in rows(config, "route")
              if config[route + ".devname"] == "br0" and config.get(route + ".status") == "enabled"]
    dns_rows = sorted((int(match[1]), value) for key, value in config.items()
                      if (match := re.fullmatch(r"resolv\.nameserver\.([0-9]+)\.ip", key)))
    dns = [str(address(value)) for _, value in dns_rows]
    if len(dns) > 4 or len(dns) != len(set(dns)):
        raise Rejected("duplicate or too many explicit resolvers")

    if dhcp:
        if (len(dhcp) != 1 or config[dhcp[0] + ".devname"] != "br0" or
                config.get("dhcpc.status") != "enabled" or
                dhcp_fields != {"dhcpc.status", dhcp[0] + ".status", dhcp[0] + ".devname"} or
                config.get(row + ".ip") != "0.0.0.0" or
                config.get(row + ".netmask") not in (None, "0.0.0.0") or routes or dns):
            raise Rejected("mixed or unsupported DHCP management settings")
        return {"proto": "dhcp", "peerdns": "1", "defaultroute": "1"}

    if dhcp_fields - {"dhcpc.status"} or len(routes) != 1:
        raise Rejected("expected one static default route and no DHCP instances")
    route = routes[0]
    if config.get(route + ".ip") != "0.0.0.0" or config.get(route + ".netmask", "0.0.0.0") != "0.0.0.0":
        raise Rejected("management route is not the default route")
    interface = IPv4Interface((str(address(config.get(row + ".ip", ""))),
                               config.get(row + ".netmask", "")))
    gateway = address(config.get(route + ".gateway", ""))
    if (interface.network.prefixlen >= 31 or gateway not in interface.network or
            interface.ip in (interface.network.network_address, interface.network.broadcast_address) or
            gateway in (interface.ip, interface.network.network_address, interface.network.broadcast_address)):
        raise Rejected("static address and gateway must be distinct usable hosts on the same subnet")
    return {"proto": "static", "ipaddr": str(interface), "gateway": str(gateway), "dns": dns}


def preview(push, current):
    if current.get("device") != "br-lan" or current.get("proto") not in ("static", "dhcp"):
        raise Rejected("expected the verified AirCube br-lan management interface")
    desired = desired_management(push)
    if desired["proto"] == "static":
        owned = ("proto", "ipaddr", "gateway", "dns")
        matches = all(current.get(option) == desired[option] for option in owned)
        remove = []
    else:
        stale = [key for key in ("ipaddr", "netmask", "gateway", "dns") if current.get(key)]
        matches = (current["proto"] == "dhcp" and not stale and all(
            current.get(key, "1") == "1" for key in ("peerdns", "defaultroute")))
        remove = stale
    return {
        "preview_only": True,
        "interface": "network.lan",
        "device": "br-lan",
        "desired": desired,
        "set": {} if matches else desired,
        "remove": remove,
        "mismatched": [
            option for option in desired if current.get(option, None) != desired[option]
        ] if not matches else [],
        "no_op": matches,
        "requires_independent_rollback": not matches,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("push", type=Path)
    parser.add_argument("inventory", type=Path)
    args = parser.parse_args()
    try:
        result = preview(args.push.read_text(), json.loads(args.inventory.read_text()))
    except (ValueError, OSError) as error:
        parser.exit(1, f"Rejected: {error}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
