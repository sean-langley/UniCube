// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/wlan.h"

#include <assert.h>
#include <string.h>

#define WLAN(N, BAND, NAME) \
    "wireless." N ".ssid=" NAME "\nwireless." N ".id=123\n" \
    "wireless." N ".parent=wifi" BAND "\nwireless." N ".devname=ath" N "\n" \
    "wireless." N ".status=enabled\nwireless." N ".usage=user\n"
#define AUTH(N, NAME, KEY) \
    "aaa." N ".ssid=" NAME "\naaa." N ".devname=ath" N "\naaa." N ".status=enabled\n" \
    "aaa." N ".wpa=2\naaa." N ".wpa.1.pairwise=CCMP\naaa." N ".ft.status=disabled\n" \
    "aaa." N ".radius.macacl.status=disabled\naaa." N ".wpa.psk=" KEY "\n"
#define PSK(N) "aaa." N ".wpa.key.1.mgmt=WPA-PSK\naaa." N ".pmf.status=disabled\naaa." N ".pmf.mode=0\n"
#define ENTERPRISE_RECORDS(NAME, SECRET) WLAN("1", "0", NAME) AUTH("1", NAME, "") \
    "aaa.1.wpa.key.1.mgmt=WPA-EAP\n" \
    "aaa.1.radius.auth.1.ip=192.0.2.4\naaa.1.radius.auth.1.secret=" SECRET "\n"
#define ENTERPRISE(NAME, SECRET) ENTERPRISE_RECORDS(NAME, SECRET) \
    "aaa.1.pmf.status=disabled\naaa.1.pmf.mode=0\n"
#define ENTERPRISE_WPA3_RECORDS(NAME, PMF, TRANSITION, SECRET) ENTERPRISE_RECORDS(NAME, SECRET) \
    "aaa.1.pmf.status=enabled\naaa.1.pmf.mode=" PMF "\n" \
    "aaa.1.wpa3.support=enabled\naaa.1.wpa3.transition=" TRANSITION "\n"
#define ENTERPRISE_WPA3(NAME, PMF, TRANSITION) \
    ENTERPRISE_WPA3_RECORDS(NAME, PMF, TRANSITION, "test-only")
#define MIXED(N) \
    "aaa." N ".wpa.key.1.mgmt=SAE\naaa." N ".pmf.status=enabled\naaa." N ".pmf.mode=1\n" \
    "aaa." N ".wpa3.support=enabled\naaa." N ".wpa3.ft.status=disabled\n" \
    "aaa." N ".wpa3.transition=enabled\n"

#define PILOT_OPTIONS "wireless.1.hide_ssid=true\naaa.1.hide_ssid=true\n" \
    "wireless.1.dtim_period=2\nwireless.1.uapsd=enabled\n"
#define PILOT_SAE(KEY) WLAN("1", "0", "Pilot") AUTH("1", "Pilot", "test-password") PILOT_OPTIONS \
    "aaa.1.wpa.key.1.mgmt=SAE\naaa.1.pmf.status=enabled\naaa.1.pmf.mode=2\n" \
    "aaa.1.wpa3.support=enabled\naaa.1.wpa3.ft.status=disabled\naaa.1.wpa3.transition=disabled\n" \
    "aaa.1.sae.anti_clogging=5\naaa.1.sae.sync=5\naaa.1.sae.psk.1.mac=ff:ff:ff:ff:ff:ff\n" \
    "aaa.1.sae.psk.1.psk=" KEY "\n"

