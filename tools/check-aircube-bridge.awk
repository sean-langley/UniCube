# SPDX-License-Identifier: GPL-2.0-or-later
# Read-only planner. Keep the first input (system_cfg) on the AP.
# Usage: awk -f check-aircube-bridge.awk system_cfg local-inventory
function reject(reason) {
    print "Rejected: " reason > "/dev/stderr"
    failed = 1
    exit 1
}
function expect(key, value) {
    if (!(key in desired) || desired[key] != value)
        reject("unsupported controller field: " key)
}
function live(key, value) {
    if (!(key in local) || local[key] != value)
        reject("live topology differs at: " key)
}
BEGIN { if (ARGC != 3) reject("expected a push and a live inventory") }
FNR == 1 { input++ }
/^[ \t]*($|#)/ { next }
{
    delimiter = index($0, "=")
    if (!delimiter) reject("malformed input record")
    key = substr($0, 1, delimiter - 1)
    value = substr($0, delimiter + 1)
    if (key !~ /^[A-Za-z0-9_.-]+$/) reject("malformed input key")
    if (input == 1) {
        if (key in desired) reject("duplicate controller field")
        desired[key] = value
    } else {
        if (key in local) reject("duplicate inventory field")
        local[key] = value
    }
}
END {
    if (failed) exit 1
    if (input != 2) reject("expected two nonempty inputs")
    live("board", "ubnt,aircube-ac")
    live("lan.device", "br-lan")
    live("lan.proto", "static")
    if (local["lan.cidr"] !~ /^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+\/24$/ ||
        local["lan.gateway"] !~ /^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$/)
        reject("expected one live /24 management address and gateway")
    split(local["lan.cidr"], address, "/")
    live("lan.stp", "0")
    live("lan.cpu_member", "1")
    live("wan.device", "eth0.2")
    live("wan.in_lan_bridge", "0")
    live("vlan.enabled", "1")
    live("vlan.1.ports", "0t 2 3 5")
    live("vlan.2.ports", "0t 4")
    live("port.2.pvid", "1")
    live("port.3.pvid", "1")
    live("port.4.pvid", "2")
    live("port.5.pvid", "1")
    live("uplink", "up")
    live("wired_management.port", "2")
    expect("bridge.status", "enabled")
    expect("bridge.1.devname", "br0")
    expect("bridge.1.stp.status", "disabled")
    expect("bridge.1.port.1.devname", "eth0")
    expect("bridge.1.port.2.devname", "eth1")
    expect("bridge.1.port.3.devname", "ath0")
    expect("wireless.1.devname", "ath0")
    expect("wireless.1.parent", "wifi0")
    expect("wireless.1.status", "enabled")
    expect("wireless.1.usage", "user")
    expect("netconf.1.devname", "br0")
    expect("netconf.1.ip", address[1])
    expect("netconf.1.netmask", "255.255.255.0")
    for (i = 2; i <= 3; i++) {
        prefix = "netconf." i "."
        expect(prefix "devname", "eth" (i - 2))
        expect(prefix "ip", "0.0.0.0")
        expect(prefix "status", "enabled")
        expect(prefix "up", "enabled")
        expect(prefix "autoip.status", "disabled")
    }
    expect("route.1.devname", "br0")
    expect("route.1.ip", "0.0.0.0")
    expect("route.1.gateway", local["lan.gateway"])
    expect("vlan.status", "disabled")
    expect("switch.status", "disabled")
    for (key in desired) {
        if (key ~ /^bridge\.[0-9]+\./ && key !~ /^bridge\.1\./)
            reject("additional controller bridge")
        if (key ~ /^bridge\.1\.port\.[0-9]+\./ && key !~ /^bridge\.1\.port\.[123]\.devname$/)
            reject("additional bridge membership or port setting")
        if (key ~ /^wireless\.[0-9]+\./ && key !~ /^wireless\.1\./)
            reject("additional controller WLAN")
        if ((key ~ /^vlan\.[0-9]+\./) || (key ~ /^switch\.[0-9]+\./))
            reject("controller requests switch or VLAN programming")
        if (key ~ /^dhcpc\.[0-9]+\.status$/ && desired[key] == "enabled")
            reject("controller requests an active DHCP client")
    }
    print "Management address, default gateway, and bridge STP match."
    print "Proposed native WLAN binding: controller ath0 to AirCube br-lan."
    print "Controller eth0 projects to native LAN uplink switch port 2."
    print "Controller eth1 projects to native LAN downstream switch ports 3 and 5."
    print "All three share the tagged CPU link eth0.1. WAN port 4 stays on eth0.2."
    print "Full push acknowledgment remains blocked pending verification of other sections."
}
