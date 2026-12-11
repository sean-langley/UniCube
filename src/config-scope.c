// SPDX-License-Identifier: GPL-2.0-or-later
#include "config-scope.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct record {
    const char *start;
    size_t length;
    const char *ref;
};

static const char *generated_mark(const struct record *row)
{
    static const char prefix[] = "qos.ebt.";
    if (row->length <= sizeof(prefix) || memcmp(row->start, prefix, sizeof(prefix) - 1))
        return NULL;
    const char *index = row->start + sizeof(prefix) - 1;
    unsigned n = 0;
    while (index < row->ref && n <= 30)
        n = n * 10 + (unsigned)(*index++ - '0');
    if (index != row->ref || !n || n > 30)
        return NULL;

    static const char in[] = ".cmd=PREROUTING --in-interface ";
    static const char out[] = ".cmd=POSTROUTING --out-interface ";
    const char *head = n % 2 ? in : out;
    size_t head_len = strlen(head);
    const char *end = row->start + row->length;
    if ((size_t)(end - row->ref) <= head_len || memcmp(row->ref, head, head_len))
        return NULL;
    const char *iface = row->ref + head_len;
    const char *mark = memchr(iface, ' ', (size_t)(end - iface));
    static const char action[] = " -j mark --mark-or 0x";
    static const char tail[] = "000 --mark-target CONTINUE";
    if (!mark || mark == iface || (size_t)(end - mark) != sizeof(action) + sizeof(tail) - 1 ||
        memcmp(mark, action, sizeof(action) - 1))
        return NULL;
    mark += sizeof(action) - 1;
    return *mark == "0123456789abcdef"[(n + 1) / 2] &&
           !memcmp(mark + 1, tail, sizeof(tail) - 1) ? mark : NULL;
}

static int compare(const void *a, const void *b)
{
    const struct record *x = a, *y = b;
    if (x->ref || y->ref) {
        if (!x->ref || !y->ref)
            return x->ref ? 1 : -1;
        /* Lock entries are ordered by membership within each ACL row. */
        bool xa = !memcmp(x->start, "macacl.", 7) && x->ref[-1] != '.' &&
                  !strncmp(x->ref, ".mac=", 5);
        bool ya = !memcmp(y->start, "macacl.", 7) && y->ref[-1] != '.' &&
                  !strncmp(y->ref, ".mac=", 5);
        if (xa || ya) {
            if (xa != ya)
                return xa ? 1 : -1;
            size_t xl = strcspn(x->start + 7, "."), yl = strcspn(y->start + 7, ".");
            if (xl != yl)
                return xl > yl ? 1 : -1;
            int row = memcmp(x->start + 7, y->start + 7, xl);
            if (row)
                return row;
            return memcmp(x->ref + 5, y->ref + 5, 17);
        }
        size_t xp = strcspn(x->start, "0123456789"), yp = strcspn(y->start, "0123456789");
        if (xp != yp)
            return xp > yp ? 1 : -1;
        int order = memcmp(x->start, y->start, xp);
        if (order)
            return order;
        size_t xl = x->length - (size_t)(x->ref - x->start);
        size_t yl = y->length - (size_t)(y->ref - y->start);
        const char *xm = generated_mark(x), *ym = generated_mark(y);
        if (!!xm != !!ym)
            return xm ? 1 : -1;
        if (xm && ym) {
            size_t prefix = (size_t)(xm - x->ref), other = (size_t)(ym - y->ref);
            if (prefix != other)
                return prefix > other ? 1 : -1;
            return memcmp(x->ref, y->ref, prefix);
        }
        order = memcmp(x->ref, y->ref, xl < yl ? xl : yl);
        return order ? order : (xl > yl) - (xl < yl);
    }
    size_t common = x->length < y->length ? x->length : y->length;
    int result = memcmp(x->start, y->start, common);
    return result ? result : (x->length > y->length) - (x->length < y->length);
}

