"""Exercise stale ACL reconciliation in the production management planner."""

from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
agent = (root / "src/agent.c").read_text()
start = agent.index("static bool project_management_shape(")
end = agent.index("static bool management_lock_plan(", agent.index("static bool static_snapshot_values(", start))

program = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config-scope.h"
#include "lock.h"
#include "switch.h"
#define F_OK 0

#define WLAN_SNAPSHOT "snapshot"
#define BASE "aaa.1.ssid=Pilot\n"
#define ACL "macacl.1.devname=ath1\nmacacl.1.status=enabled\n" \
            "macacl.1.acl.status=enabled\nmacacl.1.acl.policy=deny\n"
#define STALE "macacl.1.acl.1.status=enabled\nmacacl.1.acl.1.type=lock2ap\n" \
              "macacl.1.acl.1.mac=02:00:00:00:00:01\n"

static bool live_acl_match = true;
static bool locked_acl_live;
static bool wlan_healthy = true;
static bool port_healthy;
static const char *snapshot = BASE ACL STALE;
#define DNS_EDIT "test.dns=changed\n"
#define DHCP "netconf.1.ip=0.0.0.0\ndhcpc.status=enabled\ndhcpc.1.status=enabled\n" \
             "dhcpc.1.devname=br0\nresolv.nameserver.1.status=disabled\n" \
             "resolv.nameserver.2.status=disabled\n"
#define STATIC "dhcpc.status=enabled\nroute.1.status=enabled\n" \
               "route.1.devname=br0\nroute.1.ip=0.0.0.0\n"

