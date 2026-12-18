"""Check that projecting a validated LAN profile preserves lock scope."""

from pathlib import Path
import shlex
import subprocess
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
agent = (root / "src/agent.c").read_text()
start = agent.index("static void remove_port_vlan_matrix(")
end = agent.index("static void format_port_profiles(", start)
shape_start = agent.index("static bool project_management_shape(")
shape_end = agent.index("static bool static_snapshot_values(", shape_start)
scope_start = agent.index("static bool scoped_lock_delta_with_live_rssi(")
scope_end = agent.index("static bool lock_delta_with_live_rssi(", scope_start)
dhcp_start = agent.index("static bool dhcp_port_scope(")
remove_start = agent.index("static void remove_static_records(")
remove_end = agent.index("static bool management_trial_pending(", remove_start)
dhcp_end = agent.index("static void update_led_override(", dhcp_start)

program = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "config-scope.h"
#include "lock.h"
#include "switch.h"
''' + agent[start:end] + r'''
#define WLAN_SNAPSHOT "/snapshot"
#define WLAN "aaa.1.ssid=Production\n"
#define ACL "macacl.1.devname=ath1\nmacacl.1.status=enabled\n" \
            "macacl.1.acl.status=enabled\nmacacl.1.acl.policy=deny\n"
#define ENTRY "macacl.1.acl.1.status=enabled\nmacacl.1.acl.1.type=lock2ap\n" \
              "macacl.1.acl.1.mac=02:00:00:7c:24:99\n"
#define VLANS "switch.vlan.status=enabled\nswitch.vlan.1.id=1\nswitch.vlan.2.id=99\n"
#define LAN2 "switch.vlan.1.port.2.mode=untagged\nswitch.vlan.2.port.2.mode=tagged\n"
#define STATIC "dhcpc.status=enabled\nroute.1.status=enabled\nroute.1.devname=br0\n" \
               "route.1.ip=0.0.0.0\nresolv.nameserver.2.ip=192.168.1.2\n" \
               "netconf.1.ip=192.168.1.240\nnetconf.1.netmask=255.255.255.0\n" \
               "route.1.gateway=192.168.1.1\nresolv.nameserver.1.ip=192.168.1.1\n"
#define DHCP "netconf.1.ip=0.0.0.0\ndhcpc.status=enabled\ndhcpc.1.status=enabled\n" \
             "dhcpc.1.devname=br0\nresolv.nameserver.1.status=disabled\n" \
             "resolv.nameserver.2.status=disabled\n"

static const char *const static_keys[] = {
    "netconf.1.ip=", "netconf.1.netmask=", "route.1.gateway=",
    "resolv.nameserver.1.ip=", "resolv.nameserver.2.ip="
};
static bool static_values(const char *a, const char *b, char values[5][16])
{
    (void)a; (void)values;
    return strstr(b, "netconf.1.ip=192.168.1.240") != NULL;
}

