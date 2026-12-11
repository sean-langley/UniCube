#ifndef UNICUBE_LOCK_H
#define UNICUBE_LOCK_H
#include <stdbool.h>
#include <stddef.h>

struct uc_lock_delta {
    char mac[18];
    unsigned added;
    unsigned removed;
    char devices[8][24];
};

/* Row masks use controller ACL indices 1 through 8. */
bool uc_lock_delta(const char *before, const char *after, struct uc_lock_delta *delta);
bool uc_lock_same_scope(const char *before, const char *after);
#define UC_WLAN_LOCK_LIMIT 32
bool uc_lock_creation_row(const char *config, const char *device, unsigned *row,
                          char macs[UC_WLAN_LOCK_LIMIT][18], size_t *count);
#endif
