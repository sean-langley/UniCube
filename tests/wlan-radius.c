// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/wlan.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    struct uc_radius_server servers[UC_RADIUS_MAX_SERVERS];
    size_t count;
    const char *records =
        "aaa.2.radius.auth.4.secret=secondary\n"
        "aaa.2.radius.auth.1.ip=192.0.2.4\n"
        "aaa.2.radius.auth.4.ip=2001:db8::4\n"
        "aaa.2.radius.auth.4.port=18120\n"
        "aaa.2.radius.auth.1.secret=primary\n";
    assert(uc_wlan_radius_servers(records, "aaa.2", false, servers, &count));
    assert(count == 2 && servers[0].port == 1812 && servers[1].port == 18120);
    assert(!strcmp(servers[0].address, "192.0.2.4"));
    assert(!strcmp(servers[0].secret, "primary"));
    assert(!strcmp(servers[1].address, "2001:db8::4"));
    assert(!strcmp(servers[1].secret, "secondary"));
    assert(uc_wlan_radius_servers(records, "aaa.2", true, servers, &count) && !count);
    const char *accounting =
        "aaa.1.radius.acct.1.ip=ignored\n"
        "aaa.2.radius.acct.3.ip=192.0.2.11\n"
        "aaa.2.radius.acct.3.secret=independent=secret";
    assert(uc_wlan_radius_servers(accounting, "aaa.2", true, servers, &count));
    assert(count == 1 && servers[0].port == 1813);
    assert(!strcmp(servers[0].secret, "independent=secret"));

    const char *wpa2 =
        "aaa.2.status=enabled\n"
        "aaa.2.wpa=2\n"
        "aaa.2.wpa.1.pairwise=CCMP\n"
        "aaa.2.wpa.key.1.mgmt=WPA-EAP\n"
        "aaa.2.ft.status=disabled\n"
        "aaa.2.radius.macacl.status=disabled\n"
        "aaa.2.pmf.mode=0\n"
        "aaa.2.pmf.status=disabled\n"
        "aaa.2.radius.auth.1.ip=192.0.2.4\n"
        "aaa.2.radius.auth.1.secret=test-only\n";
    struct uc_wlan_enterprise enterprise;
    assert(uc_wlan_enterprise_security(wpa2, "aaa.2", &enterprise));
    assert(enterprise.pmf == 0 && enterprise.auth_count == 1 && !enterprise.accounting_count);
    char changed[512];
    snprintf(changed, sizeof(changed), "%saaa.2.wpa.psk=\n", wpa2);
    assert(uc_wlan_enterprise_security(changed, "aaa.2", &enterprise));
    snprintf(changed, sizeof(changed), "%saaa.2.wpa.psk=letmeinnow\n", wpa2);
    assert(uc_wlan_enterprise_security(changed, "aaa.2", &enterprise));
    snprintf(changed, sizeof(changed), "%saaa.2.wpa.psk=unexpected\n", wpa2);
    assert(!uc_wlan_enterprise_security(changed, "aaa.2", &enterprise));
    snprintf(changed, sizeof(changed), "%saaa.2.wpa.key.2.mgmt=SAE\n", wpa2);
    assert(!uc_wlan_enterprise_security(changed, "aaa.2", &enterprise));

    snprintf(changed, sizeof(changed),
             "%saaa.2.radius.auth.2.ip=192.0.2.5\naaa.2.radius.auth.2.secret=test-only\n",
             wpa2);
    assert(uc_wlan_enterprise_security(changed, "aaa.2", &enterprise));
    assert(enterprise.auth_count == 2);
    snprintf(changed, sizeof(changed),
             "%saaa.2.radius.auth.2.ip=192.0.2.5\naaa.2.radius.auth.2.secret=different\n",
             wpa2);
    assert(!uc_wlan_enterprise_security(changed, "aaa.2", &enterprise));

    snprintf(changed, sizeof(changed),
             "%saaa.2.auth_cache=enabled\naaa.2.dynamic_vlan=0\naaa.2.hs20.status=disabled\n", wpa2);
    assert(uc_wlan_enterprise_security(changed, "aaa.2", &enterprise) && enterprise.okc);
    snprintf(changed, sizeof(changed), "%saaa.2.auth_cache=disabled\n", wpa2);
    assert(uc_wlan_enterprise_security(changed, "aaa.2", &enterprise) && !enterprise.okc);
    snprintf(changed, sizeof(changed), "%saaa.2.dynamic_vlan=2\n", wpa2);
    assert(!uc_wlan_enterprise_security(changed, "aaa.2", &enterprise));
    snprintf(changed, sizeof(changed),
             "%saaa.2.dynamic_vlan=0\naaa.2.dynamic_vlan=2\n", wpa2);
    assert(!uc_wlan_enterprise_security(changed, "aaa.2", &enterprise));
    snprintf(changed, sizeof(changed), "%saaa.2.hs20.status=enabled\n", wpa2);
    assert(!uc_wlan_enterprise_security(changed, "aaa.2", &enterprise));

    const char *pmf = strstr(wpa2, "aaa.2.pmf.mode=");
    const char *radius = strstr(wpa2, "aaa.2.radius.auth.1.ip=");
    assert(pmf && radius);
    const struct { const char *pmf, *transition, *mode; } cases[] = {
        {"2", "disabled", "eap3"}, {"1", "enabled", "eap-mixed"},
        {"1", "disabled", NULL}, {"2", "enabled", NULL},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        int written = snprintf(changed, sizeof(changed),
            "%.*saaa.2.pmf.mode=%s\naaa.2.pmf.status=enabled\n%s"
            "aaa.2.wpa3.support=enabled\naaa.2.wpa3.transition=%s\n",
            (int)(pmf - wpa2), wpa2, cases[i].pmf, radius, cases[i].transition);
        assert(written > 0 && (size_t)written < sizeof(changed));
        assert(uc_wlan_enterprise_security(changed, "aaa.2", &enterprise) == !!cases[i].mode);
        if (cases[i].mode)
            assert(!strcmp(enterprise.mode, cases[i].mode));
    }

    const char *invalid[] = {
        "1.ip=192.0.2.4\n",
        "1.secret=missing-ip\n",
        "1.ip=300.0.0.2\n1.secret=secret\n",
        "1.ip=192.0.2.4\n1.secret=\n",
        "1.ip=192.0.2.4\n1.secret=secret\r\n",
        "1.ip=192.0.2.4\n1.secret=secret\n1.port=0\n",
        "1.ip=192.0.2.4\n1.secret=secret\n1.port=65536\n",
        "1.ip=192.0.2.4\n1.secret=secret\n1.port=1812x\n",
        "1.ip=192.0.2.4\n1.secret=secret\n1.port=1812\n1.port=1812\n",
        "1.ip=192.0.2.4\n1.secret=secret\n1.ca_cert=cert\n",
        "5.ip=192.0.2.4\n5.secret=secret\n",
    };
    char records_buf[256];
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        /* Apply the same row prefix to every field in each fixture. */
        const char *line = invalid[i];
        size_t used = 0;
        while (*line) {
            size_t len = strcspn(line, "\n") + 1;
            int wrote = snprintf(records_buf + used, sizeof(records_buf) - used,
                                 "aaa.2.radius.auth.%.*s", (int)len, line);
            assert(wrote > 0 && (size_t)wrote < sizeof(records_buf) - used);
            used += (size_t)wrote;
            line += len;
        }
        count = 99;
        assert(!uc_wlan_radius_servers(records_buf, "aaa.2", false, servers, &count));
        assert(count == 0);
    }
}
