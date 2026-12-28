// SPDX-License-Identifier: GPL-2.0-or-later
#include "wlan.h"
#include "config-scope.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Read an exact field and reject duplicate definitions. */
static bool field(const char *config, const char *key, char *value, size_t cap)
{
    bool found = false;
    size_t k = strlen(key);
    while (*config) {
        size_t n = strcspn(config, "\n");
        if (n > k && config[k] == '=' && !memcmp(config, key, k)) {
            size_t length = n - k - 1;
            if (found || length >= cap)
                return false;
            memcpy(value, config + k + 1, length);
            value[length] = 0;
            found = true;
        }
        config += n;
        if (*config)
            config++;
    }
    return found;
}

static bool get(const char *config, const char *row, const char *name,
                char *value, size_t cap)
{
    char key[80];
    int length = snprintf(key, sizeof(key), "%s.%s", row, name);
    return length > 0 && (size_t)length < sizeof(key) &&
           field(config, key, value, cap);
}

bool uc_wlan_radius_servers(const char *config, const char *aaa, bool accounting,
                            struct uc_radius_server servers[UC_RADIUS_MAX_SERVERS],
                            size_t *count)
{
    struct uc_radius_server parsed[UC_RADIUS_MAX_SERVERS] = {0};
    unsigned fields[UC_RADIUS_MAX_SERVERS] = {0};
    char prefix[64];
    int length = snprintf(prefix, sizeof(prefix), "%s.radius.%s.", aaa,
                          accounting ? "acct" : "auth");
    *count = 0;
    if (length <= 0 || (size_t)length >= sizeof(prefix))
        return false;

    for (const char *line = config; *line;) {
        size_t bytes = strcspn(line, "\n");
        if (bytes >= (size_t)length && !memcmp(line, prefix, (size_t)length)) {
            const char *id = line + length;
            if (bytes < (size_t)length + 3 || *id < '1' ||
                *id >= '1' + UC_RADIUS_MAX_SERVERS || id[1] != '.')
                return false;
            size_t index = (size_t)(*id - '1');
            struct uc_radius_server *server = &parsed[index];
            const char *name = id + 2;
            size_t remaining = bytes - (size_t)(name - line);
            unsigned bit;
            if (remaining >= 3 && !memcmp(name, "ip=", 3)) {
                const char *value = name + 3;
                size_t size = remaining - 3;
                unsigned char address[16];
                if (!size || size >= sizeof(server->address))
                    return false;
                memcpy(server->address, value, size);
                server->address[size] = 0;
                if (inet_pton(AF_INET, server->address, address) != 1 &&
                    inet_pton(AF_INET6, server->address, address) != 1)
                    return false;
                bit = 1;
            } else if (remaining >= 5 && !memcmp(name, "port=", 5)) {
                const char *value = name + 5;
                size_t size = remaining - 5;
                if (!size || size > 5 || strspn(value, "0123456789") != size)
                    return false;
                server->port = (unsigned)strtoul(value, NULL, 10);
                if (!server->port || server->port > 65535)
                    return false;
                bit = 2;
            } else if (remaining >= 7 && !memcmp(name, "secret=", 7)) {
                const char *value = name + 7;
                size_t size = remaining - 7;
                if (!size || size >= sizeof(server->secret))
                    return false;
                for (size_t i = 0; i < size; i++)
                    if ((unsigned char)value[i] < 32 || (unsigned char)value[i] > 126)
                        return false;
                memcpy(server->secret, value, size);
                bit = 4;
            } else {
                /* Unknown transport options may change how secrets are sent. */
                return false;
            }
            if (fields[index] & bit)
                return false;
            fields[index] |= bit;
        }
        line += bytes + (line[bytes] == '\n');
    }

    size_t used = 0;
    for (size_t index = 0; index < UC_RADIUS_MAX_SERVERS; index++) {
        if (!fields[index])
            continue;
        if ((fields[index] & 5) != 5)
            return false;
        if (!parsed[index].port)
            parsed[index].port = accounting ? 1813 : 1812;
        parsed[used++] = parsed[index];
    }
    if (!accounting && !used)
        return false;
    memcpy(servers, parsed, used * sizeof(*servers));
    *count = used;
    return true;
}

static bool equals(const char *config, const char *row, const char *name,
                   const char *expected)
{
    char value[65];
    return get(config, row, name, value, sizeof(value)) &&
           !strcmp(value, expected);
}

static bool select_row(const char *config, const char *table, const char *ssid,
                       const char *match_field, const char *match,
                       char result[24])
{
    bool found = false;
    const char *line = config;
    size_t prefix = strlen(table), ssid_length = strlen(ssid);
    while (*line) {
        size_t length = strcspn(line, "\n");
        if (length > prefix + 6 && !memcmp(line, table, prefix) &&
            line[prefix] == '.') {
            const char *digit = line + prefix + 1;
            size_t digits = strspn(digit, "0123456789");
            size_t value_offset = prefix + 1 + digits + 6;
            if (digits && digits <= 5 && length == value_offset + ssid_length &&
                !memcmp(digit + digits, ".ssid=", 6) &&
                !memcmp(line + value_offset, ssid, ssid_length)) {
                char row[24];
                size_t end = prefix + 1 + digits;
                memcpy(row, line, end);
                row[end] = 0;
                if (equals(config, row, "ssid", ssid) &&
                    equals(config, row, match_field, match)) {
                    if (found)
                        return false;
                    strcpy(result, row);
                    found = true;
                }
            }
        }
        line += length;
        if (*line)
            line++;
    }
    return found;
}

bool uc_lab_ssid(const char *ssid)
{
    static const char allowed[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -";
    size_t size = strlen(ssid);
    return size > 0 && size <= 32 && strspn(ssid, allowed) == size;
}

static bool find_wlan(const char *config, const char *ssid, const char *radio,
                      char wireless[24], char aaa[24])
{
    char devname[24];
    return uc_lab_ssid(ssid) &&
           select_row(config, "wireless", ssid, "parent", radio, wireless) &&
           equals(config, wireless, "status", "enabled") &&
           equals(config, wireless, "usage", "user") &&
           get(config, wireless, "devname", devname, sizeof(devname)) && *devname &&
           select_row(config, "aaa", ssid, "devname", devname, aaa);
}

bool uc_wlan_key(const char *config, const char *ssid, const char *radio, char key[65])
{
    char wireless[24], aaa[24];
    if (!find_wlan(config, ssid, radio, wireless, aaa))
        return false;

    static const struct { const char *name, *value; } required[] = {
        { "status", "enabled" }, { "wpa", "2" }, { "wpa.key.1.mgmt", "WPA-PSK" },
        { "wpa.1.pairwise", "CCMP" }, { "pmf.status", "disabled" },
        { "ft.status", "disabled" }, { "radius.macacl.status", "disabled" },
    };
    for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); i++)
        if (!equals(config, aaa, required[i].name, required[i].value))
            return false;
    if (!get(config, aaa, "wpa.psk", key, 65))
        return false;

    size_t length = strlen(key);
    if (length == 64)
        return strspn(key, "0123456789abcdefABCDEF") == 64;
    if (length < 8)
        return false;
    for (size_t i = 0; i < length; i++)
        if (key[i] < ' ' || key[i] > '~')
            return false;
    return true;
}

/* Only the four test-BSS options may vary from its enrolled configuration. */
bool uc_wlan_option_scope(const char *baseline, const char *config, const char *ssid,
                          const char *const extra[], size_t count, char raw[][16],
                          char values[5][16])
{
    char wlan[24], aaa[24], keys[6][48], mode[16];
    if (!find_wlan(baseline, ssid, "wifi0", wlan, aaa))
        return false;
    snprintf(keys[0], sizeof(keys[0]), "%s.hide_ssid=", wlan);
    snprintf(keys[1], sizeof(keys[1]), "%s.dtim_period=", wlan);
    snprintf(keys[2], sizeof(keys[2]), "%s.uapsd=", wlan);
    snprintf(keys[3], sizeof(keys[3]), "%s.pmf.status=", aaa);
    snprintf(keys[4], sizeof(keys[4]), "%s.pmf.mode=", aaa);
    snprintf(keys[5], sizeof(keys[5]), "%s.hide_ssid=", aaa);
    if (count > 5)
        return false;
    const char *fields[11];
    for (size_t i = 0; i < 6; i++)
        fields[i] = keys[i];
    for (size_t i = 0; i < count; i++)
        fields[6 + i] = extra[i];
    if (!uc_config_scope_refs(baseline, config, fields, 6 + count, raw, count == 0) || strcmp(raw[0], raw[5]) ||
        (strcmp(raw[0], "true") && strcmp(raw[0], "false")) ||
        (strcmp(raw[2], "enabled") && strcmp(raw[2], "disabled")) ||
        (strcmp(raw[3], "enabled") && strcmp(raw[3], "disabled")) ||
        (strcmp(raw[4], "0") && strcmp(raw[4], "1") && strcmp(raw[4], "2")) ||
        strlen(raw[1]) > 3 || raw[1][0] == '0' ||
        strspn(raw[1], "0123456789") != strlen(raw[1]) ||
        (strlen(raw[1]) == 3 && strcmp(raw[1], "255") > 0))
        return false;
    strcpy(mode, !strcmp(raw[3], "disabled") ? "0" : raw[4]);
    if (!strcmp(raw[3], "enabled") && !strcmp(mode, "0"))
        return false;
    strcpy(values[0], !strcmp(raw[0], "true") ? "1" : "0");
    strcpy(values[1], raw[1]);
    strcpy(values[2], !strcmp(raw[2], "enabled") ? "1" : "0");
    strcpy(values[3], mode);
    values[4][0] = 0;
    return true;
}

static bool pilot_security(const char *config, const char *row, const char *key,
                           char mode[16])
{
    char akm[24], sae_key[65];
    if (!get(config, row, "wpa.key.1.mgmt", akm, sizeof(akm)))
        return false;
    if (!strcmp(akm, "WPA-PSK")) {
        strcpy(mode, "psk");
        return true;
    }
    if (strcmp(akm, "SAE") || !equals(config, row, "wpa3.support", "enabled") ||
        !equals(config, row, "wpa3.ft.status", "disabled"))
        return false;
    if (equals(config, row, "wpa3.transition", "enabled")) {
        strcpy(mode, "mixed");
        return true;
    }
    if (!equals(config, row, "wpa3.transition", "disabled") ||
        !equals(config, row, "sae.psk.1.mac", "ff:ff:ff:ff:ff:ff") ||
        !get(config, row, "sae.psk.1.psk", sae_key, sizeof(sae_key)) ||
        strcmp(sae_key, key))
        return false;
    strcpy(mode, "sae");
    return true;
}

/* Normalize pilot-specific identity in the incoming copy. The caller
 * still compares every other record with the approved inventory. */
