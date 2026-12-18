// SPDX-License-Identifier: GPL-2.0-or-later
#include "lock.h"
#include "config-scope.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_ENTRIES = 512 };
struct entry {
    unsigned row, index, fields;
    char mac[18];
};

static bool valid_mac(const char *mac, size_t len)
{
    const char hex[] = "0123456789abcdef";
    if (len != 17 || !memcmp(mac, "00:00:00:00:00:00", 17))
        return false;
    for (size_t i = 0; i < len; i++) {
        if (i % 3 == 2 ? mac[i] != ':' : !strchr(hex, mac[i]))
            return false;
    }
    return strchr("02468ace", mac[1]) != NULL;
}

/* Return the next non-entry line while collecting strictly scoped ACL rows. */
static bool next_line(const char **cursor, struct entry *entries, size_t *count,
                      const char **line, size_t *length)
{
    while (**cursor) {
        *line = *cursor;
        *length = strcspn(*line, "\n");
        *cursor += *length + ((*line)[*length] != 0);
        unsigned row, index;
        int offset = 0;
        /* Bound sscanf to this line and cap numeric conversions. */
        char prefix[40];
        size_t bytes = *length < sizeof(prefix) - 1 ? *length : sizeof(prefix) - 1;
        memcpy(prefix, *line, bytes);
        prefix[bytes] = 0;
        if (sscanf(prefix, "macacl.%3u.acl.%5u.%n", &row, &index, &offset) != 2 || !offset)
            return true;
        char canonical[32];
        int written = snprintf(canonical, sizeof(canonical), "macacl.%u.acl.%u.", row, index);
        if (row < 1 || row > 8 || !index || written != offset ||
            memcmp(*line, canonical, (size_t)offset))
            return false;
        const char *field = *line + offset;
        size_t len = *length - (size_t)offset;
        unsigned bit;
        if (len == 14 && !memcmp(field, "status=enabled", len))
            bit = 1;
        else if (len == 12 && !memcmp(field, "type=lock2ap", len))
            bit = 2;
        else if (len == 21 && !memcmp(field, "mac=", 4) && valid_mac(field + 4, 17))
            bit = 4;
        else
            return false;
        size_t i = 0;
        while (i < *count && (entries[i].row != row || entries[i].index != index))
            i++;
        if (i == *count) {
            if (i == MAX_ENTRIES)
                return false;
            entries[i].row = row;
            entries[i].index = index;
            ++*count;
        }
        if (entries[i].fields & bit)
            return false;
        entries[i].fields |= bit;
        if (bit == 4)
            memcpy(entries[i].mac, field + 4, 17);
    }
    *line = *cursor;
    *length = 0;
    return true;
}

static int compare_entry(const void *left, const void *right)
{
    const struct entry *a = left, *b = right;
    if (a->row != b->row)
        return a->row < b->row ? -1 : 1;
    return strcmp(a->mac, b->mac);
}

static bool canonicalize(struct entry *entries, size_t count)
{
    qsort(entries, count, sizeof(*entries), compare_entry);
    for (size_t i = 0; i < count; i++)
        if (entries[i].fields != 7 || (i && !compare_entry(&entries[i - 1], &entries[i])))
            return false;
    return true;
}

static bool deny_row(const char *config, unsigned row, char device[24])
{
    static const char *const suffixes[] = {"status=enabled", "acl.status=enabled",
                                          "acl.policy=deny"};
    unsigned seen = 0;
    char prefix[16];
    int size = snprintf(prefix, sizeof(prefix), "macacl.%u.", row);
    while (*config) {
        size_t len = strcspn(config, "\n");
        if (len > (size_t)size && !memcmp(config, prefix, (size_t)size)) {
            const char *field = config + size;
            size_t field_len = len - (size_t)size;
            if (field_len >= 8 && !memcmp(field, "devname=", 8)) {
                size_t name_len = field_len - 8;
                const char *name = field + 8;
                if (*device || name_len < 4 || name_len >= 24 ||
                    memcmp(name, "ath", 3) ||
                    strspn(name + 3, "0123456789") != name_len - 3)
                    return false;
                memcpy(device, name, name_len);
                device[name_len] = 0;
            }
            for (size_t i = 0; i < sizeof(suffixes) / sizeof(*suffixes); i++) {
                size_t key = (size_t)(strchr(suffixes[i], '=') - suffixes[i]) + 1;
                if (len < (size_t)size + key || memcmp(field, suffixes[i], key))
                    continue;
                unsigned bit = 1u << i;
                if (seen & bit || len != (size_t)size + strlen(suffixes[i]) ||
                    memcmp(field, suffixes[i], len - (size_t)size))
                    return false;
                seen |= bit;
            }
        }
        config += len + (config[len] != 0);
    }
    return seen == 7 && *device;
}

