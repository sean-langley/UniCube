#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare explicit switch assignments in two private setparam captures."""
import argparse
import json
from pathlib import Path
import re


def extract(path, port):
    envelope = json.loads(path.read_text())
    if envelope.get("_type") != "setparam" or not isinstance(envelope.get("system_cfg"), str):
        raise ValueError("expected a decoded setparam capture")
    catalog = {}
    modes = {}
    pvid = None
    for line in envelope["system_cfg"].splitlines():
        key, _, value = line.partition("=")
        slot = re.fullmatch(r"switch\.vlan\.([0-9]+)\.id", key)
        membership = re.fullmatch(rf"switch\.vlan\.([0-9]+)\.port\.{port}\.mode", key)
        if slot:
            if not value.isascii() or not value.isdecimal() or not 1 <= int(value) <= 4094:
                raise ValueError("invalid VLAN ID")
            index = int(slot[1])
            if index in catalog or int(value) in catalog.values():
                raise ValueError("duplicate VLAN definition")
            catalog[index] = int(value)
        elif membership:
            index = int(membership[1])
            if index in modes or value not in {"tagged", "untagged", "exclude"}:
                raise ValueError("invalid or duplicate membership")
            modes[index] = value
        elif key == f"switch.port.{port}.pvid":
            if pvid is not None or not value.isascii() or not value.isdecimal() or not 1 <= int(value) <= 4094:
                raise ValueError("invalid or duplicate PVID")
            pvid = int(value)
    if not modes.keys() <= catalog.keys():
        raise ValueError("membership references an undefined VLAN slot")
    return envelope, {"pvid": pvid, "membership": {catalog[slot]: mode for slot, mode in modes.items()}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--port", type=int, default=2)
    args = parser.parse_args()
    try:
        old, before = extract(args.before, args.port)
        new, after = extract(args.after, args.port)
    except (ValueError, OSError) as error:
        parser.error(str(error))
    print(json.dumps({
        "port": args.port,
        "before": before,
        "after": after,
        "changed_envelope_fields": sorted(key for key in old.keys() | new.keys()
                                          if (key in old) != (key in new) or old.get(key) != new.get(key)),
    }, indent=2))


if __name__ == "__main__":
    main()