bool uc_wlan_pilot_edit(const char *baseline, char *incoming, const char *original,
                       char requested[33], char values[5][16])
{
    char wlan[24], aaa[24], name[33], other[33], keys[2][32], mode[16];
    if (!find_wlan(baseline, original, "wifi0", wlan, aaa) ||
        !get(incoming, wlan, "ssid", name, sizeof(name)) ||
        !get(incoming, aaa, "ssid", other, sizeof(other)) ||
        !uc_lab_ssid(name) || strcmp(name, other))
        return false;
    char key[65];
    if (!get(baseline, aaa, "wpa.psk", key, sizeof(key)) ||
        !pilot_security(incoming, aaa, key, mode))
        return false;
    unsigned credential_records = 0;
    snprintf(keys[0], sizeof(keys[0]), "%s.ssid=", wlan);
    snprintf(keys[1], sizeof(keys[1]), "%s.ssid=", aaa);
    char *normalized = malloc(strlen(incoming) + 65);
    if (!normalized)
        return false;
    char *out = normalized;
    for (const char *line = incoming; *line;) {
        size_t len = strcspn(line, "\n");
        for (size_t i = 0; i < 2; i++) {
            size_t k = strlen(keys[i]);
            if (len > k && !memcmp(line, keys[i], k)) {
                memcpy(out, line, k);
                out += k;
                memcpy(out, original, strlen(original));
                out += strlen(original);
                goto next_record;
            }
        }
        size_t row_len = strlen(aaa);
        if (strcmp(mode, "psk") && len > row_len && line[row_len] == '.' &&
            !memcmp(line, aaa, row_len)) {
            const char *field = line + row_len + 1;
            size_t field_len = len - row_len - 1;
            const char *const optional[] = {
                "wpa3.support=enabled", "wpa3.ft.status=disabled",
                !strcmp(mode, "mixed") ? "wpa3.transition=enabled" : "wpa3.transition=disabled",
                "sae.anti_clogging=5", "sae.sync=5"
            };
            for (size_t i = 0; i < sizeof(optional) / sizeof(optional[0]); i++)
                if (field_len == strlen(optional[i]) && !memcmp(field, optional[i], field_len))
                    goto skip_record;
            if (!strcmp(mode, "sae") &&
                (!strncmp(field, "sae.psk.1.psk=", 14) ||
                 !strncmp(field, "sae.psk.1.mac=", 14)))
                goto skip_record;
            if (!strncmp(field, "wpa.psk=", 8)) {
                if (++credential_records > 2 || field_len != strlen(key) + 8 ||
                    memcmp(field + 8, key, field_len - 8))
                    goto invalid;
                if (credential_records > 1)
                    goto skip_record;
            }
            if (!strncmp(field, "wpa.key.1.mgmt=", 15)) {
                out += sprintf(out, "%s.wpa.key.1.mgmt=WPA-PSK", aaa);
                goto next_record;
            }
        }
        memcpy(out, line, len);
        out += len;
next_record:
        line += len;
        if (*line)
            *out++ = *line++;
        continue;
skip_record:
        line += len + (line[len] == '\n');
    }
    *out = '\0';
    bool ok = uc_wlan_test_options(baseline, normalized, original, values);
    free(normalized);
    if (ok && ((!strcmp(mode, "sae") && strcmp(values[3], "2")) ||
               (!strcmp(mode, "mixed") && strcmp(values[3], "1"))))
        return false;
    if (ok) {
        strcpy(requested, name);
        strcpy(values[4], mode);
    }
    return ok;
invalid:
    free(normalized);
    return false;
}

bool uc_wlan_test_options(const char *baseline, const char *config, const char *ssid,
                          char values[5][16])
{
    char raw[6][16];
    return uc_wlan_option_scope(baseline, config, ssid, NULL, 0, raw, values);
}

bool uc_wlan_identity(const char *config, const char *ssid, const char *radio,
                      char name[24], char id[25])
{
    char wireless[24], aaa[24];
    id[0] = '\0';
    if (!find_wlan(config, ssid, radio, wireless, aaa) ||
        !get(config, wireless, "devname", name, 24) ||
        strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") !=
            strlen(name))
        return false;
    /* Legacy controllers can give a WLAN a short decimal ID. */
    if (!get(config, wireless, "id", id, 25) ||
        (strspn(id, "0123456789") != strlen(id) &&
         (strlen(id) != 24 || strspn(id, "0123456789abcdefABCDEF") != 24)))
        id[0] = '\0';
    return true;
}


static unsigned field_count(const char *config, const char *row, const char *name);

size_t uc_wlan_bindings(const char *config, struct uc_wlan_binding rows[UC_MAX_WLANS])
{
    size_t count = 0;
    for (unsigned index = 1; index <= 32; index++) {
        struct uc_wlan_binding entry = {0};
        char row[24], band[8];
        snprintf(row, sizeof(row), "wireless.%u", index);
        if (!get(config, row, "ssid", entry.ssid, sizeof(entry.ssid)) ||
            !get(config, row, "parent", band, sizeof(band)) ||
            (strcmp(band, "wifi0") && strcmp(band, "wifi1")) ||
            !uc_wlan_identity(config, entry.ssid, band, entry.name, entry.id) || !*entry.id)
            continue;
        if (count == UC_MAX_WLANS)
            return 0;
        entry.five_ghz = !strcmp(band, "wifi1");
        unsigned isolation_count = field_count(config, row, "l2_isolation");
        if (isolation_count > 1)
            return 0;
        if (isolation_count == 1) {
            entry.isolation_specified = true;
            entry.isolation_requested = equals(config, row, "l2_isolation", "enabled");
            if (!entry.isolation_requested && !equals(config, row, "l2_isolation", "disabled"))
                return 0;
        }
        bool duplicate = false;
        for (size_t i = 0; i < count; i++)
            if (!strcmp(rows[i].name, entry.name))
                duplicate = true;
        if (duplicate)
            return 0;
        rows[count++] = entry;
    }
    return count;
}

bool uc_wlan_extract_multicast(char *config, const struct uc_wlan_binding *rows,
                               size_t count, int values[UC_MAX_WLANS])
{
    char keys[UC_MAX_WLANS][48];
    if (!count || count > UC_MAX_WLANS)
        return false;

    for (size_t i = 0; i < count; i++) {
        char wlan[24], aaa[24];
        values[i] = -1;
        if (!find_wlan(config, rows[i].ssid, rows[i].five_ghz ? "wifi1" : "wifi0",
                       wlan, aaa))
            return false;
        snprintf(keys[i], sizeof(keys[i]), "%s.mcast.enhance=", wlan);
    }

    char *out = config;
    for (char *line = config; *line;) {
        size_t len = strcspn(line, "\n"), size = len + (line[len] == '\n');
        size_t i = 0;
        for (; i < count; i++) {
            size_t key = strlen(keys[i]);
            if (len < key || memcmp(line, keys[i], key))
                continue;
            if (values[i] != -1 || len != key + 1 ||
                (line[key] != '0' && line[key] != '1'))
                return false;
            values[i] = line[key] - '0';
            break;
        }
        if (i == count) {
            memmove(out, line, size);
            out += size;
        }
        line += size;
    }
    *out = 0;
    return true;
}

bool uc_wlan_steering_requested(const char *config, const struct uc_wlan_binding *binding,
                                bool *enabled)
{
    char wlan[24], aaa[24], peer[24], peer_aaa[24];
    const char *band = binding->five_ghz ? "wifi1" : "wifi0";
    *enabled = false;
    if (!find_wlan(config, binding->ssid, band, wlan, aaa) ||
        !equals(config, wlan, "id", binding->id))
        return false;
    unsigned count = field_count(config, wlan, "no2ghz_oui");
    if (!count)
        return true;
    if (count != 1)
        return false;
    if (equals(config, wlan, "no2ghz_oui", "disabled"))
        return true;
    if (binding->five_ghz || !equals(config, wlan, "no2ghz_oui", "enabled") ||
        !find_wlan(config, binding->ssid, "wifi1", peer, peer_aaa) ||
        !equals(config, peer, "id", binding->id) ||
        field_count(config, peer, "no2ghz_oui") > 1 ||
        (field_count(config, peer, "no2ghz_oui") &&
         !equals(config, peer, "no2ghz_oui", "disabled")))
        return false;
    *enabled = true;
    return true;
}

bool uc_wlan_preview(const char *config, const char *ssid, const char *radio)
{
    char key[65];
    return uc_wlan_key(config, ssid, radio, key);
}


bool uc_wlan_scope(const char *config)
{
    static const char *const wlan[] = { "ssid", "status", "usage", "parent", "devname" };
    static const char *const auth[] = {
        "ssid", "status", "devname", "wpa", "wpa.key.1.mgmt", "wpa.1.pairwise",
        "pmf.status", "ft.status", "radius.macacl.status", "wpa.psk",
    };
    size_t count = 0;
    while (*config) {
        size_t length = strcspn(config, "\n");
        if (!length) {
            config++;
            continue;
        }
        const char *value = memchr(config, '=', length);
        const char *dot = memchr(config, '.', length);
        if (!value || !dot || dot >= value)
            return false;

        const char *const *allowed;
        size_t total;
        if ((size_t)(dot - config) == 8 && !memcmp(config, "wireless", 8)) {
            allowed = wlan;
            total = sizeof(wlan) / sizeof(wlan[0]);
        } else if ((size_t)(dot - config) == 3 && !memcmp(config, "aaa", 3)) {
            allowed = auth;
            total = sizeof(auth) / sizeof(auth[0]);
        } else {
            return false;
        }
        const char *index = dot + 1;
        size_t digits = strspn(index, "0123456789");
        if (!digits || digits > 5 || index + digits >= value || index[digits] != '.')
            return false;
        const char *name = index + digits + 1;
        size_t i = 0;
        while (i < total &&
               (strlen(allowed[i]) != (size_t)(value - name) ||
                memcmp(allowed[i], name, (size_t)(value - name))))
            i++;
        if (i == total || ++count > 15)
            return false;
        config += length;
        if (*config)
            config++;
    }
    /* uc_wlan_key independently requires all 15 exact, unique fields in
     * the matching two rows. No other fields can fit in this scope. */
    return count == 15;
}


static bool named_line(const char *line, size_t length, const char *key)
{
    size_t n = strlen(key);
    return length > n && line[n] == '=' && !memcmp(line, key, n);
}

static bool same_except(const char *before, const char *after,
                        const char *wlan_name, const char *auth_name)
{
    unsigned seen = 0;
    while (*before && *after) {
        size_t a = strcspn(before, "\n"), b = strcspn(after, "\n");
        if (a != b || memcmp(before, after, a)) {
            if (named_line(before, a, wlan_name) && named_line(after, b, wlan_name) &&
                !(seen & 1))
                seen |= 1;
            else if (named_line(before, a, auth_name) && named_line(after, b, auth_name) &&
                     !(seen & 2))
                seen |= 2;
            else
                return false;
        }
        before += a + (before[a] != 0);
        after += b + (after[b] != 0);
    }
    return !*before && !*after && seen == 3;
}

bool uc_wlan_rename(const char *before, const char *after, const char *name,
                    char old[33], char key[65])
{
    char wlan[24], aaa[24], old_wlan[24], old_aaa[24], old_key[65];
    if (!find_wlan(after, name, "wifi0", wlan, aaa) ||
        !get(before, wlan, "ssid", old, 33) || !strcmp(old, name) ||
        !find_wlan(before, old, "wifi0", old_wlan, old_aaa) ||
        strcmp(wlan, old_wlan) || strcmp(aaa, old_aaa) ||
        !uc_wlan_key(before, old, "wifi0", old_key) ||
        !uc_wlan_key(after, name, "wifi0", key) || strcmp(old_key, key))
        return false;

    char wlan_name[32], auth_name[32];
    snprintf(wlan_name, sizeof(wlan_name), "%s.ssid", wlan);
    snprintf(auth_name, sizeof(auth_name), "%s.ssid", aaa);
    return same_except(before, after, wlan_name, auth_name);
}

/* Compare an existing WLAN by controller ID and band. Only the selected
 * wireless and authentication records may differ. */
static unsigned field_count(const char *config, const char *row, const char *name)
{
    char key[80];
    size_t length = (size_t)snprintf(key, sizeof(key), "%s.%s=", row, name);
    unsigned count = 0;
    while (*config) {
        size_t n = strcspn(config, "\n");
        if (n >= length && !memcmp(config, key, length))
            count++;
        config += n + (config[n] == '\n');
    }
    return count;
}

/* UniFi can emit the same PSK twice for a transition-mode WLAN. */
static bool personal_key(const char *config, const char *row, char key[65])
{
    char prefix[48];
    size_t length = (size_t)snprintf(prefix, sizeof(prefix), "%s.wpa.psk=", row);
    bool transition = equals(config, row, "wpa3.transition", "enabled");
    unsigned found = 0;
    while (*config) {
        size_t n = strcspn(config, "\n");
        if (n >= length && !memcmp(config, prefix, length)) {
            size_t bytes = n - length;
            if (bytes < 8 || bytes > 64 || ++found > 2)
                return false;
            if (found == 1) {
                memcpy(key, config + length, bytes);
                key[bytes] = 0;
            } else if (strlen(key) != bytes || memcmp(key, config + length, bytes)) {
                return false;
            }
        }
        config += n + (config[n] == '\n');
    }
    return found == 1 || (found == 2 && transition);
}

