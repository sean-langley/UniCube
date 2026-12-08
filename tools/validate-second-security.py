#!/usr/bin/env python3
"""Validate an in-place personal-security change for an approved WLAN."""
import re
from pathlib import Path
from runpy import run_path

fields = run_path(str(Path(__file__).with_name("validate-wlan-add.py")))["fields"]
SECURITY_FIELDS = {
    "wpa.key.1.mgmt", "wpa3.support", "wpa3.transition",
    "pmf.status", "pmf.mode", "pmf.cipher",
    "sae.anti_clogging", "sae.sync", "wpa3.ft.status",
    "sae.psk.1.mac", "sae.psk.1.psk",
}


def validate(before, after, ssid="UniCube Second Pilot"):
    previous = fields(before)
    matches = [k[:-4] for k, v in previous.items()
               if re.fullmatch(r"aaa\.\d+\.ssid", k) and v == ssid]
    if len(matches) != 1:
        raise ValueError("missing or ambiguous authentication row for the approved WLAN")
    row = matches[0]
    # Transition mode can emit the same PSK once for each AKM.
    psk_prefix = row + "wpa.psk="
    psk_lines = [line for line in after.splitlines() if line.startswith(psk_prefix)]
    if len(psk_lines) == 2 and psk_lines[0] == psk_lines[1]:
        kept_psk = False
        lines = []
        for line in after.splitlines():
            if line.startswith(psk_prefix):
                if kept_psk:
                    continue
                kept_psk = True
            lines.append(line)
        after = "\n".join(lines)
    candidate = fields(after)
    allowed = {row + suffix for suffix in SECURITY_FIELDS}
    changed = {k for k in previous.keys() | candidate.keys()
               if previous.get(k) != candidate.get(k)}
    if not changed or changed - allowed:
        raise ValueError("push changes settings outside the approved WLAN security")
    auth = {k[len(row):]: v for k, v in candidate.items() if k.startswith(row)}
    if (
        auth.get("wpa") != "2" or auth.get("wpa.1.pairwise") != "CCMP"
        or auth.get("ft.status") != "disabled" or auth.get("radius.macacl.status") != "disabled"
        or auth.get("wpa.key.1.mgmt") != "SAE" or auth.get("wpa3.support") != "enabled"
        or auth.get("pmf.status") != "enabled" or auth.get("pmf.cipher") != "AES-128-CMAC"
        or auth.get("wpa3.ft.status", "disabled") != "disabled"
        or any(auth.get(k, "5") != "5" for k in ("sae.anti_clogging", "sae.sync"))
        or not re.fullmatch(r"[ -~]{8,63}", auth.get("wpa.psk", ""))
    ):
        raise ValueError("unsupported personal-security settings")
    transition = auth.get("wpa3.transition", "disabled")
    if transition == "disabled" and auth.get("pmf.mode") == "2":
        if ("sae.psk.1.mac" in auth or "sae.psk.1.psk" in auth) and (
            auth.get("sae.psk.1.mac") != "ff:ff:ff:ff:ff:ff"
            or auth.get("sae.psk.1.psk") != auth["wpa.psk"]
        ):
            raise ValueError("unexpected per-client SAE credential")
        return "sae"
    if (transition == "enabled" and auth.get("pmf.mode") == "1"
            and "sae.psk.1.mac" not in auth and "sae.psk.1.psk" not in auth):
        return "mixed"
    raise ValueError("unexpected transition or protected management frame mode")
