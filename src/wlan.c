// SPDX-License-Identifier: GPL-2.0-or-later
#include "wlan.h"
#include "config-scope.h"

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