/* The installed UCI generator supplies the same port and secret for
 * every address in a list. Reject configurations it cannot render. */
static bool radius_uci_compatible(const struct uc_radius_server *servers, size_t count)
{
    for (size_t i = 1; i < count; i++)
        if (servers[i].port != servers[0].port ||
            strcmp(servers[i].secret, servers[0].secret))
            return false;
    return true;
}

bool uc_wlan_enterprise_security(const char *config, const char *aaa,
                            struct uc_wlan_enterprise *security)
{
    struct uc_wlan_enterprise parsed = {0};
    char pmf[2];
    if (equals(config, aaa, "wpa.key.1.mgmt", "WPA-EAP") &&
        field_count(config, aaa, "dynamic_vlan") &&
        !equals(config, aaa, "dynamic_vlan", "0")) {
        fprintf(stderr, "UniCube Enterprise WLAN %s: dynamic RADIUS VLAN assignment is unsupported; disable Wi-Fi Client VLAN Assignment on its UniFi RADIUS profile\n",
                aaa);
        return false;
    }
    if (!equals(config, aaa, "status", "enabled") ||
        !equals(config, aaa, "wpa", "2") ||
        !equals(config, aaa, "wpa.1.pairwise", "CCMP") ||
        !equals(config, aaa, "wpa.key.1.mgmt", "WPA-EAP") ||
        field_count(config, aaa, "wpa.key.2.mgmt") ||
        (field_count(config, aaa, "wpa.psk") &&
         !equals(config, aaa, "wpa.psk", "") &&
         !equals(config, aaa, "wpa.psk", "letmeinnow")) ||
        !equals(config, aaa, "ft.status", "disabled") ||
        !equals(config, aaa, "radius.macacl.status", "disabled") ||
        !get(config, aaa, "pmf.mode", pmf, sizeof(pmf)) ||
        *pmf < '0' || *pmf > '2' ||
        !equals(config, aaa, "pmf.status", *pmf == '0' ? "disabled" : "enabled") ||
        !uc_wlan_radius_servers(config, aaa, false, parsed.auth, &parsed.auth_count) ||
        !uc_wlan_radius_servers(config, aaa, true, parsed.accounting, &parsed.accounting_count) ||
        !radius_uci_compatible(parsed.auth, parsed.auth_count) ||
        !radius_uci_compatible(parsed.accounting, parsed.accounting_count))
        return false;

    parsed.mode = "eap";
    if (field_count(config, aaa, "wpa3.enhanced_192") &&
        !equals(config, aaa, "wpa3.enhanced_192", "disabled"))
        return false;
    if (field_count(config, aaa, "wpa3.support")) {
        if (!equals(config, aaa, "wpa3.support", "enabled") ||
            (field_count(config, aaa, "wpa3.ft.status") &&
             !equals(config, aaa, "wpa3.ft.status", "disabled")))
            return false;
        if (equals(config, aaa, "wpa3.transition", "enabled") && *pmf == '1')
            parsed.mode = "eap-mixed";
        else if (*pmf == '2' &&
                 (!field_count(config, aaa, "wpa3.transition") ||
                  equals(config, aaa, "wpa3.transition", "disabled")))
            parsed.mode = "eap3";
        else
            return false;
    } else if (field_count(config, aaa, "wpa3.transition") ||
               field_count(config, aaa, "wpa3.ft.status")) {
        return false;
    }

    parsed.okc = equals(config, aaa, "auth_cache", "enabled");
    if ((field_count(config, aaa, "auth_cache") && !parsed.okc &&
         !equals(config, aaa, "auth_cache", "disabled")) ||
        (field_count(config, aaa, "hs20.status") &&
         !equals(config, aaa, "hs20.status", "disabled")))
        return false;

    parsed.pmf = (unsigned)(*pmf - '0');
    *security = parsed;
    return true;
}

static bool personal_wlan(const char *config, const char *wlan, const char *aaa,
                          struct uc_wlan_edit *edit)
{
    char key[65], pmf[16];
    if (!get(config, wlan, "ssid", edit->ssid, sizeof(edit->ssid)) ||
        !uc_lab_ssid(edit->ssid) || !equals(config, aaa, "ssid", edit->ssid) ||
        !equals(config, wlan, "status", "enabled") ||
        !equals(config, wlan, "usage", "user") ||
        !equals(config, aaa, "status", "enabled") ||
        !equals(config, aaa, "wpa", "2") ||
        !equals(config, aaa, "wpa.1.pairwise", "CCMP") ||
        !equals(config, aaa, "ft.status", "disabled") ||
        !equals(config, aaa, "radius.macacl.status", "disabled") ||
        !personal_key(config, aaa, key) || !pilot_security(config, aaa, key, edit->mode) ||
        !get(config, aaa, "pmf.mode", pmf, sizeof(pmf)))
        return false;
    /* Recognize the complete security shape before excluding its records
     * from the unrelated-settings comparison. */
    static const char *const wpa3[] = {"wpa3.support", "wpa3.ft.status", "wpa3.transition"};
    static const char *const sae[] = {"sae.psk.1.psk", "sae.psk.1.mac"};
    for (size_t i = 0; i < sizeof(wpa3) / sizeof(*wpa3); i++)
        if (field_count(config, aaa, wpa3[i]) != (unsigned)!!strcmp(edit->mode, "psk"))
            return false;
    for (size_t i = 0; i < sizeof(sae) / sizeof(*sae); i++)
        if (field_count(config, aaa, sae[i]) != (unsigned)!strcmp(edit->mode, "sae"))
            return false;
    edit->pmf = equals(config, aaa, "pmf.status", "disabled") && !strcmp(pmf, "0") ? 0 :
                equals(config, aaa, "pmf.status", "enabled") &&
                strlen(pmf) == 1 && (*pmf == '1' || *pmf == '2') ? *pmf - '0' : -1;
    if (!strcmp(edit->mode, "sae"))
        return edit->pmf == 2;
    if (!strcmp(edit->mode, "mixed"))
        return edit->pmf == 1;
    return edit->pmf >= 0;
}

static bool editable_field(const char *line, size_t length, const char *row,
                           const char *const fields[])
{
    size_t prefix = strlen(row);
    if (length <= prefix || memcmp(line, row, prefix) || line[prefix] != '.')
        return false;
    line += prefix + 1;
    length -= prefix + 1;
    for (; *fields; fields++) {
        size_t n = strlen(*fields);
        if (length > n && !memcmp(line, *fields, n) && line[n] == '=')
            return true;
    }
    return false;
}

struct wlan_scope_pair { char wlan[24], aaa[24]; };

static bool editable_wlan(const char *config, const char *wlan, const char *aaa,
                          struct uc_wlan_edit *edit)
{
    if (personal_wlan(config, wlan, aaa, edit))
        return true;

    struct uc_wlan_enterprise enterprise;
    if (!get(config, wlan, "ssid", edit->ssid, sizeof(edit->ssid)) ||
        !uc_lab_ssid(edit->ssid) || !equals(config, aaa, "ssid", edit->ssid) ||
        !equals(config, wlan, "status", "enabled") ||
        !equals(config, wlan, "usage", "user") ||
        !uc_wlan_enterprise_security(config, aaa, &enterprise))
        return false;
    strcpy(edit->mode, enterprise.mode);
    edit->pmf = (int)enterprise.pmf;
    return true;
}

static bool radius_groups_match(const struct uc_radius_server *a, size_t na,
                                const struct uc_radius_server *b, size_t nb)
{
    if (na != nb)
        return false;
    for (size_t i = 0; i < na; i++)
        if (a[i].port != b[i].port || strcmp(a[i].address, b[i].address) ||
            strcmp(a[i].secret, b[i].secret))
            return false;
    return true;
}

static bool radius_fields_differ(const char *current, const char *incoming, const char *aaa)
{
    struct uc_wlan_enterprise old, next;
    if (!uc_wlan_enterprise_security(current, aaa, &old) ||
        !uc_wlan_enterprise_security(incoming, aaa, &next))
        return false;
    return !radius_groups_match(old.auth, old.auth_count, next.auth, next.auth_count) ||
           !radius_groups_match(old.accounting, old.accounting_count,
                                next.accounting, next.accounting_count);
}

static bool read_creation_rates(const char *config, const char *row, struct uc_wlan_edit *edit);

static bool editable_beacon_rate(const char *config, const char *wlan, unsigned *rate)
{
    *rate = 0;
    unsigned count = field_count(config, wlan, "beacon_rate");
    if (!count)
        return true;
    if (count != 1)
        return false;
    if (equals(config, wlan, "beacon_rate", "1000"))
        *rate = 1000;
    else if (equals(config, wlan, "beacon_rate", "6000"))
        *rate = 6000;
    else if (equals(config, wlan, "beacon_rate", "12000"))
        *rate = 12000;
    return *rate != 0;
}

static bool five_ghz_rate_preset(const struct uc_wlan_edit *rates)
{
    unsigned rate = rates->beacon_rate;
    return (rate == 0 || rate == 6000 || rate == 12000) &&
           rates->data_rate == rate && rates->management_rate == rate &&
           !rates->cck_rates;
}

static void retain_wlan_scope(const char *config, const struct wlan_scope_pair *rows,
                              const struct uc_wlan_change *changes,
                              size_t count, char *out)
{
    static const char *const identity[] = {"ssid", NULL};
    static const char *const isolation[] = {"l2_isolation", NULL};
    static const char *const steering[] = {"no2ghz_oui", NULL};
    static const char *const beacon[] = {"beacon_rate", "minrate_data", "mgmt_rate", "minrate_cck_rates.status", "pureg", NULL};
    static const char *const auth[] = {
        "ssid", "pmf.status", "pmf.mode", NULL
    };
    static const char *const security[] = {
        "wpa.key.1.mgmt", "wpa3.support", "wpa3.ft.status", "wpa3.transition",
        "sae.psk.1.psk", "sae.psk.1.mac", NULL
    };
    while (*config) {
        size_t n = strcspn(config, "\n");
        size_t record = n + (config[n] == '\n');
        bool editable = false;
        for (size_t i = 0; i < count && !editable; i++)
            editable = editable_field(config, n, rows[i].wlan, identity) ||
                       (changes[i].isolation_changed &&
                        editable_field(config, n, rows[i].wlan, isolation)) ||
                       (changes[i].steering_changed &&
                        editable_field(config, n, rows[i].wlan, steering)) ||
                       (changes[i].beacon_rate_changed &&
                        editable_field(config, n, rows[i].wlan, beacon)) ||
                       editable_field(config, n, rows[i].aaa, auth) ||
                       (strcmp(changes[i].old.mode, changes[i].next.mode) &&
                        editable_field(config, n, rows[i].aaa, security));
        for (size_t i = 0; i < count && !editable; i++) {
            size_t prefix = strlen(rows[i].aaa);
            editable = changes[i].radius_row[0] && n > prefix + 13 &&
                       !memcmp(config, rows[i].aaa, prefix) &&
                       (!memcmp(config + prefix, ".radius.auth.", 13) ||
                        !memcmp(config + prefix, ".radius.acct.", 13));
        }
        if (!editable) {
            memcpy(out, config, record);
            out += record;
        }
        config += record;
    }
    *out = 0;
}

