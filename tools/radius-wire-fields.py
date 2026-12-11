#!/usr/bin/env python3
"""List relevant Enterprise wire keys without printing their values."""

import re
import sys

enterprise_field = re.compile(
    r"aaa\.[0-9]{1,5}\.(?:radius\.(?:auth|acct)\.[0-9]{1,3}\."
    r"(?:ip|port|secret|ca_cert|client_cert|private_key|private_key_passwd)"
    r"|wpa\.key\.[0-9]{1,3}\.mgmt|wpa\.1\.pairwise|pmf\.(?:mode|status)"
    r"|dynamic_vlan|nas_identifier|interim_update\.(?:status|interval))"
)

for line in sys.stdin:
    key, separator, _ = line.partition("=")
    if separator and enterprise_field.fullmatch(key):
        print(key)
