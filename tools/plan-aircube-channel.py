#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Preview one fixed-channel or channel-width change using a read-only AirCube AC inventory."""
import argparse
import json
from pathlib import Path
import re


class Rejected(ValueError):
    pass


RADIOS = {"2g": ("radio1", "phy1"), "5g": ("radio0", "phy0")}
FIVE_GHZ_BLOCKS = ((36, 40, 44, 48), (149, 153, 157, 161))
WIDTHS = {"2g": {20: "HT20"}, "5g": {20: "VHT20", 40: "VHT40", 80: "VHT80"}}


def channel_blocks(band, width):
    if band == "2g":
        return [(1,), (6,), (11,)]
    count = width // 20
    return [block[start:start + count] for block in FIVE_GHZ_BLOCKS
            for start in range(0, len(block), count)]


def single(pattern, text, error):
    matches = re.findall(pattern, text, re.M)
    if len(matches) != 1:
        raise Rejected(error)
    return matches[0]


def frequency(band, channel):
    return (2407 if band == "2g" else 5000) + 5 * channel


def usable_block(channels, band, block, mode, width):
    for index, channel in enumerate(block):
        mhz = frequency(band, channel)
        row = channels.get(channel)
        if not row or row[0] != mhz or row[1].strip():
            return False
        # Reject extra rows such as No IR, radar, or other restrictions.
        details = [line.strip() for line in row[2].splitlines() if line.strip()]
        if len(details) != 2 or not re.fullmatch(r"Maximum TX power: \d+(?:\.\d+)? dBm", details[0]):
            return False
        if not details[1].startswith("Channel widths: "):
            return False
        required = {20: "20MHz", 40: ("HT40+", "HT40-")[index % 2],
                    80: mode}[width]
        if required not in details[1].split()[2:]:
            return False
    return True