static size_t plan_beacon_only(const char *current, const char *incoming,
                               struct uc_wlan_change changes[UC_MAX_WLANS])
{
    static const char *const fields[] = {
        "beacon_rate", "minrate_data", "mgmt_rate", "minrate_cck_rates.status", "pureg", NULL
    };
    struct uc_wlan_binding inventory[UC_MAX_WLANS];
    struct wlan_scope_pair rows[UC_MAX_WLANS];
    size_t size = uc_wlan_bindings(current, inventory), count = 0;
    for (size_t i = 0; i < size; i++) {
        const struct uc_wlan_binding *binding = &inventory[i];
        if (binding->five_ghz)
            continue;
        char *wlan = rows[count].wlan, *aaa = rows[count].aaa;
        struct uc_wlan_change change = {0};
        if (!find_wlan(current, binding->ssid, "wifi0", wlan, aaa) ||
            !editable_beacon_rate(current, wlan, &change.old.beacon_rate) ||
            !editable_beacon_rate(incoming, wlan, &change.next.beacon_rate) ||
            change.old.beacon_rate == change.next.beacon_rate ||
            !read_creation_rates(current, wlan, &change.old) ||
            !read_creation_rates(incoming, wlan, &change.next))
            continue;
        strcpy(change.old.ssid, binding->ssid);
        strcpy(change.next.ssid, binding->ssid);
        change.beacon_rate_changed = true;
        changes[count++] = change;
    }
    if (!count)
        return 0;
    char *before = malloc(strlen(current) + 1), *after = malloc(strlen(incoming) + 1);
    bool match = false;
    if (before && after) {
        const char *configs[] = {current, incoming};
        char *outputs[] = {before, after};
        for (size_t k = 0; k < 2; k++) {
            const char *line = configs[k];
            char *out = outputs[k];
            while (*line) {
                size_t length = strcspn(line, "\n");
                size_t record = length + (line[length] == '\n');
                bool rate = false;
                for (size_t j = 0; j < count; j++)
                    rate |= editable_field(line, length, rows[j].wlan, fields);
                if (!rate) {
                    memcpy(out, line, record);
                    out += record;
                }
                line += record;
            }
            *out = '\0';
        }
        match = uc_config_scope_creation(before, after);
    }
    free(before);
    free(after);
    return match ? count : 0;
}

size_t uc_wlan_plan_edits(const char *current, const char *incoming,
                          struct uc_wlan_change changes[UC_MAX_WLANS])
{
    struct uc_wlan_binding inventory[UC_MAX_WLANS];
    struct wlan_scope_pair rows[UC_MAX_WLANS];
    size_t count = 0, size = uc_wlan_bindings(current, inventory);
    for (size_t i = 0; i < size; i++) {
        const struct uc_wlan_binding *binding = &inventory[i];
        const char *band = binding->five_ghz ? "wifi1" : "wifi0";
        char *wlan = rows[count].wlan, *aaa = rows[count].aaa;
        struct uc_wlan_change *change = &changes[count];
        if (!find_wlan(current, binding->ssid, band, wlan, aaa) ||
            !equals(incoming, wlan, "id", binding->id) ||
            !equals(incoming, wlan, "parent", band) ||
            !equals(incoming, wlan, "devname", binding->name) ||
            !equals(incoming, aaa, "devname", binding->name) ||
            !editable_wlan(current, wlan, aaa, &change->old) ||
            !editable_wlan(incoming, wlan, aaa, &change->next))
            continue;
        /* Enterprise mode edits preserve RADIUS records and stay within Enterprise. */
        if ((!strncmp(change->old.mode, "eap", 3)) !=
            (!strncmp(change->next.mode, "eap", 3)))
            continue;
        change->isolation_requested = equals(incoming, wlan, "l2_isolation", "enabled");
        change->isolation_changed = binding->isolation_specified &&
            field_count(incoming, wlan, "l2_isolation") == 1 &&
            (change->isolation_requested || equals(incoming, wlan, "l2_isolation", "disabled")) &&
            binding->isolation_requested != change->isolation_requested;
        struct uc_wlan_binding requested = *binding;
        strcpy(requested.ssid, change->next.ssid);
        bool old_steering, new_steering;
        if (!uc_wlan_steering_requested(current, binding, &old_steering) ||
            !uc_wlan_steering_requested(incoming, &requested, &new_steering))
            continue;
        change->steering_changed = old_steering != new_steering;
        change->steering_requested = new_steering;
        change->beacon_rate_changed =
            editable_beacon_rate(current, wlan, &change->old.beacon_rate) &&
            editable_beacon_rate(incoming, wlan, &change->next.beacon_rate) &&
            change->old.beacon_rate != change->next.beacon_rate &&
            read_creation_rates(current, wlan, &change->old) &&
            read_creation_rates(incoming, wlan, &change->next) &&
            (!binding->five_ghz ||
             (five_ghz_rate_preset(&change->old) &&
              five_ghz_rate_preset(&change->next)));
        change->radius_row[0] = '\0';
        if (!strncmp(change->old.mode, "eap", 3) && radius_fields_differ(current, incoming, aaa))
            strcpy(change->radius_row, aaa);
        if (!strcmp(change->old.ssid, change->next.ssid) &&
            !strcmp(change->old.mode, change->next.mode) &&
            change->old.pmf == change->next.pmf && !change->isolation_changed && !change->radius_row[0] && !change->steering_changed &&
            !change->beacon_rate_changed)
            continue;
        change->five_ghz = binding->five_ghz;
        strcpy(change->id, binding->id);
        count++;
    }
    if (!count)
        return plan_beacon_only(current, incoming, changes);

    char *before = malloc(strlen(current) + 1);
    char *after = malloc(strlen(incoming) + 1);
    bool valid = false;
    bool isolation_change = false;
    for (size_t i = 0; i < count; i++)
        isolation_change |= changes[i].isolation_changed;
    if (before && after) {
        retain_wlan_scope(current, rows, changes, count, before);
        retain_wlan_scope(incoming, rows, changes, count, after);
        valid = uc_config_scope_refs(before, after, NULL, 0, NULL, true);
        if (!valid && isolation_change) {
            fprintf(stderr, "UniCube isolation edit also changes other controller fields\n");
            uc_config_scope_creation(before, after);
        }
    }
    free(before);
    free(after);
    return valid ? count : plan_beacon_only(current, incoming, changes);
}

/* Reconcile only the independently attested visibility and PMF fields. */
bool uc_wlan_reconcile_options(char *baseline, size_t capacity, const char *incoming,
                               const char *ssid, const char *band, bool hidden,
                               unsigned pmf, const char *dtim, bool uapsd)
{
    char old_wlan[24], old_aaa[24], wlan[24], aaa[24];
    if (pmf > 2 || !find_wlan(baseline, ssid, band, old_wlan, old_aaa) ||
        !find_wlan(incoming, ssid, band, wlan, aaa))
        return false;
    char mode[] = {(char)('0' + pmf), 0};
    const char *visibility = hidden ? "true" : "false";
    const char *rows[] = {wlan, aaa, aaa, aaa, wlan, wlan};
    const char *old_rows[] = {old_wlan, old_aaa, old_aaa, old_aaa, old_wlan, old_wlan};
    const char *fields[] = {"hide_ssid", "hide_ssid", "pmf.status", "pmf.mode", "dtim_period", "uapsd"};
    const char *values[] = {visibility, visibility, pmf ? "enabled" : "disabled", mode, dtim, uapsd ? "enabled" : "disabled"};
    /* Validate an incoming SAE credential before changing the snapshot. */
    char key[65], incoming_key[65], mode_name[16];
    bool reconcile_sae = pmf && equals(incoming, aaa, "wpa.key.1.mgmt", "SAE");
    if (reconcile_sae &&
        (!personal_key(baseline, old_aaa, key) ||
         !personal_key(incoming, aaa, incoming_key) || strcmp(key, incoming_key) ||
         !pilot_security(incoming, aaa, key, mode_name) ||
         strcmp(mode_name, pmf == 2 ? "sae" : "mixed")))
        return false;

    const struct { const char *name, *value; } sae_fields[] = {
        {"sae.anti_clogging", "5"}, {"sae.sync", "5"},
        {"sae.psk.1.mac", "ff:ff:ff:ff:ff:ff"}, {"sae.psk.1.psk", key},
        {"wpa3.support", "enabled"}, {"wpa3.ft.status", "disabled"},
        {"wpa3.transition", pmf == 2 ? "disabled" : "enabled"},
    };
    size_t used = strlen(baseline) + 1;
    if (used > capacity)
        return false;
    for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); i++) {
        char previous[16];
        if (!equals(incoming, rows[i], fields[i], values[i]) ||
            !get(baseline, old_rows[i], fields[i], previous, sizeof(previous)))
            return false;
        size_t growth = strlen(values[i]) > strlen(previous) ?
                        strlen(values[i]) - strlen(previous) : 0;
        if (growth > capacity - used)
            return false;
        used += growth;
    }
    if (reconcile_sae) {
        /* Budget for a separating newline even if the snapshot already ends in one. */
        for (size_t i = 0; i < sizeof(sae_fields) / sizeof(*sae_fields); i++) {
            if (((i == 2 || i == 3) && pmf != 2) ||
                !equals(incoming, aaa, sae_fields[i].name, sae_fields[i].value) ||
                field_count(baseline, old_aaa, sae_fields[i].name))
                continue;
            size_t growth = strlen(old_aaa) + strlen(sae_fields[i].name) +
                            strlen(sae_fields[i].value) + 4;
            if (growth > capacity - used)
                return false;
            used += growth;
        }
    }
    for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); i++) {
        char key[48];
        snprintf(key, sizeof(key), "%s.%s=", old_rows[i], fields[i]);
        size_t size = strlen(key), length = strlen(values[i]);
        for (char *line = baseline; *line;) {
            size_t n = strcspn(line, "\n");
            if (n > size && !memcmp(line, key, size)) {
                memmove(line + size + length, line + n, strlen(line + n) + 1);
                memcpy(line + size, values[i], length);
                break;
            }
            line += n + (line[n] == '\n');
        }
    }
    if (reconcile_sae) {
        if (equals(baseline, old_aaa, "wpa.key.1.mgmt", "WPA-PSK")) {
            char field_key[64];
            snprintf(field_key, sizeof(field_key), "%s.wpa.key.1.mgmt=", old_aaa);
            size_t size = strlen(field_key);
            for (char *line = baseline; *line; line += strcspn(line, "\n") + 1) {
                if (!strncmp(line, field_key, size)) {
                    char *value = line + size;
                    memmove(value + 3, value + 7, strlen(value + 7) + 1);
                    memcpy(value, "SAE", 3);
                    break;
                }
                if (!strchr(line, '\n'))
                    break;
            }
        }
        for (size_t i = 0; i < sizeof(sae_fields) / sizeof(*sae_fields); i++) {
            if ((i == 2 || i == 3) && pmf != 2)
                continue;
            if (!equals(incoming, aaa, sae_fields[i].name, sae_fields[i].value) ||
                field_count(baseline, old_aaa, sae_fields[i].name))
                continue;
            size_t length = strlen(baseline);
            char record[128];
            int n = snprintf(record, sizeof(record), "%s%s.%s=%s\n",
                             length && baseline[length - 1] != '\n' ? "\n" : "",
                             old_aaa, sae_fields[i].name, sae_fields[i].value);
            if (n > 0 && (size_t)n < sizeof(record) && (size_t)n < capacity - length)
                memcpy(baseline + length, record, (size_t)n + 1);
        }
    }
    return true;
}

/* Check explicit dependencies of a native personal WLAN before the full
 * delta comparison. The deployment maps controller br0 to OpenWrt br-lan. */