static void test_pilot_reconciliation(void)
{
    const char *old = WLAN("1", "0", "Pilot") AUTH("1", "Pilot", "test-password")
                      PSK("1") PILOT_OPTIONS;
    char snapshot[1024];
    strcpy(snapshot, old);
    assert(!uc_wlan_reconcile_options(snapshot, strlen(old) + 32, PILOT_SAE("test-password"),
                                      "Pilot", "wifi0", true, 2, "2", true));
    assert(!strcmp(snapshot, old));

    strcpy(snapshot, old);
    assert(uc_wlan_reconcile_options(snapshot, sizeof(snapshot), PILOT_SAE("test-password"),
                                     "Pilot", "wifi0", true, 2, "2", true));
    assert(strstr(snapshot, "aaa.1.wpa.key.1.mgmt=SAE\n"));
    assert(strstr(snapshot, "aaa.1.sae.sync=5\n"));
    assert(strstr(snapshot, "aaa.1.sae.psk.1.mac=ff:ff:ff:ff:ff:ff\n"));
    assert(strstr(snapshot, "aaa.1.sae.psk.1.psk=test-password\n"));

    strcpy(snapshot, old);
    assert(!uc_wlan_reconcile_options(snapshot, sizeof(snapshot), PILOT_SAE("changed-password"),
                                      "Pilot", "wifi0", true, 2, "2", true));
    assert(!strcmp(snapshot, old));
    assert(strstr(snapshot, "aaa.1.wpa.key.1.mgmt=WPA-PSK\n"));
    assert(!strstr(snapshot, "aaa.1.sae.psk.1.psk="));
    const char *mixed = WLAN("1", "0", "Pilot") AUTH("1", "Pilot", "test-password")
                        PILOT_OPTIONS MIXED("1") "aaa.1.wpa.psk=test-password\n";
    const char *conflicting = WLAN("1", "0", "Pilot") AUTH("1", "Pilot", "test-password")
                              PILOT_OPTIONS MIXED("1") "aaa.1.wpa.psk=different-password\n";
    strcpy(snapshot, old);
    assert(uc_wlan_reconcile_options(snapshot, sizeof(snapshot), mixed,
                                     "Pilot", "wifi0", true, 1, "2", true));
    assert(strstr(snapshot, "aaa.1.wpa.key.1.mgmt=SAE\n"));

    strcpy(snapshot, old);
    assert(!uc_wlan_reconcile_options(snapshot, sizeof(snapshot), conflicting,
                                      "Pilot", "wifi0", true, 1, "2", true));
    assert(!strcmp(snapshot, old));
    assert(strstr(snapshot, "aaa.1.wpa.key.1.mgmt=WPA-PSK\n"));

}

static void test_tagged_profile_scope(void)
{
    const char *current = WLAN("1", "0", "Before") AUTH("1", "Before", "test-password")
                          PSK("1") "switch.status=enabled\nswitch.vlan.3.id=99\n";
    const char *rename = WLAN("1", "0", "After") AUTH("1", "After", "test-password")
                         PSK("1") "switch.status=enabled\nswitch.vlan.3.id=99\n";
    const char *rename_and_vlan = WLAN("1", "0", "After") AUTH("1", "After", "test-password")
                                  PSK("1") "switch.status=enabled\nswitch.vlan.3.id=70\n";
    struct uc_wlan_change changes[UC_MAX_WLANS];
    assert(uc_wlan_plan_edits(current, rename, changes) == 1);
    assert(!strcmp(changes[0].next.ssid, "After"));
    assert(uc_wlan_plan_edits(current, rename_and_vlan, changes) == 0);
}

