// SPDX-License-Identifier: GPL-2.0-or-later
#include "switch.h"
#include <assert.h>
#define CATALOG "switch.vlan.status=enabled\nswitch.vlan.1.id=1\nswitch.vlan.2.id=2\nswitch.vlan.3.id=5\nswitch.vlan.4.id=99\n"
#define ASSIGNMENT "switch.vlan.1.port.2.mode=untagged\nswitch.vlan.2.port.2.mode=exclude\nswitch.vlan.3.port.2.mode=exclude\nswitch.vlan.4.port.2.mode=tagged\n"
int main(void)
{
    unsigned vid;
    const char *vlan70 = "switch.vlan.status=enabled\nswitch.vlan.1.id=1\nswitch.vlan.2.id=70\n"
                         "switch.vlan.1.port.2.mode=untagged\nswitch.vlan.2.port.2.mode=tagged\n";
    assert(uc_port2_tagged_vlan_request(vlan70, &vid) == UC_PORT2_VLAN_TAGGED && vid == 70);
    assert(uc_port2_vlan99_request(vlan70) == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_tagged_vlan_request(CATALOG ASSIGNMENT
        "switch.vlan.5.id=70\nswitch.vlan.5.port.2.mode=tagged\n", &vid) == UC_PORT2_VLAN_INVALID && !vid);
    assert(uc_port2_tagged_vlan_request(CATALOG, &vid) == UC_PORT2_VLAN_DEFAULT && !vid);
    assert(uc_port2_tagged_vlan_request("switch.vlan.status=enabled\nswitch.vlan.1.id=1\n"
        "switch.vlan.2.id=2\nswitch.vlan.1.port.2.mode=untagged\n"
        "switch.vlan.2.port.2.mode=tagged\n", &vid) == UC_PORT2_VLAN_TAGGED && vid == 2);
    /* Removal leaves the same VLAN catalog and drops the per-port rows. */
    assert(uc_port2_vlan99_request(CATALOG) == UC_PORT2_VLAN_DEFAULT);
    assert(uc_port2_vlan99_request(CATALOG "switch.vlan.5.status=enabled\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request(CATALOG "switch.vlan.1.mode=tagged\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request(CATALOG "switch.vlan.4.mode=untagged\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request(CATALOG "switch.vlan.1.mode=untagged\n"
                                  "switch.vlan.4.mode=tagged\n" ASSIGNMENT) == UC_PORT2_VLAN_TAGGED);
    assert(uc_port2_vlan99_request(CATALOG ASSIGNMENT) == UC_PORT2_VLAN_TAGGED);
    assert(uc_port2_vlan99_request(CATALOG ASSIGNMENT "switch.port.2.pvid=99\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request(CATALOG ASSIGNMENT "switch.vlan.4.port.3.mode=tagged\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request(CATALOG ASSIGNMENT "switch.vlan.4.port.2.mode=exclude\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request(CATALOG ASSIGNMENT "switch.vlan.5.id=70\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request(CATALOG "switch.vlan.4.port.2.mode=tagged\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request("switch.vlan.+4.id=99\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request("switch.vlan.4.id= 99\n") == UC_PORT2_VLAN_INVALID);
    assert(uc_port2_vlan99_request(CATALOG ASSIGNMENT "switch.port.+2.pvid=1\n") == UC_PORT2_VLAN_INVALID);

    struct uc_port_profiles profiles;
    assert(uc_port_profiles_request("switch.status=disabled\n"
        "switch.vlan.status=disabled\nswitch.vlan.1.id=1\n"
        "switch.vlan.2.id=2\nswitch.vlan.2.mode=tagged\n", &profiles) ==
        UC_PORT2_VLAN_DEFAULT);
    assert(uc_port_profiles_request("switch.vlan.status=disabled\n"
        "switch.vlan.1.id=1\nswitch.vlan.1.port.2.mode=untagged\n",
        &profiles) == UC_PORT2_VLAN_INVALID);
    const char *both_ports = CATALOG
        "switch.vlan.1.port.1.mode=untagged\n"
        "switch.vlan.2.port.1.mode=tagged\n"
        "switch.vlan.3.port.1.mode=exclude\n"
        "switch.vlan.4.port.1.mode=tagged\n"
        "switch.vlan.1.port.2.mode=untagged\n"
        "switch.vlan.2.port.2.mode=exclude\n"
        "switch.vlan.3.port.2.mode=tagged\n"
        "switch.vlan.4.port.2.mode=tagged\n"
        "switch.port.1.pvid=1\nswitch.port.2.pvid=1\n";
    assert(uc_port_profiles_request(both_ports, &profiles) == UC_PORT2_VLAN_TAGGED);
    assert(profiles.count[0] == 2 && profiles.tags[0][0] == 2 && profiles.tags[0][1] == 99);
    assert(profiles.count[1] == 2 && profiles.tags[1][0] == 5 && profiles.tags[1][1] == 99);
    assert(uc_port2_tagged_vlan_request(both_ports, &vid) == UC_PORT2_VLAN_INVALID);
    assert(uc_port_profiles_request(CATALOG ASSIGNMENT
        "switch.vlan.4.port.3.mode=tagged\n", &profiles) == UC_PORT2_VLAN_INVALID);
    assert(uc_port_profiles_request(CATALOG ASSIGNMENT
        "switch.port.2.pvid=99\n", &profiles) == UC_PORT2_VLAN_INVALID);
    assert(!profiles.count[0] && !profiles.count[1]);
}