static bool read_creation_rates(const char *config, const char *row, struct uc_wlan_edit *edit)
{
    static const char *const fields[] = {"minrate_data", "beacon_rate", "mgmt_rate"};
    unsigned *rates[] = {&edit->data_rate, &edit->beacon_rate, &edit->management_rate};
    for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); i++) {
        char value[8];
        *rates[i] = 0;
        unsigned count = field_count(config, row, fields[i]);
        if (!count)
            continue;
        if (count != 1 || !get(config, row, fields[i], value, sizeof(value)) ||
            !*value || strspn(value, "0123456789") != strlen(value))
            return false;
        *rates[i] = (unsigned)atoi(value);
        if (!*rates[i] || *rates[i] > 54000 || *rates[i] % 100)
            return false;
    }
    if (field_count(config, row, "pureg") > 1 ||
        field_count(config, row, "minrate_cck_rates.status") > 1)
        return false;
    edit->pureg = equals(config, row, "pureg", "1");
    if (field_count(config, row, "pureg") && !edit->pureg &&
        !equals(config, row, "pureg", "0"))
        return false;
    edit->cck_rates = equals(config, row, "minrate_cck_rates.status", "true");
    edit->cck_disabled = equals(config, row, "minrate_cck_rates.status", "false");
    return !(edit->pureg && edit->cck_rates) &&
           (edit->cck_rates || !field_count(config, row, "minrate_cck_rates.status") ||
            edit->cck_disabled);
}

/* A radio can adopt legacy defaults during creation when every requested
 * 2.4 GHz WLAN explicitly asks for the same policy. */
bool uc_wlan_uniform_legacy_defaults(const char *config)
{
    struct uc_wlan_binding inventory[UC_MAX_WLANS];
    size_t count = uc_wlan_bindings(config, inventory);
    bool found = false;
    for (size_t i = 0; i < count; i++) {
        if (inventory[i].five_ghz)
            continue;
        char wlan[24], aaa[24];
        struct uc_wlan_edit request = {0};
        if (!find_wlan(config, inventory[i].ssid, "wifi0", wlan, aaa) ||
            !read_creation_rates(config, wlan, &request) ||
            request.data_rate != 1000 || request.beacon_rate != 1000 ||
            request.management_rate != 1000 || !request.cck_rates)
            return false;
        found = true;
    }
    return found;
}

bool uc_wlan_shared_rates(const char *config, bool five_ghz,
                          struct uc_radio_rate_plan *plan)
{
    static const unsigned rates[] = {1000, 2000, 5500, 6000, 9000, 11000,
                                     12000, 18000, 24000, 36000, 48000, 54000};
    struct uc_wlan_binding inventory[UC_MAX_WLANS];
    size_t count = uc_wlan_bindings(config, inventory);
    struct uc_radio_rate_plan selected = {0};
    bool found = false, defaults = false;
    const char *band = five_ghz ? "wifi1" : "wifi0";
    for (size_t i = 0; i < count; i++) {
        if (inventory[i].five_ghz != five_ghz)
            continue;
        char wlan[24], aaa[24];
        struct uc_wlan_edit request = {0};
        if (!find_wlan(config, inventory[i].ssid, band, wlan, aaa) ||
            !read_creation_rates(config, wlan, &request))
            return false;
        found = true;
        bool legacy = !five_ghz && !request.pureg &&
            !request.cck_disabled;
        if ((!request.data_rate && !request.pureg &&
             (five_ghz || legacy)) ||
            (legacy && request.data_rate <= 1000) ||
            (five_ghz && request.data_rate <= 6000)) {
            defaults = true;
            continue;
        }
        unsigned minimum = 0, basic = 0;
        for (size_t j = 0; j < sizeof(rates) / sizeof(*rates); j++) {
            unsigned rate = rates[j];
            if ((!legacy && (rate < 6000 || rate == 11000)) ||
                rate < request.data_rate)
                continue;
            if (!minimum)
                minimum = rate;
            if (rate == request.management_rate)
                basic = rate;
        }
        if (!minimum)
            return false;
        if (!selected.minimum || minimum < selected.minimum ||
            (minimum == selected.minimum && legacy && !selected.legacy))
            selected = (struct uc_radio_rate_plan){ minimum, basic ? basic : minimum, legacy };
    }
    if (!found)
        return false;
    *plan = defaults ? (struct uc_radio_rate_plan){ .legacy = !five_ghz } : selected;
    return true;
}

static bool read_creation_options(const char *config, const char *wlan,
                                  const char *aaa, struct uc_wlan_edit *edit)
{
    char value[16];
    edit->eapol = 2;
    if (field_count(config, aaa, "eapol_version")) {
        if (!get(config, aaa, "eapol_version", value, sizeof(value)) ||
            (strcmp(value, "1") && strcmp(value, "2")))
            return false;
        edit->eapol = (unsigned)(value[0] - '0');
    }
    edit->group_rekey = 0;
    if (field_count(config, aaa, "wpa.group_rekey")) {
        if (!get(config, aaa, "wpa.group_rekey", value, sizeof(value)) || !*value ||
            strlen(value) > 5 || strspn(value, "0123456789") != strlen(value))
            return false;
        edit->group_rekey = (unsigned)atoi(value);
        if (edit->group_rekey > 86400)
            return false;
    }
    if (field_count(config, aaa, "iapp_key")) {
        char metadata[33];
        if (!get(config, aaa, "iapp_key", metadata, sizeof(metadata)) ||
            strlen(metadata) != 32 || strspn(metadata, "0123456789abcdefABCDEF") != 32)
            return false;
    }
    edit->dtim = 2;
    if (field_count(config, wlan, "dtim_period")) {
        if (!get(config, wlan, "dtim_period", value, sizeof(value)) ||
            !*value || strspn(value, "0123456789") != strlen(value) ||
            strlen(value) > 3)
            return false;
        edit->dtim = (unsigned)atoi(value);
        if (!edit->dtim || edit->dtim > 255)
            return false;
    }
    edit->hidden = equals(config, wlan, "hide_ssid", "true");
    const char *hidden = edit->hidden ? "true" : "false";
    if ((field_count(config, wlan, "hide_ssid") || field_count(config, aaa, "hide_ssid")) &&
        (!equals(config, wlan, "hide_ssid", hidden) || !equals(config, aaa, "hide_ssid", hidden)))
        return false;
    edit->uapsd = equals(config, wlan, "uapsd", "enabled");
    return !field_count(config, wlan, "uapsd") || edit->uapsd ||
           equals(config, wlan, "uapsd", "disabled");
}

struct creation_default { bool auth; const char *field, *value; };

static const struct creation_default creation_defaults[] = {
    {true, "p2p", "disabled"}, {true, "p2p_cross_connect", "disabled"},
    {true, "proxy_arp", "disabled"}, {true, "tdls_prohibit", "disabled"},
    {true, "pmf.cipher", "AES-128-CMAC"}, {true, "verbose", "2"},
    {true, "sae.anti_clogging", "5"}, {true, "sae.sync", "5"},
    {false, "addmtikie", "disabled"}, {false, "authmode", "1"},
    {false, "autowds", "disabled"}, {false, "element_adopt", "disabled"},
    {false, "mac_acl.policy", "deny"}, {false, "mac_acl.status", "enabled"},
    {false, "mcast.enhance", "0"}, {false, "mcastrate", "auto"},
    {false, "multicast.inspect", "false"}, {false, "no2ghz_oui", "disabled"},
    {false, "puren", "0"},
    {false, "schedule_enabled", "disabled"}, {false, "security", "none"},
    {false, "vport", "disabled"}, {false, "vwire", "disabled"},
    {false, "wds", "disabled"}, {false, "wmm", "enabled"},
};

static bool matches_creation_default(const char *line, size_t n, const char *wlan,
                                     const char *aaa)
{
    for (size_t i = 0; i < sizeof(creation_defaults) / sizeof(*creation_defaults); i++) {
        const struct creation_default *d = &creation_defaults[i];
        char record[96];
        int length = snprintf(record, sizeof(record), "%s.%s=%s",
                              d->auth ? aaa : wlan, d->field, d->value);
        if (length > 0 && (size_t)length == n && !memcmp(line, record, n))
            return true;
    }
    return false;
}

/* A bridge table index is not a VLAN ID. Require the selected bridge to
 * contain the matching tagged Ethernet uplink before selecting a network. */
static bool creation_bridge(const char *config, const char *aaa, unsigned *row, unsigned *vid)
{
    char name[16];
    *row = 1;
    *vid = 0;
    if (!get(config, aaa, "br.devname", name, sizeof(name)))
        return false;
    if (!strcmp(name, "br0"))
        return true;
    bool dotted = !strncmp(name, "br0.", 4);
    const char *digits = name + (dotted ? 4 : 2);
    if (strncmp(name, "br", 2) || *digits < '1' || *digits > '9' ||
        strlen(digits) > 4 || strspn(digits, "0123456789") != strlen(digits))
        return false;
    *vid = (unsigned)strtoul(digits, NULL, 10);
    if (*vid < 2 || *vid > 4094 || !equals(config, "vlan", "status", "enabled"))
        return false;
    char uplink[16];
    snprintf(uplink, sizeof(uplink), "eth0.%u", *vid);
    char second[16];
    snprintf(second, sizeof(second), "eth1.%u", *vid);
    unsigned bridges = 0, uplinks = 0, second_ports = 0;
    for (unsigned b = 2; b <= 32; b++) {
        char key[40];
        snprintf(key, sizeof(key), "bridge.%u", b);
        if (!equals(config, key, "devname", name))
            continue;
        bridges++;
        *row = b;
        for (unsigned p = 1; p <= 32; p++) {
            snprintf(key, sizeof(key), "bridge.%u.port.%u", b, p);
            if (equals(config, key, "devname", uplink))
                uplinks++;
            if (equals(config, key, "devname", second))
                second_ports++;
        }
    }
    unsigned tags = 0, second_tags = 0;
    for (unsigned i = 1; i <= 32; i++) {
        char key[24];
        snprintf(key, sizeof(key), "vlan.%u", i);
        bool primary = equals(config, key, "devname", "eth0");
        bool secondary = dotted && equals(config, key, "devname", "eth1");
        if ((primary || secondary) && equals(config, key, "id", digits)) {
            if ((!dotted || field_count(config, key, "status")) && !equals(config, key, "status", "enabled"))
                return false;
            tags += primary;
            second_tags += secondary;
        }
    }
    return bridges == 1 && uplinks == 1 && tags == 1 &&
           second_ports == (unsigned)dotted && second_tags == (unsigned)dotted;
}

