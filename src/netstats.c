// SPDX-License-Identifier: GPL-2.0-or-later
#include "netstats.h"

#include <inttypes.h>
#include <json-c/json.h>
#include <net/if.h>
#include <stdio.h>
#include <string.h>

bool uc_ifname(const char *name)
{
    size_t n = strlen(name);
    return n && n < IF_NAMESIZE && strcmp(name, ".") && strcmp(name, "..") &&
           strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") == n;
}

void uc_netstats(struct json_object *row, const char *name)
{
    if (!uc_ifname(name))
        return;
    static const char *const counters[] = {
        "rx_bytes", "tx_bytes", "rx_packets", "tx_packets",
        "rx_errors", "tx_errors", "rx_dropped", "tx_dropped",
    };
    for (size_t i = 0; i < sizeof(counters) / sizeof(*counters); i++) {
        char path[96];
        snprintf(path, sizeof(path), "/sys/class/net/%s/statistics/%s", name, counters[i]);
        FILE *file = fopen(path, "r");
        if (!file)
            continue;
        uint64_t value;
        if (fscanf(file, "%" SCNu64, &value) == 1)
            json_object_object_add(row, counters[i], json_object_new_uint64(value));
        fclose(file);
    }
}

static void percent(struct json_object *row, const char *key, uint64_t used, uint64_t total)
{
    if (!total || used > total)
        return;
    char value[16];
    snprintf(value, sizeof(value), "%.1f", 100.0 * (double)used / (double)total);
    json_object_object_add(row, key, json_object_new_string(value));
}

void uc_system_stats(struct json_object *root)
{
    static uint64_t prev_total, prev_idle;
    struct json_object *row = json_object_new_object(), *stats, *value;
    if (!row)
        return;
    uint64_t total, idle, user, nice, kernel, iowait, irq, softirq, steal;
    FILE *file = fopen("/proc/stat", "r");
    if (file) {
        if (fscanf(file, "cpu %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64
                         " %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64,
                   &user, &nice, &kernel, &idle, &iowait, &irq, &softirq, &steal) == 8) {
            idle += iowait;
            total = user + nice + kernel + idle + irq + softirq + steal;
            if (prev_total && total > prev_total && idle >= prev_idle &&
                idle - prev_idle <= total - prev_total)
                percent(row, "cpu", total - prev_total - (idle - prev_idle), total - prev_total);
            prev_total = total;
            prev_idle = idle;
        }
        fclose(file);
    }
    if (json_object_object_get_ex(root, "sys_stats", &stats)) {
        struct json_object *available;
        if (json_object_object_get_ex(stats, "mem_total", &value) &&
            json_object_object_get_ex(stats, "mem_available", &available)) {
            total = json_object_get_uint64(value);
            uint64_t free = json_object_get_uint64(available);
            if (free <= total)
                percent(row, "mem", total - free, total);
        }
    }
    if (json_object_object_get_ex(root, "uptime", &value))
        json_object_object_add(row, "uptime", json_object_new_string(json_object_get_string(value)));
    json_object_object_add(root, "system-stats", row);
}