/* UniFi renumbers these generated interface-reference lists when WLAN
 * order changes. Their values and multiplicities are still compared. */
static const char *reference(const char *line, size_t len, bool acl_order)
{
    static const char acl[] = "macacl.";
    if (acl_order && len > sizeof(acl) && !memcmp(line, acl, sizeof(acl) - 1)) {
        const char *row = line + sizeof(acl) - 1;
        size_t digits = strspn(row, "0123456789");
        if (digits && len > (size_t)(row - line) + digits + 5 &&
            !memcmp(row + digits, ".acl.", 5)) {
            const char *entry = row + digits + 5;
            size_t index = strspn(entry, "0123456789");
            const char *field = entry + index;
            if (index && len == (size_t)(field - line) + 22 &&
                !memcmp(field, ".mac=", 5))
                return field;
        }
    }
    static const struct { const char *table, *suffix; } lists[] = {
        {"qos.if.", ".devname="}, {"qos.vap.", ".devname="},
        {"macacl.", ".devname="}, {"ebtables.", ".cmd="},
        {"qos.ebt.", ".cmd="},
    };
    for (size_t i = 0; i < sizeof(lists) / sizeof(*lists); i++) {
        size_t table = strlen(lists[i].table), suffix = strlen(lists[i].suffix);
        if (len <= table || memcmp(line, lists[i].table, table))
            continue;
        const char *index = line + table;
        size_t digits = strspn(index, "0123456789");
        if (digits && table + digits + suffix < len &&
            !memcmp(index + digits, lists[i].suffix, suffix))
            return index + digits;
    }
    return NULL;
}

static bool collect(const char *config, const char *const keys[], size_t count,
                    char values[][16], bool references, bool acl_order, struct record **rows, size_t *used)
{
    size_t capacity = 0;
    for (const char *p = config; *p; p++)
        capacity += *p == '\n';
    if (capacity >= 4096)
        return false;
    *rows = malloc((capacity + 1) * sizeof(**rows));
    if (!*rows)
        return false;
    unsigned seen = 0;
    while (*config) {
        size_t len = strcspn(config, "\n");
        size_t i = 0;
        for (; i < count; i++) {
            size_t k = strlen(keys[i]);
            if (len < k || memcmp(config, keys[i], k))
                continue;
            if ((seen & (1u << i)) || len == k || (values && len - k >= sizeof(values[0])))
                return false;
            seen |= 1u << i;
            if (values) {
                memcpy(values[i], config + k, len - k);
                values[i][len - k] = '\0';
            }
            break;
        }
        if (i == count && len)
            (*rows)[(*used)++] = (struct record){config, len, references ? reference(config, len, acl_order) : NULL};
        config += len + (config[len] == '\n');
    }
    return seen == (1u << count) - 1;
}

