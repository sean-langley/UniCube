// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/wlan.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define STR_INNER(value) #value
#define STR(value) STR_INNER(value)
#define R(table, idx, field, value) table "." STR(idx) "." field "=" value "\n"
#define PERSONAL(i) R("aaa", i, "wpa.psk", "fixture-pass")
#define PSK(i) PERSONAL(i) R("aaa", i, "wpa.key.1.mgmt", "WPA-PSK") \
    R("aaa", i, "pmf.status", "disabled") R("aaa", i, "pmf.mode", "0")
#define SAE(i, mode, transition) PERSONAL(i) R("aaa", i, "wpa.key.1.mgmt", "SAE") \
    R("aaa", i, "pmf.status", "enabled") R("aaa", i, "pmf.mode", mode) \
    R("aaa", i, "wpa3.support", "enabled") R("aaa", i, "wpa3.ft.status", "disabled") \
    R("aaa", i, "wpa3.transition", transition)
#define SAE_KEY(i) R("aaa", i, "sae.psk.1.mac", "ff:ff:ff:ff:ff:ff") R("aaa", i, "sae.psk.1.psk", "fixture-pass")
#define DEVICE_RECORDS(i, device, name, id, band, radio, slot, speed, in, out, mark, security) \
    R("wireless", i, "ssid", name) R("wireless", i, "id", id) \
    R("wireless", i, "parent", band) R("wireless", i, "devname", "ath" STR(device)) \
    R("wireless", i, "status", "enabled") R("wireless", i, "usage", "user") \
    R("wireless", i, "mode", "master") R("wireless", i, "is_guest", "false") \
    R("wireless", i, "l2_isolation", "disabled") \
    R("aaa", i, "ssid", name) R("aaa", i, "devname", "ath" STR(device)) \
    R("aaa", i, "status", "enabled") R("aaa", i, "wpa", "2") \
    R("aaa", i, "wpa.1.pairwise", "CCMP") R("aaa", i, "ft.status", "disabled") \
    R("aaa", i, "radius.macacl.status", "disabled") \
    security \
    R("aaa", i, "is_guest", "false") R("aaa", i, "id", id) R("aaa", i, "br.devname", "br0") \
    R("netconf", i, "devname", "ath" STR(device)) R("netconf", i, "status", "enabled") \
    R("netconf", i, "ip", "0.0.0.0") R("netconf", i, "autoip.status", "disabled") \
    R("netconf", i, "promisc", "enabled") R("netconf", i, "up", "disabled") \
    R("qos.if", i, "devname", "ath" STR(device)) R("qos.if", i, "devspeed", speed) \
    R("qos.vap", i, "devname", "ath" STR(device)) R("qos.vap", i, "id", STR(i)) \
    R("qos.vap", i, "dwnlink.minspeed", speed) \
    R("qos.vap", i, "uplink.1.devname", "eth0") R("qos.vap", i, "uplink.1.minspeed", speed) \
    R("qos.vap", i, "uplink.2.devname", "eth1") R("qos.vap", i, "uplink.2.minspeed", speed) \
    R("radio." STR(radio) ".virtual", slot, "devname", "ath" STR(device)) \
    R("radio." STR(radio) ".virtual", slot, "status", "enabled") \
    R("radio." STR(radio) ".virtual", slot, "mode", "master") \
    R("bridge.1.port", i, "devname", "ath" STR(device)) \
    R("qos.ebt", in, "cmd", "PREROUTING --in-interface ath" STR(device) " -j mark --mark-or " mark " --mark-target CONTINUE") \
    R("qos.ebt", out, "cmd", "POSTROUTING --out-interface ath" STR(device) " -j mark --mark-or " mark " --mark-target CONTINUE") \
    R("ebtables", in, "cmd", "-t nat -A PREROUTING --in-interface ath" STR(device) " -d BGA -j DROP") \
    R("ebtables", out, "cmd", "-t nat -A POSTROUTING --out-interface ath" STR(device) " -d BGA -j DROP")

#define RECORDS(i, name, id, band, radio, slot, speed, in, out, mark) \
    DEVICE_RECORDS(i, i, name, id, band, radio, slot, speed, in, out, mark, PSK(i))