static int access(const char *path, int mode) { (void)path; (void)mode; return -1; }
static char *read_baseline(const char *path) { (void)path; return strdup(snapshot); }
static bool static_values(const char *before, const char *next, char values[5][16])
{
    (void)before;
    if (strstr(next, "dhcpc.1.status=enabled"))
        return false;
    memset(values, 0, 5 * sizeof(values[0]));
    strcpy(values[4], strstr(next, DNS_EDIT) || strstr(next, STALE) ? "192.0.2.54" : "192.0.2.53");
    return true;
}
enum uc_port2_vlan99 uc_port_profiles_request(const char *cfg, struct uc_port_profiles *ports)
{
    (void)cfg; (void)ports;
    return UC_PORT2_VLAN_TAGGED;
}
static void ignore_display_name(char *cfg) { (void)cfg; }
static void normalize_auto_power(char *cfg) { (void)cfg; }
static bool management_trial_pending(void) { return false; }
static bool extract_5g_channel(char *cfg, unsigned *channel)
{
    (void)cfg; *channel = 36; return true;
}
static void format_port_profiles(const struct uc_port_profiles *ports, char profile[82])
{
    (void)ports; strcpy(profile, "-:99");
}
static void remove_static_records(char *cfg)
{
    char *record = strstr(cfg, DNS_EDIT);
    if (record)
        memmove(record, record + strlen(DNS_EDIT), strlen(record + strlen(DNS_EDIT)) + 1);
}
static void remove_port_vlan_matrix(char *cfg) { (void)cfg; }
static bool scoped_lock_delta_with_live_rssi(const char *before, const char *next,
                                            struct uc_lock_delta *locks, bool canonical)
{
    return uc_lock_delta(before, next, locks) ||
           (canonical && uc_lock_creation_delta(before, next, locks));
}
static bool scoped_helper(const char *helper, const char *method, void *values)
{
    (void)helper; (void)values;
    assert(!strcmp(method, "--attest-wlans"));
    return wlan_healthy;
}
static bool live_wlan_acls_match(const char *incoming, int pmf)
{
    assert(pmf == -1);
    return live_acl_match && (locked_acl_live ? !strcmp(incoming, BASE ACL STALE DHCP) :
                              (!strcmp(incoming, BASE ACL) || !strcmp(incoming, BASE ACL STATIC)));
}
static bool scoped_helper_name(const char *helper, const char *method, char values[][16],
                               const char *profile)
{
    (void)helper; (void)values;
    assert(!strcmp(method, "--health-port-profiles"));
    assert(!strcmp(profile, "-:99"));
    return port_healthy;
}
static bool management_lock_plan(const char *incoming, const struct uc_lock_delta *delta,
                                 char *plan, size_t capacity)
{
    (void)incoming;
    assert(delta->count == 1);
    return snprintf(plan, capacity, "phy0-ap0 %s %s\n",
                    delta->changes[0].add ? "add" : "remove", delta->changes[0].mac) < (int)capacity;
}
''' + agent[start:end] + r'''
int main(void)
{
    char values[5][16], channel[4] = "", expected[4], profile[82];
    bool change_ports = false, stage = false;

    assert(static_snapshot_values(BASE ACL, "", values, channel, profile, expected, &change_ports, &stage, NULL, 0));
    assert(stage && change_ports && !strcmp(profile, "-:99") && !strcmp(expected, "36"));
    assert(!*channel);
    port_healthy = true;
    assert(static_snapshot_values(BASE ACL, "", values, channel, profile, expected, &change_ports, &stage, NULL, 0));
    assert(!change_ports && !strcmp(profile, "-:99"));
    live_acl_match = false;
    assert(!static_snapshot_values(BASE ACL, "", values, channel, profile, expected, &change_ports, &stage, NULL, 0));
    live_acl_match = true;
    wlan_healthy = false;
    assert(!static_snapshot_values(BASE ACL, "", values, channel, profile, expected, &change_ports, &stage, NULL, 0));
    wlan_healthy = true;
    assert(!static_snapshot_values(BASE ACL "unrelated.setting=changed\n", "", values,
                                   channel, profile, expected, &change_ports, &stage, NULL, 0));
    snapshot = BASE ACL;
    assert(static_snapshot_values(BASE ACL, "", values, channel, profile,
                                  expected, &change_ports, &stage, NULL, 0));
    assert(!stage && !change_ports && !*channel);
    char dns_plan[80] = "";
    assert(static_snapshot_values(BASE ACL STALE DNS_EDIT, "", values, channel, profile,
                                  expected, &change_ports, &stage, dns_plan, sizeof(dns_plan)));
    assert(stage && !strcmp(dns_plan, "phy0-ap0 add 02:00:00:00:00:01\n"));
    assert(!static_snapshot_values(BASE ACL STALE DNS_EDIT "unrelated.setting=changed\n", "",
                                   values, channel, profile, expected, &change_ports, &stage,
                                   dns_plan, sizeof(dns_plan)));
    port_healthy = false;
    assert(!static_snapshot_values(BASE ACL, "", values, channel, profile,
                                   expected, &change_ports, &stage, NULL, 0));
    assert(!stage);
    snapshot = BASE ACL STALE DHCP;
    port_healthy = false;
    assert(static_snapshot_values(BASE ACL STATIC, "", values, channel, profile,
                                  expected, &change_ports, &stage, NULL, 0));
    assert(change_ports && !*channel && !strcmp(expected, "36"));
    assert(!static_snapshot_values(BASE ACL STATIC "route.1.devname=ath1\n", "", values,
                                   channel, profile, expected, &change_ports, &stage, NULL, 0));
    locked_acl_live = true;
    char plan[80] = "";
    assert(static_snapshot_values(BASE ACL STATIC, "", values, channel, profile,
                                  expected, &change_ports, &stage, plan, sizeof(plan)));
    assert(stage && !strcmp(plan, "phy0-ap0 remove 02:00:00:00:00:01\n"));
    live_acl_match = false;
    assert(!static_snapshot_values(BASE ACL STATIC, "", values, channel, profile,
                                   expected, &change_ports, &stage, plan, sizeof(plan)));
    live_acl_match = true;
    locked_acl_live = false;
    snapshot = BASE ACL STALE DHCP "netconf.1.netmask=255.255.255.0\n";
    assert(!static_snapshot_values(BASE ACL STATIC, "", values, channel, profile,
                                   expected, &change_ports, &stage, NULL, 0));
}
'''

with TemporaryDirectory() as directory:
    source = Path(directory) / "management-acl-scope.c"
    binary = Path(directory) / "management-acl-scope"
    source.write_text(program)
    subprocess.run(
        ["cc", "-D_GNU_SOURCE", "-std=c11", "-Wall", "-Wextra", "-Werror",
         "-I", root / "src", source, root / "src/lock.c",
         root / "src/config-scope.c", "-o", binary],
        check=True,
    )
    subprocess.run([binary], check=True)

print("Management ACL scope checks passed")
