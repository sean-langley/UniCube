// SPDX-License-Identifier: GPL-2.0-or-later
#include "config-scope.h"

#include <stdlib.h>
#include <string.h>

struct record {
    const char *start;
    size_t length;
};

static int compare(const void *a, const void *b)
{
    const struct record *x = a, *y = b;
    size_t common = x->length < y->length ? x->length : y->length;
    int result = memcmp(x->start, y->start, common);
    return result ? result : (x->length > y->length) - (x->length < y->length);
}

static bool collect(const char *config, const char *const keys[], size_t count,
                    char values[][16], struct record **rows, size_t *used)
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
            (*rows)[(*used)++] = (struct record){config, len};
        config += len + (config[len] == '\n');
    }
    return seen == (1u << count) - 1;
}

bool uc_config_scope(const char *baseline, const char *incoming,
                     const char *const keys[], size_t count, char values[][16])
{
    if (count > 16)
        return false;
    struct record *a = NULL, *b = NULL;
    size_t na = 0, nb = 0;
    bool ok = collect(baseline, keys, count, NULL, &a, &na) &&
              collect(incoming, keys, count, values, &b, &nb) && na == nb;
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