#define BASE "bridge.1.devname=br0\n" RECORDS(1, "Existing", "101", "wifi0", 1, 1, "300", 1, 2, "0x1000")
#define DUAL \
    RECORDS(2, "Dual", "102", "wifi0", 1, 2, "300", 3, 4, "0x2000") \
    RECORDS(3, "Dual", "102", "wifi1", 2, 1, "867", 5, 6, "0x3000")
#define THIRD(mark) RECORDS(4, "Single", "103", "wifi1", 2, 2, "867", 7, 8, mark)

#define INSERTED(speed) "bridge.1.devname=br0\n" \
    DEVICE_RECORDS(1, 2, "Inserted", "102", "wifi0", 1, 1, "300", 1, 2, "0x1000", PSK(1)) \
    DEVICE_RECORDS(2, 1, "Existing", "101", "wifi0", 1, 2, speed, 3, 4, "0x2000", PSK(2))

#define SECURITY_BATCH(mode) \
    DEVICE_RECORDS(2, 2, "Transition", "102", "wifi0", 1, 2, "300", 3, 4, "0x2000", SAE(2, "1", "enabled")) \
    DEVICE_RECORDS(3, 3, "Transition", "102", "wifi1", 2, 1, "867", 5, 6, "0x3000", SAE(3, "1", "enabled")) \
    DEVICE_RECORDS(4, 4, "SAE", "103", "wifi1", 2, 2, "867", 7, 8, "0x4000", SAE(4, mode, "disabled") SAE_KEY(4))

#define ENTERPRISE(i) R("aaa", i, "wpa.key.1.mgmt", "WPA-EAP") \
    R("aaa", i, "pmf.status", "disabled") R("aaa", i, "pmf.mode", "0") \
    R("aaa", i, "radius.auth.1.ip", "192.0.2.20") \
    R("aaa", i, "radius.auth.1.port", "18120") \
    R("aaa", i, "radius.auth.1.secret", "lab'only")
#define ENTERPRISE_BANDS \
    DEVICE_RECORDS(2, 2, "Enterprise", "102", "wifi0", 1, 2, "300", 3, 4, "0x2000", ENTERPRISE(2)) \
    DEVICE_RECORDS(3, 3, "Enterprise", "102", "wifi1", 2, 1, "867", 5, 6, "0x3000", ENTERPRISE(3))

#define ACL_HEADER R("macacl", 1, "devname", "ath1") R("macacl", 1, "status", "enabled") \
    R("macacl", 1, "acl.status", "enabled") R("macacl", 1, "acl.policy", "deny")
#define ACL_ENTRY(i, mac) R("macacl.1.acl", i, "status", "enabled") \
    R("macacl.1.acl", i, "type", "lock2ap") R("macacl.1.acl", i, "mac", mac)

static bool check_existing_rates(bool five_ghz, const struct uc_wlan_edit *rates)
{
    return !five_ghz && rates->data_rate == 6000 &&
           rates->beacon_rate == 6000 && rates->management_rate == 6000;
}