int main(void)
{
    test_pilot_reconciliation();
    test_tagged_profile_scope();
    const char *current = WLAN("1", "0", "Example") AUTH("1", "Example", "test-password") PSK("1")
                          WLAN("2", "1", "Example") AUTH("2", "Example", "test-password") PSK("2")
                          "bridge=br-lan\n";
    const char *next = WLAN("1", "0", "Renamed") AUTH("1", "Renamed", "test-password") MIXED("1")
                       WLAN("2", "1", "Renamed") AUTH("2", "Renamed", "test-password") MIXED("2")
                       "bridge=br-lan\n";
    struct uc_wlan_change changes[UC_MAX_WLANS];
    assert(uc_wlan_plan_edits(ENTERPRISE("Before", "test-only"),
                             ENTERPRISE("After", "test-only"), changes) == 1);
    assert(!strcmp(changes[0].next.mode, "eap"));
    assert(uc_wlan_plan_edits(ENTERPRISE("Before", "test-only"),
                             ENTERPRISE("After", "changed"), changes) == 1);
    assert(!strcmp(changes[0].radius_row, "aaa.1"));
    assert(uc_wlan_plan_edits(ENTERPRISE_WPA3("Before", "1", "enabled"),
                             ENTERPRISE_WPA3("After", "1", "enabled"), changes) == 1);
    assert(!strcmp(changes[0].next.mode, "eap-mixed"));
    assert(uc_wlan_plan_edits(ENTERPRISE_WPA3("Before", "2", "disabled"),
                             ENTERPRISE_WPA3("After", "2", "disabled"), changes) == 1);
    assert(!strcmp(changes[0].next.mode, "eap3"));
    assert(uc_wlan_plan_edits(ENTERPRISE_WPA3("Before", "2", "disabled"),
                             ENTERPRISE_WPA3("After", "1", "enabled"), changes) == 1);
    assert(uc_wlan_plan_edits(ENTERPRISE("Before", "test-only"),
                             ENTERPRISE_WPA3("Before", "2", "disabled"), changes) == 1);
    assert(uc_wlan_plan_edits(ENTERPRISE("Before", "test-only"),
                             ENTERPRISE_WPA3_RECORDS("Before", "2", "disabled", "changed"),
                             changes) == 1);
    const char *combined = ENTERPRISE("Before", "test-only")
        WLAN("2", "1", "Personal") AUTH("2", "Personal", "test-password") PSK("2");
    const char *combined_edit = ENTERPRISE("After", "test-only")
        WLAN("2", "1", "Personal") AUTH("2", "Personal", "test-password") MIXED("2");
    const char *combined_radius = ENTERPRISE("After", "changed")
        WLAN("2", "1", "Personal") AUTH("2", "Personal", "test-password") MIXED("2");
    assert(uc_wlan_plan_edits(combined, combined_edit, changes) == 2);
    assert(!changes[0].five_ghz && !strcmp(changes[0].next.mode, "eap"));
    assert(changes[1].five_ghz && !strcmp(changes[1].next.mode, "mixed"));
    assert(uc_wlan_plan_edits(combined, combined_radius, changes) == 2);
    assert(uc_wlan_plan_edits(current, next, changes) == 2);
    assert(!changes[0].five_ghz && changes[1].five_ghz);
    assert(!strcmp(changes[0].old.ssid, "Example"));
    assert(!strcmp(changes[0].next.ssid, "Renamed"));
    assert(!strcmp(changes[1].next.mode, "mixed") && changes[1].next.pmf == 1);
    assert(uc_wlan_plan_edits(next, current, changes) == 2);
    assert(!uc_wlan_plan_edits(current, current, changes));
    const char *isolation_off = WLAN("1", "0", "Example")
        AUTH("1", "Example", "test-password") PSK("1")
        "wireless.1.l2_isolation=disabled\n";
    const char *isolation_on = WLAN("1", "0", "Example")
        AUTH("1", "Example", "test-password") PSK("1")
        "wireless.1.l2_isolation=enabled\n";
    assert(uc_wlan_plan_edits(isolation_off, isolation_on, changes) == 1);
    assert(changes[0].isolation_changed && changes[0].isolation_requested);
    assert(!strcmp(changes[0].id, "123"));
    assert(uc_wlan_plan_edits(isolation_on, isolation_off, changes) == 1);
    assert(changes[0].isolation_changed && !changes[0].isolation_requested);
    const char *duplicate_isolation = WLAN("1", "0", "Example")
        AUTH("1", "Example", "test-password") PSK("1")
        "wireless.1.l2_isolation=enabled\nwireless.1.l2_isolation=disabled\n";
    assert(!uc_wlan_plan_edits(isolation_off, duplicate_isolation, changes));

    const char *unrelated = WLAN("1", "0", "Renamed") AUTH("1", "Renamed", "test-password") MIXED("1")
                            WLAN("2", "1", "Example") AUTH("2", "Example", "test-password") PSK("2")
                            "bridge=br-guest\n";
    assert(!uc_wlan_plan_edits(current, unrelated, changes));
    const char *changed_key = WLAN("1", "0", "Renamed") AUTH("1", "Renamed", "other-password") MIXED("1")
                              WLAN("2", "1", "Example") AUTH("2", "Example", "test-password") PSK("2")
                              "bridge=br-lan\n";
    assert(!uc_wlan_plan_edits(current, changed_key, changes));
    const char *new_wlan = WLAN("1", "0", "Example")
        AUTH("1", "Example", "test-password") PSK("1")
        "wireless.1.mode=master\nwireless.1.is_guest=false\n"
        "wireless.1.l2_isolation=disabled\naaa.1.is_guest=false\n"
        "aaa.1.id=123\naaa.1.br.devname=br0\n"
        "bridge.1.devname=br0\nbridge.1.port.3.devname=ath1\n";
    char id[25], key[65];
    struct uc_wlan_edit edit;
    assert(uc_wlan_create_identity(new_wlan, "Example", "wifi0", &edit, id, key));
    assert(!strcmp(id, "123") && !strcmp(edit.mode, "psk"));
    assert(!uc_wlan_create_identity(new_wlan, "Example", "wifi1", &edit, id, key));
    char wrong_bridge[1024];
    strcpy(wrong_bridge, new_wlan);
    memcpy(strstr(wrong_bridge, "aaa.1.br.devname=br0") + strlen("aaa.1.br.devname="), "br1", 3);
    assert(!uc_wlan_create_identity(wrong_bridge, "Example", "wifi0", &edit, id, key));
    struct uc_radio_rate_plan shared;
    const char *mixed_defaults =
        WLAN("1", "0", "Rate Test") AUTH("1", "Rate Test", "test-password") PSK("1")
        "wireless.1.minrate_data=12000\nwireless.1.minrate_cck_rates.status=false\n"
        WLAN("2", "0", "Default Test") AUTH("2", "Default Test", "test-password") PSK("2");
    assert(uc_wlan_shared_rates(mixed_defaults, false, &shared));
    assert(shared.minimum == 0 && shared.legacy);
    const char *raised =
        WLAN("1", "1", "Rate Test") AUTH("1", "Rate Test", "test-password") PSK("1")
        "wireless.1.minrate_data=24000\nwireless.1.mgmt_rate=24000\n"
        WLAN("2", "1", "Other Test") AUTH("2", "Other Test", "test-password") PSK("2")
        "wireless.2.minrate_data=12000\nwireless.2.mgmt_rate=12000\n";
    assert(uc_wlan_shared_rates(raised, true, &shared));
    assert(shared.minimum == 12000 && shared.basic == 12000 && !shared.legacy);
    assert(!uc_wlan_shared_rates(raised, false, &shared));
    const char *controller_default = WLAN("1", "0", "Rate Test")
        AUTH("1", "Rate Test", "test-password") PSK("1")
        "wireless.1.beacon_rate=1000\nwireless.1.minrate_data=1000\n"
        "wireless.1.mgmt_rate=1000\nwireless.1.minrate_cck_rates.status=true\n"
        "wireless.1.pureg=0\n";
    assert(uc_wlan_uniform_legacy_defaults(controller_default));
    assert(!uc_wlan_uniform_legacy_defaults(mixed_defaults));
    assert(!uc_wlan_uniform_legacy_defaults(raised));
    const char *rate6 = WLAN("1", "0", "Rate Test") AUTH("1", "Rate Test", "test-password")
        PSK("1") "wireless.1.beacon_rate=6000\n";
    const char *rate12 = WLAN("1", "0", "Rate Test") AUTH("1", "Rate Test", "test-password")
        PSK("1") "wireless.1.beacon_rate=12000\n";
    const char *rate_default = WLAN("1", "0", "Rate Test")
        AUTH("1", "Rate Test", "test-password") PSK("1");
    struct uc_wlan_change rate_edits[UC_MAX_WLANS];
    assert(uc_wlan_plan_edits(controller_default, rate12, rate_edits) == 1);
    assert(rate_edits[0].old.beacon_rate == 1000 && rate_edits[0].next.beacon_rate == 12000);
    assert(uc_wlan_plan_edits(rate12, controller_default, rate_edits) == 1);
    assert(rate_edits[0].next.beacon_rate == 1000);
    assert(uc_wlan_plan_edits(rate6, rate12, rate_edits) == 1);
    assert(rate_edits[0].beacon_rate_changed && rate_edits[0].next.beacon_rate == 12000);
    assert(uc_wlan_plan_edits(rate12, rate_default, rate_edits) == 1);
    assert(rate_edits[0].beacon_rate_changed && rate_edits[0].next.beacon_rate == 0);
    const char *rate_with_floor = WLAN("1", "0", "Rate Test")
        AUTH("1", "Rate Test", "test-password") PSK("1")
        "wireless.1.beacon_rate=12000\nwireless.1.minrate_data=12000\n";
    assert(uc_wlan_plan_edits(rate6, rate_with_floor, rate_edits) == 1);
    const char *rate5_before = WLAN("1", "1", "Rate Test")
        AUTH("1", "Rate Test", "test-password") PSK("1")
        "wireless.1.beacon_rate=6000\nwireless.1.minrate_data=6000\nwireless.1.mgmt_rate=6000\n";
    const char *rate5_after = WLAN("1", "1", "Rate Test")
        AUTH("1", "Rate Test", "test-password") PSK("1")
        "wireless.1.beacon_rate=12000\nwireless.1.minrate_data=12000\nwireless.1.mgmt_rate=12000\n";
    const char *rate5_floor = WLAN("1", "1", "Rate Test")
        AUTH("1", "Rate Test", "test-password") PSK("1")
        "wireless.1.beacon_rate=12000\nwireless.1.minrate_data=12000\n";
    assert(uc_wlan_plan_edits(rate5_before, rate5_after, rate_edits) == 1);
    assert(rate_edits[0].five_ghz && rate_edits[0].beacon_rate_changed);
    assert(rate_edits[0].next.beacon_rate == 12000);
    assert(!uc_wlan_plan_edits(rate5_before, rate5_floor, rate_edits));
    assert(uc_wlan_plan_edits(rate5_after, rate5_before, rate_edits) == 1);
    /* The temporary BSS can carry a security shape outside the edit planner.
     * A rate-only push must preserve that shape byte-for-byte. */
#define PILOT WLAN("4", "0", "UniCube Options Pilot") \
    "aaa.4.ssid=UniCube Options Pilot\naaa.4.devname=ath4\naaa.4.status=enabled\n"
    const char *pilot_before = PILOT "wireless.4.beacon_rate=1000\n";
    const char *pilot_after = PILOT "wireless.4.beacon_rate=12000\n";
    assert(uc_wlan_plan_edits(pilot_before, pilot_after, rate_edits) == 1);
    assert(rate_edits[0].beacon_rate_changed && rate_edits[0].next.beacon_rate == 12000);
    assert(!uc_wlan_plan_edits(pilot_before,
        PILOT "wireless.4.beacon_rate=12000\naaa.4.pmf.mode=2\n", rate_edits));
    const char *pilot_acl_before = PILOT "wireless.4.beacon_rate=1000\n"
        "macacl.4.acl.1.mac=02:00:00:00:00:01\n"
        "macacl.4.acl.2.mac=02:00:00:00:00:02\n";
    const char *pilot_acl_reordered = PILOT "wireless.4.beacon_rate=12000\n"
        "macacl.4.acl.1.mac=02:00:00:00:00:02\n"
        "macacl.4.acl.2.mac=02:00:00:00:00:01\n";
    assert(uc_wlan_plan_edits(pilot_acl_before, pilot_acl_reordered, rate_edits) == 1);
    const char *pilot_acl_changed = PILOT "wireless.4.beacon_rate=12000\n"
        "macacl.4.acl.1.mac=02:00:00:00:00:02\n"
        "macacl.4.acl.2.mac=02:00:00:00:00:03\n";
    assert(!uc_wlan_plan_edits(pilot_acl_before, pilot_acl_changed, rate_edits));
#undef PILOT
    const char *sae = WLAN("1", "1", "Secure") AUTH("1", "Secure", "test-password")
        "wireless.1.mode=master\nwireless.1.is_guest=false\nwireless.1.l2_isolation=disabled\n"
        "aaa.1.is_guest=false\naaa.1.id=123\naaa.1.br.devname=br0\n"
        "aaa.1.wpa.key.1.mgmt=SAE\naaa.1.pmf.status=enabled\naaa.1.pmf.mode=2\n"
        "aaa.1.wpa3.support=enabled\naaa.1.wpa3.ft.status=disabled\naaa.1.wpa3.transition=disabled\n"
        "aaa.1.sae.psk.1.mac=ff:ff:ff:ff:ff:ff\naaa.1.sae.psk.1.psk=test-password\n"
        "bridge.1.devname=br0\nbridge.1.port.3.devname=ath1\n";
    assert(uc_wlan_create_identity(sae, "Secure", "wifi1", &edit, id, key));
    assert(!strcmp(edit.mode, "sae") && edit.pmf == 2);
    char invalid[1024];
    strcpy(invalid, sae);
    strstr(invalid, "pmf.mode=2")[9] = '1';
    assert(!uc_wlan_create_identity(invalid, "Secure", "wifi1", &edit, id, key));
}