static void report_field(const char *side, const struct record *row)
{
    const char *end = memchr(row->start, '=', row->length);
    if (!end)
        return;
    size_t n = (size_t)(end - row->start);
    if (n && n <= 80 &&
        strspn(row->start, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") == n)
        fprintf(stderr, "UniCube WLAN creation %s field: %.*s\n", side, (int)n, row->start);
}

bool uc_config_scope_creation(const char *baseline, const char *incoming)
{
    struct record *a = NULL, *b = NULL;
    size_t na = 0, nb = 0;
    bool ok = collect(baseline, NULL, 0, NULL, true, true, &a, &na) &&
              collect(incoming, NULL, 0, NULL, true, true, &b, &nb);
    if (ok) {
        qsort(a, na, sizeof(*a), compare);
        qsort(b, nb, sizeof(*b), compare);
        size_t i = 0;
        while (i < na && i < nb && !compare(&a[i], &b[i]))
            i++;
        ok = i == na && i == nb;
        for (size_t j = i, reported = 0; reported < 12 && (i < na || j < nb);) {
            int order = i == na ? 1 : j == nb ? -1 : compare(&a[i], &b[j]);
            if (!order) {
                i++;
                j++;
                continue;
            }
            if (order < 0)
                report_field("expected", &a[i++]);
            else
                report_field("received", &b[j++]);
            reported++;
        }
    }
    free(a);
    free(b);
    return ok;
}

bool uc_config_scope_refs(const char *baseline, const char *incoming,
                     const char *const keys[], size_t count, char values[][16], bool references)
{
    if (count > 16)
        return false;
    struct record *a = NULL, *b = NULL;
    size_t na = 0, nb = 0;
    bool ok = collect(baseline, keys, count, NULL, references, false, &a, &na) &&
              collect(incoming, keys, count, values, references, false, &b, &nb) && na == nb;
    if (ok) {
        qsort(a, na, sizeof(*a), compare);
        qsort(b, nb, sizeof(*b), compare);
        for (size_t i = 0; i < na && ok; i++)
            ok = compare(&a[i], &b[i]) == 0;
    }
    free(a);
    free(b);
    return ok;
}

bool uc_config_scope(const char *baseline, const char *incoming,
                     const char *const keys[], size_t count, char values[][16])
{
    return uc_config_scope_refs(baseline, incoming, keys, count, values, false);
}

bool uc_config_radio_rssi(char *config, int dbm[2])
{
    static const char *const fields[] = {
        "status=true", "radio=", "loadbalance.status=false",
        "minrssi.status=true", "minrssi.rssi=",
    };
    unsigned global = 0, seen[2] = {0, 0};
    int threshold[2] = {0, 0};
    bool disabled = false;
    for (const char *line = config; *line;) {
        size_t n = strcspn(line, "\n");
        if (n >= 7 && !memcmp(line, "stamgr.", 7)) {
            const char *field = line + 7;
            size_t len = n - 7;
            if ((len == 14 && !memcmp(field, "status=enabled", len)) ||
                (len == 15 && !memcmp(field, "status=disabled", len))) {
                if (global & 1)
                    return false;
                global |= 1;
                disabled = len == 15;
            } else if (len == 10 && !memcmp(field, "interval=1", len)) {
                if (global & 2)
                    return false;
                global |= 2;
            } else {
                if (len < 3 || (field[0] != '1' && field[0] != '2') || field[1] != '.')
                    return false;
                unsigned radio = (unsigned)(field[0] - '1');
                field += 2;
                len -= 2;
                unsigned i = 0;
                for (; i < sizeof(fields) / sizeof(fields[0]); i++) {
                    size_t k = strlen(fields[i]);
                    if (len >= k && !memcmp(field, fields[i], k))
                        break;
                }
                if (i == sizeof(fields) / sizeof(fields[0]) || (seen[radio] & (1u << i)))
                    return false;
                size_t k = strlen(fields[i]);
                if (i == 1) {
                    if (len != k + 2 || memcmp(field + k, radio ? "na" : "ng", 2))
                        return false;
                } else if (i == 4) {
                    if (len <= k || len > k + 2 || strspn(field + k, "0123456789") != len - k)
                        return false;
                    int encoded = atoi(field + k);
                    if (encoded < 1 || encoded > 65)
                        return false;
                    threshold[radio] = encoded - 95;
                } else if (len != k) {
                    return false;
                }
                seen[radio] |= 1u << i;
            }
        }
        line += n + (line[n] == '\n');
    }
    if (disabled ? global != 1 || seen[0] || seen[1] :
        global != 3 || (!seen[0] && !seen[1]) ||
        (seen[0] && seen[0] != 31) || (seen[1] && seen[1] != 31))
        return false;
    char *out = config;
    for (char *line = config; *line;) {
        size_t n = strcspn(line, "\n");
        size_t length = n + (line[n] == '\n');
        if (n < 7 || memcmp(line, "stamgr.", 7)) {
            memmove(out, line, length);
            out += length;
        }
        line += length;
    }
    *out = '\0';
    dbm[0] = threshold[0];
    dbm[1] = threshold[1];
    return true;
}