static bool compare_config(const char *before, const char *after, struct uc_lock_delta *delta, bool creation)
{
    const char *approved = before;
    struct entry *entries = calloc(2 * MAX_ENTRIES, sizeof(*entries));
    if (!entries)
        return false;
    struct entry *old = entries, *new = entries + MAX_ENTRIES;
    size_t nold = 0, nnew = 0;
    bool ok = false;
    if (delta)
        *delta = (struct uc_lock_delta){0};
    char *scope[2] = {malloc(strlen(before) + 2), malloc(strlen(after) + 2)};
    const char *cursor[2] = {before, after};
    struct entry *table[2] = {old, new};
    size_t *total[2] = {&nold, &nnew};
    if (!scope[0] || !scope[1])
        goto done;
    for (unsigned side = 0; side < 2; side++) {
        char *out = scope[side];
        const char *line;
        size_t length;
        do {
            if (!next_line(&cursor[side], table[side], total[side], &line, &length))
                goto done;
            if (length) {
                memcpy(out, line, length);
                out += length;
                *out++ = '\n';
            }
        } while (*line);
        *out = 0;
    }
    if (!(creation ? uc_config_scope_creation(scope[0], scope[1]) :
                     uc_config_scope(scope[0], scope[1], NULL, 0, NULL)))
        goto done;
    if (!canonicalize(old, nold) || !canonicalize(new, nnew))
        goto done;
    for (size_t i = 0, j = 0; i < nold || j < nnew;) {
        int cmp = i == nold ? 1 : j == nnew ? -1 : compare_entry(&old[i], &new[j]);
        if (!cmp) {
            i++;
            j++;
            continue;
        }
        const struct entry *entry = cmp < 0 ? &old[i++] : &new[j++];
        if (delta) {
            if (delta->count == UC_LOCK_CHANGES)
                goto done;
            struct uc_lock_change *change = &delta->changes[delta->count++];
            memcpy(change->mac, entry->mac, sizeof(change->mac));
            change->row = entry->row;
            change->add = cmp > 0;
            unsigned *mask = cmp < 0 ? &delta->removed : &delta->added;
            *mask |= 1u << (entry->row - 1);
        }
    }
    if (!delta) { ok = true; goto done; }
    for (unsigned row = 1; row <= 8; row++)
        if (((delta->added | delta->removed) & (1u << (row - 1))) &&
            !deny_row(approved, row, delta->devices[row - 1]))
            goto done;
    for (size_t i = 0; i < 8; i++)
        for (size_t j = i + 1; j < 8; j++)
            if (delta->devices[i][0] && !strcmp(delta->devices[i], delta->devices[j]))
                goto done;
    ok = true;
done:
    free(scope[0]);
    free(scope[1]);
    free(entries);
    return ok;
}


bool uc_lock_delta(const char *before, const char *after, struct uc_lock_delta *delta)
{
    return compare_config(before, after, delta, false);
}

bool uc_lock_same_scope(const char *before, const char *after)
{
    return compare_config(before, after, NULL, false);
}

bool uc_lock_creation_row(const char *config, const char *device, unsigned *row,
                          char macs[UC_WLAN_LOCK_LIMIT][18], size_t *count)
{
    *row = 0;
    *count = 0;
    for (unsigned i = 1; i <= 8; i++) {
        char name[24] = {0};
        if (deny_row(config, i, name) && !strcmp(name, device)) {
            if (*row)
                return false;
            *row = i;
        }
    }
    if (!*row)
        return true;

    struct entry *entries = calloc(MAX_ENTRIES, sizeof(*entries));
    if (!entries)
        return false;
    size_t total = 0;
    const char *cursor = config, *line;
    size_t length;
    bool ok;
    do {
        ok = next_line(&cursor, entries, &total, &line, &length);
    } while (ok && *line);
    if (ok)
        ok = canonicalize(entries, total);
    for (size_t i = 0; ok && i < total; i++) {
        if (entries[i].row != *row)
            continue;
        if (*count == UC_WLAN_LOCK_LIMIT) {
            ok = false;
            break;
        }
        memcpy(macs[(*count)++], entries[i].mac, sizeof(entries[i].mac));
    }
    free(entries);
    return ok;
}

bool uc_lock_creation_delta(const char *before, const char *after, struct uc_lock_delta *delta)
{
    return compare_config(before, after, delta, true);
}

bool uc_lock_creation_compare(const char *before, const char *after, bool live_acls)
{
    struct uc_lock_delta delta;
    return compare_config(before, after, &delta, true) && (live_acls || !delta.count);
}

bool uc_lock_creation_equivalent(const char *before, const char *after)
{
    return uc_lock_creation_compare(before, after, false);
}
