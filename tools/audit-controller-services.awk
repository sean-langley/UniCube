# SPDX-License-Identifier: GPL-2.0-or-later
# Read-only projection. Do not copy the controller push or mgmt_cfg off the AP.
# Usage: awk -f audit-controller-services.awk system_cfg mgmt_cfg live-inventory
function reject(reason) {
    print "Rejected: " reason > "/dev/stderr"
    failed = 1
    exit 1
}
function report(section, type, reason) {
    printf "%-16s %-15s %s\n", section, type, reason
}
BEGIN { if (ARGC != 4) reject("expected controller system and management pushes plus an inventory") }
FNR == 1 { input++ }
/^[ \t]*($|#)/ { next }
{
    eq = index($0, "=")
    if (!eq) reject("malformed record")
    key = substr($0, 1, eq - 1)
    value = substr($0, eq + 1)
    if (key !~ /^[A-Za-z0-9_.-]+$/ || ((input SUBSEP key) in fields))
        reject("malformed or duplicate key")
    fields[input, key] = value
}
END {
    if (failed) exit 1
    if (input != 3 || fields[3, "board"] != "ubnt,aircube-ac")
        reject("expected a live AirCube AC inventory")

    if (fields[1, "sshd.status"] == "enabled" && fields[3, "dropbear"] == "running")
        report("SSH", "partial-match", "SSH is up; remote account and credential policy is not attested")
    else
        report("SSH", "unverified", "the controller setting and running SSH service do not establish equivalence")

    if (fields[1, "dnsmasq.status"] == "disabled" && fields[3, "dnsmasq"] == "absent")
        report("DHCP/DNS server", "match", "the controller wants this AP service disabled and the AP has no server")
    else
        report("DHCP/DNS server", "unverified", "server enablement does not match the checked AP profile")

    if (fields[1, "ntpclient.status"] == "enabled" && fields[3, "ntp"] == "running") {
        count = split(fields[3, "ntp.servers"], server, /[ \t]+/)
        for (i = 1; i <= count; i++) actual[server[i]]++
        wanted = 0
        same = count > 0
        for (item in fields) {
            split(item, parts, SUBSEP)
            if (parts[1] != 1 || parts[2] !~ /^ntpclient\.[0-9]+\.server$/)
                continue
            row = parts[2]
            sub(/\.server$/, "", row)
            if (fields[1, row ".status"] != "enabled") continue
            wanted++
            if (!actual[fields[item]]--) same = 0
        }
        if (same && count == wanted)
            report("NTP client", "match", "active service and controller server membership agree")
        else
            report("NTP client", "different", "active service uses a different server list")
    } else {
        report("NTP client", "unverified", "effective NTP service status not established")
    }

    report("Firewall", "unverified", fields[3, "firewall.rules"] == "present" ?
        "OpenWrt nftables rules are loaded; legacy controller flags do not establish rule equivalence" :
        "no equivalent firewall ruleset has been established")
    report("QoS and logging", "unverified", "traffic classification, logging and netconsole policies need translation")
    report("SNMP", "unverified", "no supported controller-to-OpenWrt SNMP policy mapping")
    if (fields[2, "led_enabled"] == "true" && fields[3, "led.control"] == "1")
        report("Status LED", "enabled", "controller preference enabled and UniCube can control the status LED")
    else
        report("Status LED", "unverified", "LED preference or local opt-in does not match the enabled path")
    print "Full configuration acknowledgment is outside the scope of this service audit."
}