static bool management_lock_plan(const char *incoming, const struct uc_lock_delta *delta,
                                 char *plan, size_t capacity)
{
    assert(strstr(incoming, ENTRY) && delta->count == 1);
    return snprintf(plan, capacity, "phy0-ap0 add %s\n", delta->changes[0].mac) < (int)capacity;
}
static bool healthy = true, live_acls = true, profile_live;
static bool lock_live = true;
static bool pending, journaled_ports;
static int fake_access(const char *path, int mode)
{
    if (!strcmp(path, "/tmp/unicube-management/ports"))
        return journaled_ports ? 0 : -1;
    return access(path, mode);
}
#define access fake_access
static bool management_trial_pending(void) { return pending; }
static const char *snapshot;
static const char *approved_profile = WLAN ACL ENTRY VLANS;
static char *read_baseline(const char *path)
{
    if (!strcmp(path, WLAN_SNAPSHOT))
        return snapshot ? strdup(snapshot) : NULL;
    assert(!strcmp(path, "/baseline.management-dhcp"));
    return strdup(approved_profile);
}
static void ignore_display_name(char *config) { (void)config; }
static void normalize_auto_power(char *config) { (void)config; }
static int live_rssi[2];
static bool live_radio_rssi_matches(unsigned radio, int requested)
{
    assert(radio < 2);
    return live_rssi[radio] == requested;
}
static bool scoped_helper(const char *helper, const char *method, void *args)
{
    (void)helper; (void)args;
    assert(!strcmp(method, "--attest-wlans"));
    return healthy;
}
static bool live_wlan_acls_match(const char *incoming, int pmf)
{
    assert(pmf == -1);
    return live_acls && (!strstr(incoming, ENTRY) || lock_live);
}
static void format_port_profiles(const struct uc_port_profiles *ports, char output[82])
{
    assert(!ports->count[0] && ports->count[1] == 1);
    snprintf(output, 82, "-:%u", ports->tags[1][0]);
}
static bool scoped_helper_name(const char *helper, const char *method,
                               char args[][16], const char *profile)
{
    (void)helper; (void)args;
    assert(!strcmp(method, "--health-port-profiles") && !strcmp(profile, "-:99"));
    return profile_live;
}
''' + agent[remove_start:remove_end] + agent[shape_start:shape_end] + agent[scope_start:scope_end] + agent[dhcp_start:dhcp_end] + r'''
int main(void)
{
    char before[] = WLAN ACL VLANS;
    char after[] = WLAN ACL ENTRY VLANS LAN2;
    char wrong_ssid[] = "aaa.1.ssid=Other\n" ACL ENTRY VLANS LAN2;
    struct uc_port_profiles profiles;
    struct uc_lock_delta delta;

    assert(uc_port_profiles_request(before, &profiles) == UC_PORT2_VLAN_DEFAULT);
    assert(uc_port_profiles_request(after, &profiles) == UC_PORT2_VLAN_TAGGED);
    assert(profiles.count[0] == 0 && profiles.count[1] == 1 && profiles.tags[1][0] == 99);
    assert(uc_port_profiles_request(WLAN ACL ENTRY VLANS LAN2
           "switch.vlan.2.port.3.mode=tagged\n", &profiles) == UC_PORT2_VLAN_INVALID);
    assert(uc_port_profiles_request(WLAN ACL ENTRY VLANS LAN2
           "switch.port.2.pvid=99\n", &profiles) == UC_PORT2_VLAN_INVALID);

    char profile[82];
    bool change = false, from_static = false;
    assert(dhcp_port_scope("/baseline", after, "", profile, &change, &from_static, NULL, 0) && change);
    assert(!strcmp(profile, "-:99"));
    profile_live = true;
    assert(dhcp_port_scope("/baseline", after, "", profile, &change, &from_static, NULL, 0) && !change);
    assert(!dhcp_port_scope("/baseline", wrong_ssid, "", profile, &change, &from_static, NULL, 0));
    assert(!dhcp_port_scope("/baseline", WLAN ACL ENTRY VLANS LAN2
                           "switch.port.2.pvid=99\n", "", profile, &change, &from_static, NULL, 0));
    live_acls = false;
    assert(!dhcp_port_scope("/baseline", after, "", profile, &change, &from_static, NULL, 0));
    live_acls = true;
    healthy = false;
    assert(!dhcp_port_scope("/baseline", after, "", profile, &change, &from_static, NULL, 0));

    healthy = true;
    profile_live = false;
    snapshot = WLAN ACL STATIC VLANS;
    assert(dhcp_port_scope("/baseline", WLAN ACL DHCP VLANS LAN2, "", profile, &change, &from_static, NULL, 0));
    assert(change && from_static && !strcmp(profile, "-:99"));
    /* A new lock needs an output plan so the DHCP transaction can stage it. */
    lock_live = false;
    assert(!dhcp_port_scope("/baseline", WLAN ACL ENTRY DHCP VLANS LAN2, "", profile,
                            &change, &from_static, NULL, 0));
    char plan[80] = "";
    assert(dhcp_port_scope("/baseline", WLAN ACL ENTRY DHCP VLANS LAN2, "", profile,
                           &change, &from_static, plan, sizeof(plan)));
    assert(!strcmp(plan, "phy0-ap0 add 02:00:00:7c:24:99\n"));
    pending = true;
    live_acls = false;
    plan[0] = '\0';
    assert(dhcp_port_scope("/baseline", WLAN ACL ENTRY DHCP VLANS LAN2, "", profile,
                           &change, &from_static, plan, sizeof(plan)));
    assert(!strcmp(plan, "phy0-ap0 add 02:00:00:7c:24:99\n"));
    assert(!change);
    journaled_ports = true;
    profile_live = true;
    assert(dhcp_port_scope("/baseline", WLAN ACL ENTRY DHCP VLANS LAN2, "", profile,
                           &change, &from_static, plan, sizeof(plan)) && change);
    assert(!strcmp(profile, "-:99"));
    pending = false;
    live_acls = true;
    lock_live = true;
    assert(dhcp_port_scope("/baseline", WLAN ACL ENTRY DHCP VLANS LAN2, "", profile,
                           &change, &from_static, NULL, 0));
    profile_live = true;
    assert(dhcp_port_scope("/baseline", WLAN ACL DHCP VLANS LAN2, "", profile,
                           &change, &from_static, NULL, 0));
    assert(!change && from_static);
    snapshot = WLAN ACL DHCP VLANS LAN2;
    assert(dhcp_port_scope("/baseline", WLAN ACL DHCP VLANS LAN2, "", profile,
                           &change, &from_static, NULL, 0));
    assert(!change && !from_static);
    approved_profile = WLAN ACL DHCP VLANS LAN2;
    snapshot = WLAN ACL STATIC VLANS;
    assert(dhcp_port_scope("/baseline", WLAN ACL DHCP VLANS LAN2, "", profile,
                           &change, &from_static, NULL, 0));
    assert(!change && from_static);
    snapshot = "aaa.1.ssid=Renamed\n" ACL STATIC VLANS;
    assert(!dhcp_port_scope("/baseline", WLAN ACL DHCP VLANS LAN2, "", profile,
                            &change, &from_static, NULL, 0));
    snapshot = WLAN ACL STATIC VLANS;
    assert(!dhcp_port_scope("/baseline", WLAN ACL DHCP VLANS LAN2
                           "dhcpc.1.devname=br0\n", "", profile, &change, &from_static, NULL, 0));
    assert(!dhcp_port_scope("/baseline", WLAN ACL DHCP VLANS LAN2
                           "route.1.gateway=192.168.1.1\n", "", profile, &change, &from_static, NULL, 0));
    assert(!dhcp_port_scope("/baseline", "aaa.1.ssid=Other\n" ACL DHCP VLANS LAN2,
                           "", profile, &change, &from_static, NULL, 0));
    live_acls = false;
    assert(!dhcp_port_scope("/baseline", WLAN ACL DHCP VLANS LAN2, "", profile, &change, &from_static, NULL, 0));

    profile_live = true;
    live_acls = true;
    lock_live = false;
    snapshot = WLAN ACL STATIC VLANS "qos.if.4.devname=ath0\n"
        "stamgr.status=disabled\n";
    const char *request_rssi = WLAN ACL ENTRY DHCP VLANS LAN2
        "qos.if.7.devname=ath0\nstamgr.status=enabled\n"
        "stamgr.interval=1\nstamgr.2.status=true\n"
        "stamgr.2.radio=na\nstamgr.2.loadbalance.status=false\n"
        "stamgr.2.minrssi.status=true\nstamgr.2.minrssi.rssi=15\n";
    assert(!dhcp_port_scope("/baseline", request_rssi, "", profile, &change, &from_static,
                            plan, sizeof(plan)));
    live_rssi[0] = -80;
    plan[0] = '\0';
    assert(dhcp_port_scope("/baseline", request_rssi, "", profile, &change, &from_static,
                           plan, sizeof(plan)));
    assert(from_static && !change && !strcmp(plan, "phy0-ap0 add 02:00:00:7c:24:99\n"));
    assert(!dhcp_port_scope("/baseline", WLAN ACL ENTRY DHCP VLANS LAN2
                            "stamgr.status=disabled\nstamgr.1.unknown=1\n", "",
                            profile, &change, &from_static, plan, sizeof(plan)));

    remove_port_vlan_matrix(before);
    remove_port_vlan_matrix(after);
    remove_port_vlan_matrix(wrong_ssid);
    assert(uc_lock_delta(before, after, &delta));
    assert(delta.count == 1 && delta.changes[0].add);
    assert(!strcmp(delta.changes[0].mac, "02:00:00:7c:24:99"));
    assert(uc_lock_delta(after, before, &delta));
    assert(delta.count == 1 && !delta.changes[0].add);
    assert(!uc_lock_delta(before, wrong_ssid, &delta));
}
'''

json_flags = shlex.split(subprocess.check_output(
    ["pkg-config", "--cflags", "--libs", "json-c"], text=True,
))

with TemporaryDirectory() as directory:
    source = Path(directory) / "lock-port-scope.c"
    binary = Path(directory) / "lock-port-scope"
    source.write_text(program)
    subprocess.run(
        ["cc", "-D_GNU_SOURCE", "-std=c11", "-Wall", "-Wextra", "-Werror",
         "-I", root / "src", source, root / "src/config-scope.c",
         root / "src/lock.c", root / "src/switch.c", root / "src/netstats.c",
         root / "src/uplink-lldp.c", *json_flags, "-o", binary],
        check=True,
    )
    subprocess.run([binary], check=True)

print("Combined LAN profile and client-lock scope checks passed")
