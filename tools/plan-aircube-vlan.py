#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Plan one tagged AirCube AC test VLAN from a read-only switch inventory."""
import argparse
import json
from pathlib import Path
import re
import shlex


class Rejected(ValueError):
    pass


PVIDS = {0: 0, 1: 0, 2: 1, 3: 1, 4: 2, 5: 1, 6: 0}
PORTS = {1: {"0t", "2", "3", "5"}, 2: {"0t", "4"}}
MANAGEMENT_ROUTE = re.compile(r"default via \S+ dev br-lan(?: |$)")


def preview(inventory, vlan, downstream_port=None):
    if not 3 <= vlan <= 4094:
        raise Rejected("test VLAN must be from 3 through 4094")
    if re.findall(r"^board: (.+)$", inventory, re.M) != ["ubnt,aircube-ac"]:
        raise Rejected("expected an AirCube AC inventory")
    if not re.search(r"^switch0: .*\(Atheros AR8327\), ports: 7 \(cpu @ 0\), vlans: 4096$",
                     inventory, re.M):
        raise Rejected("unexpected switch driver or CPU port")
    if re.findall(r"^\s+enable_vlan: (\d+)$", inventory, re.M) != ["1"]:
        raise Rejected("switch VLAN mode must already be enabled")

    pvids = re.findall(r"^Port (\d+):\n(?:[ \t]+(?!pvid:)[^\n]*\n)*[ \t]+pvid: (\d+)$", inventory, re.M)
    if len(pvids) != len(PVIDS) or {int(p): int(v) for p, v in pvids} != PVIDS:
        raise Rejected("live port PVIDs differ from the verified topology")
    vlans = re.findall(r"^VLAN (\d+):\n[ \t]+vid: (\d+)\n[ \t]+ports: (.*)$",
                       inventory, re.M)
    if len(vlans) != len(PORTS) or len(re.findall("^VLAN ", inventory, re.M)) != len(PORTS):
        raise Rejected("expected exactly the two baseline hardware VLANs")
    if {int(slot): (int(vid), set(ports.split())) for slot, vid, ports in vlans} != {
        vid: (vid, ports) for vid, ports in PORTS.items()
    }:
        raise Rejected("live VLAN IDs or membership differ from the verified topology")

    config = {}
    for line in inventory.splitlines():
        if line.startswith("network."):
            key, value = line.split("=", 1)
            if key in config:
                raise Rejected("duplicate network inventory field")
            config[key] = shlex.split(value)
    expected = {
        "network.lan.device": ["br-lan"],
        "network.wan.device": ["eth0.2"],
        "network.wan6.device": ["eth0.2"],
        "network.@switch[0].name": ["switch0"],
        "network.@switch[0].enable_vlan": ["1"],
    }
    if any(config.get(key) != value for key, value in expected.items()):
        raise Rejected("saved switch or protected network binding differs")
    bridges = [key.removesuffix(".name") for key in config
               if key.endswith(".name") and config[key] == ["br-lan"]]
    if len(bridges) != 1 or config.get(bridges[0] + ".type") != ["bridge"] or (
        config.get(bridges[0] + ".ports") != ["eth0.1"]
    ):
        raise Rejected("saved management bridge does not uniquely resolve to eth0.1")
    sections = {key for key, value in config.items() if value == ["switch_vlan"]
                and key.count(".") == 1}
    saved = {}
    for section in sections:
        slot = config.get(section + ".vlan", [])
        if len(slot) != 1 or not slot[0].isdigit() or int(slot[0]) in saved:
            raise Rejected("invalid or duplicate saved VLAN slot")
        if config.get(section + ".device") != ["switch0"] or (
            config.get(section + ".vid", slot) != slot
        ):
            raise Rejected("saved VLAN target or slot-to-VID mapping differs")
        members = config.get(section + ".ports", [])
        saved[int(slot[0])] = set(" ".join(members).split())
    if saved != PORTS:
        raise Rejected("saved VLAN membership differs from the live baseline")
    defaults = [line for line in inventory.splitlines() if line.startswith("default ")]
    if len(defaults) != 1 or not MANAGEMENT_ROUTE.match(defaults[0]):
        raise Rejected("expected a single wired management default route")
    if any(f"eth0.{vlan}" in values for values in config.values()):
        raise Rejected("test VLAN device already referenced by saved configuration")

    port = 2
    path_check = "upstream test VID tagged on the AirCube uplink"
    if downstream_port is not None:
        if downstream_port not in (3, 5):
            raise Rejected("direct-laptop test requires AirCube switch port 3 or 5")
        link = re.findall(rf"^port:{downstream_port} link:(up|down)(?: .*)?$", inventory, re.M)
        if link != ["down"]:
            raise Rejected("selected downstream port needs one fresh link-down observation")
        port = downstream_port
        path_check = "confirm the port is spare before connecting the VLAN-capable test laptop"

    return {
        "preview_only": True,
        "switch_vlan": {"device": "switch0", "vlan": vlan, "vid": vlan, "ports": ["0t", f"{port}t"]},
        "isolated_bridge": {"name": "br-uc-test", "member": f"eth0.{vlan}", "ip_addresses": []},
        "rollback": {"remove_test_vlan_slot": vlan, "remove_test_device": f"eth0.{vlan}",
                     "verify_baseline_vlans": [1, 2], "verify_baseline_pvids": PVIDS},
        "pvid_changes": [],
        "existing_vlan_changes": [],
        "requires": [path_check,
                     "independent management and rollback before live switch apply"],
    }