static bool create_identity(const char *config, const char *ssid,
                             const char *band, struct uc_wlan_edit *edit,
                             char id[25], char key[65], struct uc_wlan_enterprise *enterprise,
                             unsigned *bridge, unsigned *vid)
{
    char wlan[24], aaa[24], device[24];
    if ((strcmp(band, "wifi0") && strcmp(band, "wifi1")) ||
        !find_wlan(config, ssid, band, wlan, aaa) ||
        !uc_wlan_identity(config, ssid, band, device, id) || !*id ||
        !creation_bridge(config, aaa, bridge, vid) || (*vid && !enterprise))
        return false;
    const struct { const char *row, *field, *value; } required[] = {
        {wlan, "mode", "master"}, {aaa, "id", id},
        {"bridge.1", "devname", "br0"}, {wlan, "is_guest", "false"},
        {aaa, "is_guest", "false"},
    };
    for (size_t i = 0; i < sizeof(required) / sizeof(*required); i++) {
        if (!equals(config, required[i].row, required[i].field, required[i].value)) {
            fprintf(stderr, "UniCube WLAN creation invalid field: %s.%s\n",
                    required[i].row, required[i].field);
            return false;
        }
    }
    if (field_count(config, wlan, "l2_isolation") != 1 ||
        (!equals(config, wlan, "l2_isolation", "disabled") &&
         (!enterprise || !equals(config, wlan, "l2_isolation", "enabled"))))
        return false;
    if (enterprise && uc_wlan_enterprise_security(config, aaa, enterprise)) {
        strcpy(edit->ssid, ssid);
        strcpy(edit->mode, enterprise->mode);
        edit->pmf = (int)enterprise->pmf;
        *key = 0;
    } else if (!personal_wlan(config, wlan, aaa, edit) || !personal_key(config, aaa, key)) {
        static const char *const fields[] = {
            "wpa.psk", "wpa.key.1.mgmt", "pmf.mode", "pmf.status",
            "wpa3.support", "wpa3.ft.status", "wpa3.transition",
            "sae.psk.1.psk", "sae.psk.1.mac", "wpa", "wpa.1.pairwise",
            "ft.status", "radius.macacl.status"
        };
        for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); i++)
            fprintf(stderr, "UniCube WLAN creation %s.%s count=%u\n",
                    aaa, fields[i], field_count(config, aaa, fields[i]));
        if (equals(config, aaa, "wpa.key.1.mgmt", "WPA-EAP")) {
            struct uc_wlan_enterprise radius = {0};
            fprintf(stderr,
                    "UniCube WPA2 Enterprise shape: wpa2=%d ccmp=%d ft-off=%d mac-auth-off=%d psk-empty=%d auth-valid=%d acct-valid=%d\n",
                    equals(config, aaa, "wpa", "2"),
                    equals(config, aaa, "wpa.1.pairwise", "CCMP"),
                    equals(config, aaa, "ft.status", "disabled"),
                    equals(config, aaa, "radius.macacl.status", "disabled"),
                    equals(config, aaa, "wpa.psk", ""),
                    uc_wlan_radius_servers(config, aaa, false, radius.auth, &radius.auth_count),
                    uc_wlan_radius_servers(config, aaa, true, radius.accounting, &radius.accounting_count));
        }
        fprintf(stderr, "UniCube WLAN creation unsupported security: %s\n", aaa);
        return false;
    }
    edit->rrm = equals(config, aaa, "11k.status", "enabled");
    if (!edit->rrm && field_count(config, aaa, "11k.status") &&
        !equals(config, aaa, "11k.status", "disabled"))
        return false;
    edit->bss_transition = equals(config, aaa, "bss_transition", "enabled");
    if (!edit->bss_transition && field_count(config, aaa, "bss_transition") &&
        !equals(config, aaa, "bss_transition", "disabled")) {
        fprintf(stderr, "UniCube WLAN creation invalid field: %s.bss_transition\n", aaa);
        return false;
    }
    /* OpenWrt generates this at radio scope. Creation can preserve an
     * existing disabled setting, but cannot change a shared radio. */
    if (field_count(config, aaa, "country_beacon") &&
        !equals(config, aaa, "country_beacon", "disabled")) {
        fprintf(stderr, "UniCube WLAN creation unsupported radio setting: %s.country_beacon\n", aaa);
        return false;
    }
    /* UniFi labels the emulated AC In-Wall backend madwifi. Verify the
     * corresponding AirCube backend in the apply helper. */
    if (field_count(config, aaa, "driver") && !equals(config, aaa, "driver", "madwifi")) {
        fprintf(stderr, "UniCube WLAN creation unsupported field: %s.driver\n", aaa);
        return false;
    }
    if (!read_creation_options(config, wlan, aaa, edit) || !read_creation_rates(config, wlan, edit))
        return false;
    unsigned memberships = 0;
    for (unsigned port = 1; port <= 32; port++) {
        char row[32];
        snprintf(row, sizeof(row), "bridge.%u.port.%u", *bridge, port);
        if (equals(config, row, "devname", device))
            memberships++;
    }
    if (memberships != 1)
        return false;
    size_t length = strlen(key);
    if (length > 63)
        return false;
    for (size_t i = 0; i < length; i++)
        if ((unsigned char)key[i] < 32 || (unsigned char)key[i] > 126)
            return false;
    return true;
}

bool uc_wlan_create_identity(const char *config, const char *ssid,
                             const char *band, struct uc_wlan_edit *edit,
                             char id[25], char key[65])
{
    unsigned bridge, vid;
    return create_identity(config, ssid, band, edit, id, key, NULL, &bridge, &vid);
}

/* UniFi can reuse numeric row slots when inserting a WLAN. Compare
 * existing wireless and AAA records under their previous row identifiers. */
static bool wlan_row_map(const char *current, const char *incoming,
                         const struct uc_wlan_binding *old, size_t count,
                         struct wlan_scope_pair *before, struct wlan_scope_pair *after)
{
    for (size_t i = 0; i < count; i++) {
        const char *band = old[i].five_ghz ? "wifi1" : "wifi0";
        if (!find_wlan(current, old[i].ssid, band, before[i].wlan, before[i].aaa) ||
            !find_wlan(incoming, old[i].ssid, band, after[i].wlan, after[i].aaa) ||
            !equals(incoming, after[i].wlan, "id", old[i].id))
            return false;
    }
    return true;
}

static size_t mapped_row(const char *line, size_t n,
                         const struct wlan_scope_pair *before,
                         const struct wlan_scope_pair *after, size_t count,
                         const char **replacement)
{
    for (size_t i = 0; i < count; i++) {
        const char *from[] = {after[i].wlan, after[i].aaa};
        const char *to[] = {before[i].wlan, before[i].aaa};
        for (size_t field = 0; field < 2; field++) {
            size_t length = strlen(from[field]);
            if (n > length && line[length] == '.' && !memcmp(line, from[field], length)) {
                *replacement = to[field];
                return length;
            }
        }
    }
    return 0;
}

/* Controller table indices can move when a WLAN is inserted. Match those
 * rows by devname and preserve every record on existing interfaces. */
static bool device_row_map(const char *current, const char *incoming,
                           const char *table, unsigned limit, unsigned *map)
{
    for (unsigned old = 1; old <= limit; old++) {
        char row[24], device[24];
        snprintf(row, sizeof(row), "%s.%u", table, old);
        if (!get(current, row, "devname", device, sizeof(device)))
            continue;
        unsigned matches = 0;
        for (unsigned new = 1; new <= limit; new++) {
            snprintf(row, sizeof(row), "%s.%u", table, new);
            if (!equals(incoming, row, "devname", device))
                continue;
            if (map[new]) {
                fprintf(stderr, "UniCube WLAN row mapping conflicts at %s.%u\n", table, new);
                return false;
            }
            map[new] = old;
            matches++;
        }
        if (matches != 1) {
            fprintf(stderr, "UniCube WLAN row mapping: %s.%u has %u matches\n",
                    table, old, matches);
            return false;
        }
    }
    return true;
}

static unsigned stateless_wlan_netconf(const char *config, const char *device)
{
    unsigned found = 0;
    for (unsigned i = 1; i <= 32; i++) {
        char row[24];
        snprintf(row, sizeof(row), "netconf.%u", i);
        if (!equals(config, row, "devname", device))
            continue;
        if (found || !equals(config, row, "status", "enabled") ||
            !equals(config, row, "ip", "0.0.0.0") ||
            !equals(config, row, "autoip.status", "disabled") ||
            !equals(config, row, "promisc", "enabled") ||
            !equals(config, row, "up", "disabled")) {
            fprintf(stderr, "UniCube WLAN creation unsupported netconf row: %s\n", row);
            return 0;
        }
        found = i;
    }
    return found;
}

static unsigned qos_device_row(const char *config, const char *table, const char *device)
{
    unsigned found = 0;
    for (unsigned i = 1; i <= 16; i++) {
        char row[24];
        snprintf(row, sizeof(row), "%s.%u", table, i);
        if (equals(config, row, "devname", device)) {
            if (found)
                return 0;
            found = i;
        }
    }
    return found;
}

static bool filter_new_wlan(const char *incoming, const char *input, char *filtered,
                            const struct uc_wlan_binding *added,
                            struct uc_wlan_create *plan)
{
    plan->enterprise.auth_count = 0;
    const char *band = added->five_ghz ? "wifi1" : "wifi0";
    char wlan[24], aaa[24], id[25];
    unsigned bridge;
    if (!find_wlan(incoming, added->ssid, band, wlan, aaa) ||
        !create_identity(incoming, added->ssid, band, &plan->edit, id, plan->key,
                         &plan->enterprise, &bridge, &plan->vid)) {
        fputs("UniCube WLAN creation: identity, security or bridge dependency failed\n", stderr);
        return false;
    }
    if (!uc_wlan_steering_requested(incoming, added, &plan->steering))
        return false;
    plan->isolation_id[0] = '\0';
    if (added->isolation_requested)
        strcpy(plan->isolation_id, id);
    fprintf(stderr, "UniCube WLAN creation candidate rows: %s %s\n", wlan, aaa);

    char radius_auth[40], radius_acct[40];
    snprintf(radius_auth, sizeof(radius_auth), "%s.radius.auth.", aaa);
    snprintf(radius_acct, sizeof(radius_acct), "%s.radius.acct.", aaa);

    unsigned acl_row;
    if (!uc_lock_creation_row(incoming, added->name, &acl_row, plan->deny, &plan->deny_count))
        return false;
    char acl_prefix[24];
    size_t acl_len = (size_t)snprintf(acl_prefix, sizeof(acl_prefix), "macacl.%u.", acl_row);