int main(void)
{
    struct uc_wlan_create plans[UC_MAX_WLANS];
    /* Bridge table row 2 serves VLAN 6. Test both first and subsequent
     * SSIDs on the bridge, including reversal of the controller push. */
    const char *topology = "bridge.2.devname=br6\nbridge.2.port.1.devname=eth0.6\n"
                           "vlan.1.devname=eth0\nvlan.1.id=6\nvlan.1.status=enabled\n";
    char tagged[16384], existing[8192];
    snprintf(existing, sizeof(existing), "%svlan.status=enabled\n%s", BASE, topology);
    snprintf(tagged, sizeof(tagged), "%s%s", existing,
             RECORDS(2, "Audio", "102", "wifi0", 1, 2, "300", 3, 4, "0x2000"));
    char *aaa_bridge = strstr(tagged, "aaa.2.br.devname=br0");
    char *port_bridge = strstr(tagged, "bridge.1.port.2.devname=ath2");
    assert(aaa_bridge && port_bridge);
    aaa_bridge[strlen("aaa.2.br.devname=br")] = '6';
    port_bridge[strlen("bridge.")] = '2';
    assert(uc_wlan_plan_create(existing, tagged, plans) == 1 && plans[0].vid == 6);
    assert(uc_wlan_plan_create(BASE "vlan.status=disabled\n", tagged, plans) == 1 && plans[0].vid == 6);
    struct uc_wlan_remove tagged_removed[UC_MAX_WLANS];
    assert(uc_wlan_plan_remove(tagged, BASE "vlan.status=disabled\n", tagged_removed) == 1);
    /* Network 11 emits both emulated Ethernet members and no per-tag
     * status fields. Only the independently attested uplink is physical. */
    const char *live_topology =
        "bridge.2.devname=br0.6\nbridge.2.port.2.devname=eth0.6\n"
        "bridge.2.port.3.devname=eth1.6\nvlan.1.devname=eth0\nvlan.1.id=6\n"
        "vlan.2.devname=eth1\nvlan.2.id=6\nnetconf.10.devname=br0.6\n"
        "netconf.10.status=enabled\nnetconf.10.ip=0.0.0.0\n"
        "netconf.10.autoip.status=disabled\nnetconf.10.up=enabled\n";
    char real_push[16384];
    snprintf(real_push, sizeof(real_push), "%svlan.status=enabled\n%s%s", BASE, live_topology,
             RECORDS(2, "Audio", "102", "wifi0", 1, 2, "300", 3, 4, "0x2000"));
    char *br = strstr(real_push, "aaa.2.br.devname=br0") + strlen("aaa.2.br.devname=br0");
    memmove(br + 2, br, strlen(br) + 1);
    memcpy(br, ".6", 2);
    char *member = strstr(real_push, "bridge.1.port.2.devname=ath2");
    member[strlen("bridge.")] = '2';
    member[strlen("bridge.2.port.")] = '1';
    strcat(real_push, "ebtables.13.cmd=-t broute -A BROUTING -i ath2 -p 802_1Q -j DROP\n"
                      "ebtables.14.cmd=-t broute -A BROUTING --vlan-id 6 -p 802_1Q -j DROP\n");
    assert(uc_wlan_plan_create(BASE "vlan.status=disabled\n", real_push, plans) == 1 && plans[0].vid == 6);
    assert(uc_wlan_plan_remove(real_push, BASE "vlan.status=disabled\n", tagged_removed) == 1);
    char *peer = strstr(real_push, "vlan.2.id=6") + strlen("vlan.2.id=");
    *peer = '7';
    assert(!uc_wlan_plan_create(BASE "vlan.status=disabled\n", real_push, plans));
    port_bridge[strlen("bridge.")] = '1';
    assert(!uc_wlan_plan_create(existing, tagged, plans));
    port_bridge[strlen("bridge.")] = '2';
    char *uplink = strstr(tagged, "devname=eth0.6");
    assert(uplink);
    uplink[strlen("devname=eth0.")] = '7';
    assert(!uc_wlan_plan_create(existing, tagged, plans));
    uplink[strlen("devname=eth0.")] = '6';
    strcat(tagged, "unrelated.setting=changed\n");
    assert(!uc_wlan_plan_create(BASE "vlan.status=disabled\n", tagged, plans));
    const char *locked = BASE ACL_HEADER ACL_ENTRY(1, "02:00:00:00:00:01")
                         ACL_ENTRY(2, "02:00:00:00:00:02");
    const char *reordered = BASE ENTERPRISE_BANDS ACL_HEADER
        ACL_ENTRY(1, "02:00:00:00:00:02") ACL_ENTRY(2, "02:00:00:00:00:01");
    const char *changed = BASE ENTERPRISE_BANDS ACL_HEADER
        ACL_ENTRY(1, "02:00:00:00:00:02") ACL_ENTRY(2, "02:00:00:00:00:03");
    assert(uc_wlan_plan_create(locked, reordered, plans) == 2);
    assert(!uc_wlan_plan_create(locked, changed, plans));
    assert(uc_wlan_plan_create(BASE,
           BASE RECORDS(2, "Single", "102", "wifi1", 2, 1, "867", 3, 4, "0x2000"), plans) == 1);
    assert(!strcmp(plans[0].section, "uc_102_5"));
    const char *matched_rates = BASE DUAL
        "wireless.1.minrate_data=6000\nwireless.1.beacon_rate=6000\nwireless.1.mgmt_rate=6000\n";
    assert(!uc_wlan_plan_create(BASE, matched_rates, plans));
    assert(uc_wlan_plan_create_checked(BASE, matched_rates, plans, check_existing_rates) == 2);
    assert(!uc_wlan_plan_create_checked(BASE, BASE DUAL
        "wireless.1.minrate_data=6000\nwireless.1.beacon_rate=11000\nwireless.1.mgmt_rate=6000\n",
        plans, check_existing_rates));
    assert(!uc_wlan_plan_create_checked(BASE, BASE DUAL
        "wireless.1.minrate_data=6000\nwireless.1.beacon_rate=6000\nwireless.1.mgmt_rate=6000\n"
        "wireless.1.no2ghz_oui=enabled\n", plans, check_existing_rates));
    assert(uc_wlan_plan_create(BASE, BASE DUAL, plans) == 2);
    assert(!plans[0].five_ghz && plans[1].five_ghz);
    assert(!strcmp(plans[0].edit.ssid, plans[1].edit.ssid));
    assert(!*plans[0].isolation_id && !*plans[1].isolation_id);
    char isolated[sizeof(BASE DUAL)];
    strcpy(isolated, BASE DUAL);
    const char *const isolation_records[] = {
        "wireless.2.l2_isolation=disabled", "wireless.3.l2_isolation=disabled"
    };
    for (size_t i = 0; i < sizeof(isolation_records) / sizeof(*isolation_records); i++) {
        const char *record = isolation_records[i];
        char *value = strstr(isolated, record);
        assert(value);
        /* Keep the fixture size fixed by moving the remainder down one byte. */
        value += strlen("wireless.2.l2_isolation=");
        memcpy(value, "enabled", 7);
        memmove(value + 7, value + 8, strlen(value + 8) + 1);
    }
    assert(uc_wlan_plan_create(BASE, isolated, plans) == 2);
    assert(!strcmp(plans[0].isolation_id, "102") && !strcmp(plans[1].isolation_id, "102"));
    assert(uc_wlan_plan_create(BASE, BASE DUAL THIRD("0x4000"), plans) == 3);
    assert(!strcmp(plans[2].section, "uc_103_5"));
    assert(!uc_wlan_plan_create(BASE, BASE DUAL THIRD("0x5000"), plans));
    assert(!uc_wlan_plan_create(BASE, BASE DUAL THIRD("0x4000")
           "netconf.4.autoip.status=enabled\n", plans));
    assert(uc_wlan_plan_create(BASE, INSERTED("300"), plans) == 1);
    assert(!strcmp(plans[0].section, "uc_102_2"));
    assert(!uc_wlan_plan_create(BASE, INSERTED("867"), plans));
    assert(!uc_wlan_plan_create(BASE, INSERTED("300")
           "bridge.1.port.2.devname=eth1\n", plans));
    assert(uc_wlan_plan_create(BASE, BASE SECURITY_BATCH("2"), plans) == 3);
    assert(!strcmp(plans[0].edit.mode, "mixed") && plans[0].edit.pmf == 1);
    assert(!strcmp(plans[1].edit.mode, "mixed") && plans[1].edit.pmf == 1);
    assert(!strcmp(plans[2].edit.mode, "sae") && plans[2].edit.pmf == 2);
    assert(!uc_wlan_plan_create(BASE, BASE SECURITY_BATCH("1"), plans));
    assert(uc_wlan_plan_create(BASE, BASE DUAL
           "wireless.2.minrate_cck_rates.status=false\n", plans) == 2);
    assert(plans[0].edit.cck_disabled && !plans[1].edit.cck_disabled);
    assert(!uc_wlan_plan_create(BASE, BASE DUAL
           "wireless.2.minrate_cck_rates.status=false\n"
           "wireless.2.minrate_cck_rates.status=true\n", plans));
    struct uc_wlan_remove removed[UC_MAX_WLANS];
    /* UniFi may renumber surviving lock records when pausing a WLAN. */
    const char *renumbered = BASE ACL_HEADER ACL_ENTRY(27, "02:00:00:00:00:01")
        ACL_ENTRY(31, "02:00:00:00:00:02");
    assert(uc_wlan_plan_remove(reordered, renumbered, removed) == 2);
    assert(!uc_wlan_plan_remove(changed, renumbered, removed));
    struct uc_lock_delta removal_locks;
    assert(uc_wlan_plan_remove_with_locks(changed, renumbered, removed, &removal_locks) == 2);
    assert(removal_locks.count == 2);
    assert(removal_locks.changes[0].add);
    assert(!strcmp(removal_locks.changes[0].mac, "02:00:00:00:00:01"));
    assert(!removal_locks.changes[1].add);
    assert(!strcmp(removal_locks.changes[1].mac, "02:00:00:00:00:03"));
    assert(!uc_wlan_plan_remove_with_locks(changed,
           BASE ACL_HEADER ACL_ENTRY(27, "02:00:00:00:00:01")
           "unrelated.setting=changed\n", removed, &removal_locks));
    assert(uc_wlan_plan_remove_checked(changed, renumbered, removed, true) == 2);
    assert(!uc_wlan_plan_remove_checked(changed,
           BASE ACL_HEADER ACL_ENTRY(27, "02:00:00:00:00:01")
           "unrelated.setting=changed\n", removed, true));
    assert(uc_wlan_plan_remove(BASE DUAL, BASE, removed) == 2);
    assert(uc_wlan_plan_create(BASE, BASE DUAL
           "wireless.2.no2ghz_oui=enabled\n", plans) == 2);
    assert(plans[0].steering && !plans[1].steering);
    assert(uc_wlan_plan_remove(BASE DUAL
           "wireless.2.no2ghz_oui=enabled\n", BASE, removed) == 2);
    assert(!uc_wlan_plan_create(BASE, BASE DUAL
           "wireless.3.no2ghz_oui=enabled\n", plans));
    assert(!uc_wlan_plan_create(BASE, BASE DUAL
           "wireless.2.no2ghz_oui=unexpected\n", plans));
    assert(!removed[0].five_ghz && removed[1].five_ghz);
    assert(!strcmp(removed[0].section, "uc_102_2"));
    assert(!strcmp(removed[1].section, "uc_102_5"));
    assert(!strcmp(removed[0].ssid, "Dual"));
    assert(uc_wlan_plan_remove(INSERTED("300"), BASE, removed) == 1);
    assert(!uc_wlan_plan_remove(INSERTED("867"), BASE, removed));
    assert(!uc_wlan_plan_remove(BASE DUAL, BASE "unrelated.setting=changed\n", removed));
    assert(uc_wlan_plan_create(BASE, BASE ENTERPRISE_BANDS, plans) == 2);
    for (size_t i = 0; i < 2; i++) {
        assert(!strcmp(plans[i].edit.mode, "eap") && !*plans[i].key);
        assert(plans[i].enterprise.auth_count == 1);
        assert(plans[i].enterprise.auth[0].port == 18120);
        assert(!strcmp(plans[i].enterprise.auth[0].secret, "lab'only"));
    }
    assert(uc_wlan_plan_remove(BASE ENTERPRISE_BANDS, BASE, removed) == 2);
    assert(uc_wlan_plan_remove(BASE DUAL THIRD("0x4000"), BASE DUAL, removed) == 1);
    assert(removed[0].five_ghz && !strcmp(removed[0].section, "uc_103_5"));
    assert(uc_wlan_plan_remove(BASE SECURITY_BATCH("2"), BASE, removed) == 3);
    assert(!uc_wlan_plan_remove(BASE SECURITY_BATCH("1"), BASE, removed));
    assert(!uc_wlan_plan_remove(BASE SECURITY_BATCH("2"),
                               BASE "radio.1.channel=6\n", removed));
    assert(!uc_wlan_plan_create(BASE, BASE ENTERPRISE_BANDS
           "aaa.3.radius.auth.1.ca_cert=unsupported.pem\n", plans));
    puts("WLAN creation and removal planner fixtures passed");
}