def staged_switch_batch(inventory, vlan, downstream_port):
    """Produce uncommitted UCI commands for the validated spare-port trial."""
    if downstream_port is None:
        raise Rejected("staging requires a spare downstream port")
    plan = preview(inventory, vlan, downstream_port)
    row = plan["switch_vlan"]
    section = f"network.unicube_trial_{vlan}"
    if any(line.startswith((section + "=", section + ".")) for line in inventory.splitlines()):
        raise Rejected("test section name is already in use")
    members = ' '.join(row['ports'])
    commands = [f"set {section}=switch_vlan",
                f"set {section}.device={row['device']}",
                f"set {section}.vlan={row['vlan']}",
                f"set {section}.vid={row['vid']}",
                f"set {section}.ports='{members}'"]
    return "\n".join(commands) + "\n"


def tagged_profile(inventory, vlans, downstream_port):
    """Plan tagged transit on a spare LAN port while retaining native VLAN 1."""
    if not vlans or len(vlans) != len(set(vlans)):
        raise Rejected("the profile requires distinct tagged VLAN IDs")
    if downstream_port not in (3, 5):
        raise Rejected("select AirCube switch port 3 or 5")
    rows = []
    for vid in sorted(vlans):
        row = preview(inventory, vid, downstream_port)["switch_vlan"]
        # Transit between the designated uplink and spare LAN port stays in hardware.
        row["ports"] = ["2t", f"{downstream_port}t"]
        rows.append(row)
    return {
        "preview_only": True,
        "native_vlan": 1,
        "downstream_hardware_port": downstream_port,
        "switch_vlans": rows,
        "rollback": {"remove_added_slots": sorted(vlans),
                     "verify_baseline_vlans": [1, 2], "verify_baseline_pvids": PVIDS},
        "requires": ["upstream switch already permits the tagged VLANs",
                     "independent wired management and rollback before live apply"],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inventory", type=Path)
    parser.add_argument("--vlan", type=int, action="append", required=True)
    parser.add_argument("--tagged-profile", action="store_true",
                        help="preview tagged transit while retaining native VLAN 1")
    parser.add_argument("--downstream-port", type=int,
                        help="plan for a direct laptop on a verified spare hardware port")
    parser.add_argument("--uci-batch", action="store_true",
                        help="emit uncommitted switch-only staging commands")
    args = parser.parse_args()
    try:
        inventory = args.inventory.read_text()
        if args.tagged_profile:
            if args.uci_batch:
                raise Rejected("tagged profile support is preview-only")
            print(json.dumps(tagged_profile(inventory, args.vlan, args.downstream_port), indent=2))
            return
        if len(args.vlan) != 1:
            raise Rejected("multiple VLAN IDs require --tagged-profile")
        vlan = args.vlan[0]
        if args.uci_batch:
            print(staged_switch_batch(inventory, vlan, args.downstream_port), end="")
            return
        result = preview(inventory, vlan, args.downstream_port)
    except ValueError as error:
        parser.exit(1, f"Rejected: {error}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