def preview(inventory, band, target, target_width=None, target_power=None):
    radio, phy = RADIOS[band]
    if re.findall(r"^board: (.+)$", inventory, re.M) != ["ubnt,aircube-ac"]:
        raise Rejected("expected AirCube AC inventory")

    def option(option_name):
        return single(rf"^wireless\.{radio}\.{option_name}='([^']+)'$", inventory,
                      f"expected one saved {option_name} value")

    mode = option("htmode")
    width = next((mhz for mhz, htmode in WIDTHS[band].items() if htmode == mode), None)
    if option("band") != band or width is None:
        raise Rejected("saved band or width differs from the supported baseline")
    if re.findall(rf"^wireless\.{radio}\.disabled='([^']+)'$", inventory, re.M) not in ([], ["0"]):
        raise Rejected("radio is disabled or saved status is ambiguous")
    current = option("channel")
    if not current.isdecimal():
        raise Rejected("saved channel is not fixed")
    current = int(current)

    country = single(r"^global\ncountry ([A-Z]{2}):", inventory,
                     "missing or ambiguous global regulatory country")
    phy_country = single(rf"^{phy.replace('phy', 'phy#')}\ncountry ([A-Z]{{2}}):", inventory,
                         "missing or ambiguous PHY regulatory country")
    saved_country = re.findall(rf"^wireless\.{radio}\.country='([^']+)'$", inventory, re.M)
    if phy_country != country or saved_country not in ([], [country]):
        raise Rejected("saved, global, and PHY country evidence disagree")

    live = single(rf"^{phy.replace('phy', 'phy#')}\n([ \t]+Interface [\s\S]*?)(?=^phy#|^wireless\.)",
                  inventory, "missing or ambiguous active PHY")
    aps = re.findall(
        r"^[ \t]+Interface ([\w.-]+)\n[ \t]+type AP\n[ \t]+channel (\d+) "
        r"\((\d+) MHz\), width: (\d+) MHz, center1: (\d+) MHz$", live, re.M,
    )
    current_block = next((block for block in channel_blocks(band, width) if current in block), None)
    if current_block is None:
        raise Rejected("current channel is outside the supported plan")
    center = sum(frequency(band, ch) for ch in current_block) // len(current_block)
    if not aps or len(aps) != len(re.findall(r"^[ \t]+Interface ", live, re.M)) or any(
        tuple(map(int, row[1:])) != (current, frequency(band, current), width, center) for row in aps
    ):
        raise Rejected("active interfaces disagree with the saved channel or width")

    physical = single(rf"^channels: {phy}\n([\s\S]*?)(?=^channels: |\Z)", inventory,
                      "missing or ambiguous PHY channel capability list")
    rows = re.findall(r"^[ \t]*\* (\d+) MHz \[(\d+)\]([^\n]*)\n"
                      r"([\s\S]*?)(?=^[ \t]*\* |^Band |\Z)", physical, re.M)
    channels = {int(ch): (int(mhz), flags, details) for mhz, ch, flags, details in rows}
    if len(channels) != len(rows):
        raise Rejected("duplicate channels in the PHY capabilities")
    if not usable_block(channels, band, current_block, mode, width):
        raise Rejected("current channel cannot be used as a verified rollback target")
    target_width = width if target_width is None else target_width
    target_mode = WIDTHS[band].get(target_width)
    if target_mode is None:
        raise Rejected("requested width is outside the supported band policy")
    allowed = [block for block in channel_blocks(band, target_width)
               if usable_block(channels, band, block, target_mode, target_width)]
    requested = next((block for block in allowed if target in block), None)
    if requested is None:
        raise Rejected("requested channel or its full width is outside the verified non-DFS plan")

    stage, rollback = [], []
    if target != current:
        stage.append(f"set wireless.{radio}.channel={target}")
        rollback.append(f"set wireless.{radio}.channel={current}")
    if target_mode != mode:
        stage.append(f"set wireless.{radio}.htmode={target_mode}")
        rollback.append(f"set wireless.{radio}.htmode={mode}")

    power = None
    if target_power is not None:
        saved_power = re.findall(rf"^wireless\.{radio}\.txpower='([^']+)'$", inventory, re.M)
        if len(saved_power) > 1 or (saved_power and not re.fullmatch(r"[0-9]{1,2}", saved_power[0])):
            raise Rejected("saved transmit power is ambiguous")
        ceilings = [float(re.search(r"Maximum TX power: ([0-9.]+) dBm", channels[ch][2])[1])
                    for ch in requested]
        ceiling = min(ceilings)
        if not 1 <= target_power <= ceiling:
            raise Rejected("requested transmit power exceeds the verified channel block limit")
        original = int(saved_power[0]) if saved_power else None
        power = {"saved_dbm": original, "requested_dbm": target_power,
                 "channel_block_limit_dbm": ceiling}
        if original != target_power:
            stage.append(f"set wireless.{radio}.txpower={target_power}")
            rollback.append(f"set wireless.{radio}.txpower={original}" if original is not None
                            else f"delete wireless.{radio}.txpower")

    center = sum(frequency(band, ch) for ch in requested) // len(requested)
    return {
        "preview_only": True,
        "country": country,
        "radio": radio,
        "width_mhz": target_width,
        "htmode": target_mode,
        "rollback_htmode": mode,
        "affected_interfaces": [row[0] for row in aps] if stage else [],
        "channel": {"current": current, "proposed": target,
                    "proposed_center_mhz": center},
        "allowed_channels": [channel for block in allowed for channel in block],
        "rollback_channel": current,
        "power": power,
        "stage_uci": stage,
        "rollback_uci": rollback,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inventory", type=Path)
    parser.add_argument("--band", choices=RADIOS, required=True)
    parser.add_argument("--channel", type=int, required=True)
    parser.add_argument("--width", type=int, choices=(20, 40, 80))
    parser.add_argument("--txpower", type=int, help="preview fixed transmit power in dBm")
    args = parser.parse_args()
    try:
        result = preview(args.inventory.read_text(), args.band, args.channel, args.width, args.txpower)
    except (ValueError, OSError) as error:
        parser.exit(1, f"Rejected: {error}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