    /* Drop only the new interface's known records. Any additional dependency
     * or unrelated change still has to pass the full configuration comparison. */
    static const char *const wireless[] = {
        "ssid", "id", "parent", "devname", "status", "usage",
        "mode", "is_guest", "l2_isolation", "hide_ssid", "dtim_period", "uapsd", "minrate_data",
        "beacon_rate", "mgmt_rate", "minrate_cck_rates.status", "pureg", "no2ghz_oui", NULL
    };
    static const char *const auth[] = {
        "ssid", "devname", "status", "wpa", "wpa.1.pairwise", "ft.status",
        "radius.macacl.status", "wpa.psk", "wpa.key.1.mgmt", "pmf.status",
        "pmf.mode", "id", "br.devname", "is_guest", "wpa3.support",
        "wpa3.ft.status", "wpa3.transition", "sae.psk.1.psk",
        "sae.psk.1.mac", "11k.status", "bss_transition", "country_beacon", "driver", "eapol_version", "hide_ssid", "wpa.group_rekey", "iapp_key", NULL
    };
    unsigned netconf = stateless_wlan_netconf(incoming, added->name);
    if (!netconf)
        return false;
    char new_netconf[24];
    snprintf(new_netconf, sizeof(new_netconf), "netconf.%u", netconf);
    static const char *const netconf_fields[] = {
        "devname", "status", "ip", "autoip.status", "promisc", "up", NULL
    };
    unsigned qos_if = qos_device_row(incoming, "qos.if", added->name);
    unsigned qos_vap = qos_device_row(incoming, "qos.vap", added->name);
    if (!qos_if || !qos_vap)
        return false;
    char new_if[24], new_vap[24], vap_id[16];
    snprintf(new_if, sizeof(new_if), "qos.if.%u", qos_if);
    snprintf(new_vap, sizeof(new_vap), "qos.vap.%u", qos_vap);
    snprintf(vap_id, sizeof(vap_id), "%u", qos_vap);
    const char *speed = added->five_ghz ? "867" : "300";
    if (!equals(incoming, new_if, "devspeed", speed) ||
        !equals(incoming, new_vap, "id", vap_id) ||
        !equals(incoming, new_vap, "dwnlink.minspeed", speed) ||
        !equals(incoming, new_vap, "uplink.1.devname", "eth0") ||
        !equals(incoming, new_vap, "uplink.2.devname", "eth1") ||
        !equals(incoming, new_vap, "uplink.1.minspeed", speed) ||
        !equals(incoming, new_vap, "uplink.2.minspeed", speed)) {
        fputs("UniCube WLAN creation unsupported QoS interface metadata\n", stderr);
        return false;
    }
    static const char *const qos_if_fields[] = {"devname", "devspeed", NULL};
    static const char *const qos_vap_fields[] = {
        "id", "devname", "dwnlink.minspeed", "uplink.1.devname", "uplink.2.devname",
        "uplink.1.minspeed", "uplink.2.minspeed", NULL
    };
    const char *radio_table = added->five_ghz ? "radio.2.virtual" : "radio.1.virtual";
    unsigned virtual_row = qos_device_row(incoming, radio_table, added->name);
    const char *other_radio = added->five_ghz ? "radio.1.virtual" : "radio.2.virtual";
    if (!virtual_row ||
        qos_device_row(incoming, other_radio, added->name))
        return false;
    char new_virtual[32];
    snprintf(new_virtual, sizeof(new_virtual), "%s.%u", radio_table, virtual_row);
    if (!equals(incoming, new_virtual, "status", "enabled") ||
        !equals(incoming, new_virtual, "mode", "master"))
        return false;
    static const char *const virtual_fields[] = {"devname", "status", "mode", NULL};
    char qos_rules[4][128];
    int qos_rule_len[4];
    qos_rule_len[0] = snprintf(qos_rules[0], sizeof(qos_rules[0]),
        "qos.ebt.%u.cmd=PREROUTING --in-interface %s -j mark --mark-or 0x%x000 --mark-target CONTINUE",
        qos_vap * 2 - 1, added->name, qos_vap);
    qos_rule_len[1] = snprintf(qos_rules[1], sizeof(qos_rules[1]),
        "qos.ebt.%u.cmd=POSTROUTING --out-interface %s -j mark --mark-or 0x%x000 --mark-target CONTINUE",
        qos_vap * 2, added->name, qos_vap);
    qos_rule_len[2] = snprintf(qos_rules[2], sizeof(qos_rules[2]),
        "ebtables.%u.cmd=-t nat -A PREROUTING --in-interface %s -d BGA -j DROP",
        qos_vap * 2 - 1, added->name);
    qos_rule_len[3] = snprintf(qos_rules[3], sizeof(qos_rules[3]),
        "ebtables.%u.cmd=-t nat -A POSTROUTING --out-interface %s -d BGA -j DROP",
        qos_vap * 2, added->name);
    if (qos_vap > 15)
        return false;
    unsigned qos_seen[4] = {0};
    for (size_t i = 0; i < sizeof(qos_seen) / sizeof(*qos_seen); i++)
        if (qos_rule_len[i] < 0 || (size_t)qos_rule_len[i] >= sizeof(qos_rules[i]))
            return false;
    char tagged_guard[96];
    snprintf(tagged_guard, sizeof(tagged_guard),
             "-t broute -A BROUTING -i %s -p 802_1Q -j DROP", added->name);
    char *out = filtered;
    char prefix[32];
    size_t prefix_len = (size_t)snprintf(prefix, sizeof(prefix), "bridge.%u.port.", bridge);
    bool bridge_seen = false;
    for (const char *line = input; *line;) {
        size_t n = strcspn(line, "\n"), record = n + (line[n] == '\n');
        bool generated = false;
        for (size_t i = 0; i < sizeof(qos_seen) / sizeof(*qos_seen); i++) {
            if (n == (size_t)qos_rule_len[i] && !memcmp(line, qos_rules[i], n)) {
                qos_seen[i]++;
                generated = true;
            }
        }
        if (generated) {
            line += record;
            continue;
        }
        const char *eq = memchr(line, '=', n);
        if (plan->vid && eq && !strncmp(line, "ebtables.", 9)) {
            const char *index = line + 9;
            size_t digits = strspn(index, "0123456789");
            if (digits && digits <= 3 && eq == index + digits + 4 &&
                !memcmp(index + digits, ".cmd", 4) &&
                (size_t)(line+n-eq-1) == strlen(tagged_guard) &&
                !memcmp(eq+1, tagged_guard, strlen(tagged_guard))) {
                line += record;
                continue;
            }
        }
        if (editable_field(line, n, wlan, wireless) ||
            (plan->enterprise.auth_count &&
             (editable_field(line, n, aaa, (const char *const[]){"auth_cache", "dynamic_vlan", "hs20.status", "wpa3.enhanced_192", NULL}) ||
              (!strncmp(line, radius_auth, strlen(radius_auth))) ||
              (!strncmp(line, radius_acct, strlen(radius_acct))))) ||
            editable_field(line, n, aaa, auth) || matches_creation_default(line, n, wlan, aaa) ||
            editable_field(line, n, new_netconf, netconf_fields) ||
            editable_field(line, n, new_if, qos_if_fields) ||
            editable_field(line, n, new_vap, qos_vap_fields) ||
            editable_field(line, n, new_virtual, virtual_fields)) {
            line += record;
            continue;
        }
        if (acl_row && n > acl_len && !memcmp(line, acl_prefix, acl_len)) {
            const char *field = line + acl_len;
            static const char *const fixed[] = {
                "status=enabled", "acl.status=enabled", "acl.policy=deny"
            };
            bool checked = false;
            for (size_t i = 0; i < sizeof(fixed) / sizeof(*fixed); i++)
                checked |= n - acl_len == strlen(fixed[i]) && !memcmp(field, fixed[i], n - acl_len);
            size_t digits = n - acl_len > 4 && !memcmp(field, "acl.", 4) ?
                            strspn(field + 4, "0123456789") : 0;
            /* The lock parser has checked each numeric entry as a complete
             * lock2ap triplet, including its MAC and uniqueness. */
            checked |= digits && n - acl_len > 4 + digits && field[4 + digits] == '.';
            checked |= n - acl_len == 8 + strlen(added->name) &&
                       !memcmp(field, "devname=", 8) &&
                       !memcmp(field + 8, added->name, strlen(added->name));
            if (checked) {
                line += record;
                continue;
            }
        }
        static const char suffix[] = ".devname";
        if (eq && n > prefix_len && !strncmp(line, prefix, prefix_len)) {
            const char *idx = line + prefix_len;
            size_t digits = strspn(idx, "0123456789");
            if (digits && eq == idx + digits + sizeof(suffix) - 1 &&
                !memcmp(idx + digits, suffix, sizeof(suffix) - 1) &&
                n - (size_t)(eq + 1 - line) == strlen(added->name) &&
                !memcmp(eq + 1, added->name, strlen(added->name))) {
                if (bridge_seen) {
                    return false;
                }
                bridge_seen = true;
                line += record;
                continue;
            }
        }
        /* Report every unhandled field of the new WLAN without its value. */
        if (eq) {
            size_t field_len = (size_t)(eq - line);
            size_t w = strlen(wlan), a = strlen(aaa);
            if (field_len <= 80 &&
                ((field_len > w && line[w] == '.' && !memcmp(line, wlan, w)) ||
                 (field_len > a && line[a] == '.' && !memcmp(line, aaa, a))) &&
                strspn(line, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") == field_len)
                fprintf(stderr, "UniCube WLAN creation unhandled field: %.*s\n",
                        (int)field_len, line);
        }
        memmove(out, line, record);
        out += record;
        line += record;
    }
    *out = 0;
    bool valid = bridge_seen;
    for (size_t i = 0; i < sizeof(qos_seen) / sizeof(*qos_seen); i++)
        valid &= qos_seen[i] == 1;
    plan->five_ghz = added->five_ghz;
    snprintf(plan->section, sizeof(plan->section), "uc_%s_%c", id, plan->five_ghz ? '5' : '2');
    return valid;
}

/* Remove only verified, newly introduced topology records for this VID
 * from the comparison. The apply helper independently attests the live path.
 * Unknown fields and changes to existing topology remain in the comparison. */
static void omit_matching_line(char *config, const char *target)
{
    size_t size = strlen(target);
    for (char *line = config; *line;) {
        size_t n = strcspn(line, "\n");
        if (n == size && !memcmp(line, target, size)) {
            memmove(line, line + n + (line[n] == '\n'), strlen(line + n + (line[n] == '\n')) + 1);
            return;
        }
        line += n + (line[n] == '\n');
    }
}

static bool project_vlan_topology(const char *current, const char *incoming,
                                  char *remaining, unsigned vid)
{
    char bridge[20], uplink[20], second[20], id[12], row[48], line[96];
    snprintf(id, sizeof(id), "%u", vid);
    snprintf(bridge, sizeof(bridge), "br0.%u", vid);
    bool dotted = false;
    for (unsigned i = 2; i <= 32; i++) {
        snprintf(row, sizeof(row), "bridge.%u", i);
        dotted |= equals(incoming, row, "devname", bridge);
    }
    if (!dotted)
        snprintf(bridge, sizeof(bridge), "br%u", vid);
    snprintf(second, sizeof(second), "eth1.%u", vid);
    snprintf(uplink, sizeof(uplink), "eth0.%u", vid);
    for (unsigned i = 1; i <= 32; i++) {
        snprintf(row, sizeof(row), "bridge.%u", i);
        if (equals(incoming, row, "devname", bridge) && !field_count(current, row, "devname")) {
            snprintf(line, sizeof(line), "%s.devname=%s", row, bridge);
            omit_matching_line(remaining, line);
            snprintf(line, sizeof(line), "%s.fd=1", row);
            omit_matching_line(remaining, line);
            snprintf(line, sizeof(line), "%s.stp.status=disabled", row);
            omit_matching_line(remaining, line);
            for (unsigned p = 1; p <= 32; p++) {
                snprintf(line, sizeof(line), "%s.port.%u.devname=%s", row, p, uplink);
                omit_matching_line(remaining, line);
                if (dotted) {
                    snprintf(line, sizeof(line), "%s.port.%u.devname=%s", row, p, second);
                    omit_matching_line(remaining, line);
                }
            }
        }
        /* A new tagged device can reuse an old netconf index. Match the
         * identity across both inventories, not the controller's row number. */
        snprintf(row, sizeof(row), "netconf.%u", i);
        char dev[24];
        if (dotted && get(incoming, row, "devname", dev, sizeof(dev)) &&
            (!strcmp(dev, bridge) || !strcmp(dev, uplink) || !strcmp(dev, second))) {
            bool existed = false;
            for (unsigned j = 1; j <= 32; j++) {
                char prior[24];
                snprintf(prior, sizeof(prior), "netconf.%u", j);
                existed |= equals(current, prior, "devname", dev);
            }
            if (!existed) {
                const char *fields[] = {"status=enabled", "ip=0.0.0.0", "autoip.status=disabled", "up=enabled"};
                snprintf(line, sizeof(line), "%s.devname=%s", row, dev);
                omit_matching_line(remaining, line);
                for (size_t j = 0; j < sizeof(fields)/sizeof(fields[0]); j++) {
                    snprintf(line, sizeof(line), "%s.%s", row, fields[j]);
                    omit_matching_line(remaining, line);
                }
            }
        }
        snprintf(row, sizeof(row), "vlan.%u", i);
        const char *port = dotted && equals(incoming, row, "devname", "eth1") ? "eth1" : "eth0";
        if (!equals(incoming, row, "id", id) || !equals(incoming, row, "devname", port) ||
            field_count(current, row, "id"))
            continue;
        snprintf(line, sizeof(line), "%s.devname=%s", row, port);
        omit_matching_line(remaining, line);
        snprintf(line, sizeof(line), "%s.id=%s", row, id);
        omit_matching_line(remaining, line);
        snprintf(line, sizeof(line), "%s.status=enabled", row);
        omit_matching_line(remaining, line);
    }
    /* Each VLAN contributes one generated rule regardless of BSS count. */
    char rule[80];
    snprintf(rule, sizeof(rule), "-t broute -A BROUTING --vlan-id %u -p 802_1Q -j DROP", vid);
    bool existing_guard = false;
    for (unsigned i = 1; i <= 128; i++) {
        snprintf(row, sizeof(row), "ebtables.%u", i);
        existing_guard |= equals(current, row, "cmd", rule);
    }
    if (!existing_guard) {
        for (unsigned i = 1; i <= 128; i++) {
            snprintf(line, sizeof(line), "ebtables.%u.cmd=%s", i, rule);
            omit_matching_line(remaining, line);
        }
    }
    if (equals(current, "vlan", "status", "disabled") && equals(incoming, "vlan", "status", "enabled")) {
        /* Never enable dormant definitions from an older configuration. */
        for (const char *line = current; *line;) {
            size_t n = strcspn(line, "\n");
            if (!strncmp(line, "vlan.", 5) && strncmp(line, "vlan.status=", 12))
                return false;
            line += n + (line[n] == '\n');
        }
        if (equals(remaining, "vlan", "status", "enabled")) {
            omit_matching_line(remaining, "vlan.status=enabled");
            /* At least one WLAN record has already been removed. */
            size_t n = strlen(remaining);
            if (n && remaining[n - 1] != '\n')
                strcat(remaining, "\n");
            strcat(remaining, "vlan.status=disabled\n");
        }
    }
    return true;
}

static size_t plan_wlan_creation(const char *current, const char *incoming,
                                 struct uc_wlan_create plans[UC_MAX_WLANS],
                                 uc_wlan_rate_check check_rates, bool live_survivor_acls,
                                 struct uc_lock_delta *survivor_delta)
{
    struct uc_wlan_binding old[UC_MAX_WLANS], next[UC_MAX_WLANS];
    size_t a = uc_wlan_bindings(current, old), b = uc_wlan_bindings(incoming, next);
    if (!a || b <= a)
        return 0;
    struct wlan_scope_pair before[UC_MAX_WLANS], after[UC_MAX_WLANS];
    if (!wlan_row_map(current, incoming, old, a, before, after)) {
        fputs("UniCube WLAN creation: existing wireless or AAA row could not be mapped\n", stderr);
        return 0;
    }
    static const char *const rate_fields[] = {"minrate_data", "beacon_rate", "mgmt_rate"};
    bool verified[UC_MAX_WLANS][3] = {{false}};
    for (size_t i = 0; check_rates && i < a; i++) {
        struct uc_wlan_edit rates = {0};
        if (!read_creation_rates(incoming, after[i].wlan, &rates))
            return 0;
        bool added = false;
        for (size_t j = 0; j < 3; j++) {
            verified[i][j] = !field_count(current, before[i].wlan, rate_fields[j]) &&
                             field_count(incoming, after[i].wlan, rate_fields[j]) == 1;
            added |= verified[i][j];
        }
        if (added && !check_rates(old[i].five_ghz, &rates))
            return 0;
    }
    unsigned acl_map[9] = {0}, netconf_map[33] = {0};
    if (!device_row_map(current, incoming, "macacl", 8, acl_map) ||
        !device_row_map(current, incoming, "netconf", 32, netconf_map))
        return 0;
    unsigned qos_if_map[17] = {0}, qos_vap_map[17] = {0};
    if (!device_row_map(current, incoming, "qos.if", 16, qos_if_map) ||
        !device_row_map(current, incoming, "qos.vap", 16, qos_vap_map))
        return 0;
    unsigned virtual24[17] = {0}, virtual5[17] = {0};
    if (!device_row_map(current, incoming, "radio.1.virtual", 16, virtual24) ||
        !device_row_map(current, incoming, "radio.2.virtual", 16, virtual5))
        return 0;
    unsigned bridge_map[33] = {0};
    if (!device_row_map(current, incoming, "bridge.1.port", 32, bridge_map))
        return 0;
    size_t capacity = strlen(incoming) + 1;
    char *remaining = strdup(incoming);
    if (!remaining)
        return 0;
    char *filtered = remaining;
    char *separate = NULL;
    size_t count = 0;
    for (size_t i = 0; i < b; i++) {
        bool known = false;
        for (size_t j = 0; j < a; j++)
            known |= next[i].five_ghz == old[j].five_ghz &&
                     !strcmp(next[i].id, old[j].id) &&
                     !strcmp(next[i].name, old[j].name);
        if (known)
            continue;
        if (!filter_new_wlan(incoming, remaining, remaining, &next[i], &plans[count])) {
            fprintf(stderr, "UniCube WLAN creation: dependency rejected for candidate %zu on %s\n",
                    count + 1, next[i].five_ghz ? "5 GHz" : "2.4 GHz");
            goto rejected;
        }
        for (size_t j = 0; j < count; j++)
            if (!strcmp(plans[j].section, plans[count].section))
                goto rejected;
        count++;
    }
    if (count != b - a)
        goto rejected;

    for (size_t i = 0; i < count; i++) {
        bool seen = false;
        for (size_t j = 0; j < i; j++)
            seen |= plans[i].vid == plans[j].vid;
        if (plans[i].vid && !seen &&
            !project_vlan_topology(current, incoming, remaining, plans[i].vid))
            goto rejected;
    }

    /* Identify which AAA rows remain after dependency filtering, without
     * exposing SSIDs, credentials or client addresses. */
    for (size_t i = 0; i < a; i++)
        if (strcmp(before[i].aaa, after[i].aaa))
            fprintf(stderr, "UniCube WLAN creation maps %s to %s\n",
                    after[i].aaa, before[i].aaa);

    size_t remaining_len = strlen(remaining);
    char *input = remaining + capacity - remaining_len - 1;
    memmove(input, remaining, remaining_len + 1);

    char *out = filtered;
    for (const char *line = input; *line;) {
        size_t n = strcspn(line, "\n"), record = n + (line[n] == '\n');
        bool skip = false;
        for (size_t i = 0; i < a && !skip; i++)
            for (size_t j = 0; j < 3 && !skip; j++) {
                const char *const field[] = {rate_fields[j], NULL};
                skip = verified[i][j] && editable_field(line, n, after[i].wlan, field);
            }
        if (skip) {
            line += record;
            continue;
        }
        const char *replacement = NULL;
        size_t prefix_size = mapped_row(line, n, before, after, a, &replacement);
        char acl_replace[24];
        for (unsigned row = 1; !replacement && row <= 8; row++) {
            char old_prefix[24];
            size_t length = (size_t)snprintf(old_prefix, sizeof(old_prefix), "macacl.%u.", row);
            if (acl_map[row] && n > length && !memcmp(line, old_prefix, length)) {
                snprintf(acl_replace, sizeof(acl_replace), "macacl.%u.", acl_map[row]);
                prefix_size = length;
                replacement = acl_replace;
            }
        }
        char device_replace[24];
        const char *const device_tables[] = {"netconf", "bridge.1.port"};
        const unsigned *const device_maps[] = {netconf_map, bridge_map};
        for (size_t table = 0; !replacement && table < 2; table++) {
            for (unsigned row = 1; row <= 32; row++) {
                if (!device_maps[table][row])
                    continue;
                char prefix[24];
                size_t length = (size_t)snprintf(prefix, sizeof(prefix), "%s.%u.",
                                                 device_tables[table], row);
                if (n <= length || memcmp(line, prefix, length))
                    continue;
                snprintf(device_replace, sizeof(device_replace), "%s.%u.",
                         device_tables[table], device_maps[table][row]);
                prefix_size = length;
                replacement = device_replace;
                break;
            }
        }
        char qos_replace[40];
        const char *const qos_tables[] = {"qos.if", "qos.vap", "radio.1.virtual", "radio.2.virtual"};
        const unsigned *qos_maps[] = {qos_if_map, qos_vap_map, virtual24, virtual5};
        for (size_t table = 0; !replacement && table < 4; table++) {
            for (unsigned row = 1; row <= 16; row++) {
                if (!qos_maps[table][row])
                    continue;
                char prefix[24];
                size_t length = (size_t)snprintf(prefix, sizeof(prefix), "%s.%u.", qos_tables[table], row);
                if (n <= length || memcmp(line, prefix, length))
                    continue;
                if (table == 1 && n - length >= 3 && !memcmp(line + length, "id=", 3)) {
                    char id_field[16];
                    size_t id_size = (size_t)snprintf(id_field, sizeof(id_field), "id=%u", row);
                    if (n - length != id_size || memcmp(line + length, id_field, id_size)) {
                        goto rejected;
                    }
                    snprintf(qos_replace, sizeof(qos_replace), "qos.vap.%u.id=%u",
                             qos_maps[table][row], qos_maps[table][row]);
                    prefix_size = n;
                } else {
                    snprintf(qos_replace, sizeof(qos_replace), "%s.%u.",
                             qos_tables[table], qos_maps[table][row]);
                    prefix_size = length;
                }
                replacement = qos_replace;
                break;
            }
        }
        size_t new_size = replacement ? strlen(replacement) : 0;
        size_t written = (size_t)(out - filtered);
        size_t output_len = new_size + record - prefix_size;
        if (written + output_len >= capacity)
            goto rejected;
        if (filtered == remaining && out + new_size > line + prefix_size) {
            /* Longer canonical indices can exhaust the gap left by
             * removing new records. Preserve the original fallback. */
            separate = malloc(capacity);
            if (!separate)
                goto rejected;
            memcpy(separate, filtered, written);
            filtered = separate;
            out = filtered + written;
        }
        if (replacement) {
            memcpy(out, replacement, new_size);
            out += new_size;
        }
        memmove(out, line + prefix_size, record - prefix_size);
        out += record - prefix_size;
        line += record;
    }
    *out = 0;
    if (separate) {
        free(remaining);
        remaining = NULL;
        filtered = separate;
    }
    if (!(survivor_delta ? uc_lock_creation_delta(current, filtered, survivor_delta) :
          uc_lock_creation_compare(current, filtered, live_survivor_acls)))
        count = 0;
    free(remaining);
    free(separate);
    return count;
rejected:
    free(remaining);
    free(separate);
    return 0;
}

size_t uc_wlan_plan_create_checked(const char *current, const char *incoming,
                                  struct uc_wlan_create plans[UC_MAX_WLANS],
                                  uc_wlan_rate_check check_rates)
{
    return plan_wlan_creation(current, incoming, plans, check_rates, false, NULL);
}

size_t uc_wlan_plan_create(const char *current, const char *incoming,
                           struct uc_wlan_create plans[UC_MAX_WLANS])
{
    return uc_wlan_plan_create_checked(current, incoming, plans, NULL);
}

/* Reverse the creation comparison so that only the disappearing WLANs
 * and their generated dependencies may differ. The apply helper must
 * independently prove ownership of each resulting UCI section. */
static size_t plan_wlan_removal(const char *current, const char *incoming,
                                   struct uc_wlan_remove plans[UC_MAX_WLANS],
                                   bool live_survivor_acls, struct uc_lock_delta *survivor_delta)
{
    struct uc_wlan_create *removed = calloc(UC_MAX_WLANS, sizeof(*removed));
    if (!removed)
        return 0;
    size_t count = plan_wlan_creation(incoming, current, removed, NULL, live_survivor_acls, survivor_delta);
    for (size_t i = 0; i < count; i++) {
        memcpy(plans[i].section, removed[i].section, sizeof(plans[i].section));
        memcpy(plans[i].ssid, removed[i].edit.ssid, sizeof(plans[i].ssid));
        plans[i].five_ghz = removed[i].five_ghz;
    }
    free(removed);
    return count;
}


size_t uc_wlan_plan_remove_checked(const char *current, const char *incoming,
                                   struct uc_wlan_remove plans[UC_MAX_WLANS],
                                   bool live_survivor_acls)
{
    return plan_wlan_removal(current, incoming, plans, live_survivor_acls, NULL);
}

size_t uc_wlan_plan_remove_with_locks(const char *current, const char *incoming,
                                     struct uc_wlan_remove plans[UC_MAX_WLANS],
                                     struct uc_lock_delta *locks)
{
    size_t count = plan_wlan_removal(current, incoming, plans, false, locks);
    /* The structural proof compares the surviving inventory to the original
     * inventory. Reverse the resulting ACL changes to apply the removal. */
    if (count) {
        unsigned added = locks->added;
        locks->added = locks->removed;
        locks->removed = added;
        for (size_t i = 0; i < locks->count; i++)
            locks->changes[i].add = !locks->changes[i].add;
    }
    return count;
}

size_t uc_wlan_plan_remove(const char *current, const char *incoming,
                           struct uc_wlan_remove plans[UC_MAX_WLANS])
{
    return uc_wlan_plan_remove_checked(current, incoming, plans, false);
}
