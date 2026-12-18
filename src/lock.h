#ifndef UNICUBE_LOCK_H
#define UNICUBE_LOCK_H
#include <stdbool.h>
#include <stddef.h>

enum { UC_LOCK_CHANGES = 512 };
struct uc_lock_change { char mac[18]; unsigned row; bool add; };
struct uc_lock_delta {
    struct uc_lock_change changes[UC_LOCK_CHANGES];
    size_t count;
    unsigned added;
    unsigned removed;
    char devices[8][24];
};

/* Row masks use controller ACL indices 1 through 8. */
bool uc_lock_delta(const char *before, const char *after, struct uc_lock_delta *delta);
bool uc_lock_creation_delta(const char *before, const char *after, struct uc_lock_delta *delta);
bool uc_lock_creation_compare(const char *before, const char *after, bool live_acls);
bool uc_lock_creation_equivalent(const char *before, const char *after);
bool uc_lock_same_scope(const char *before, const char *after);
#define UC_WLAN_LOCK_LIMIT 32
bool uc_lock_creation_row(const char *config, const char *device, unsigned *row,
                          char macs[UC_WLAN_LOCK_LIMIT][18], size_t *count);
#endif
