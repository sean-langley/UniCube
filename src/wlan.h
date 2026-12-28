#ifndef UNICUBE_WLAN_H
#define UNICUBE_WLAN_H

#include <stdbool.h>
#include <stddef.h>
#include "lock.h"

#define UC_MAX_WLANS 8
struct uc_wlan_binding {
    char ssid[33], name[24], id[25];
    bool five_ghz, isolation_requested, isolation_specified;
};
size_t uc_wlan_bindings(const char *config, struct uc_wlan_binding rows[UC_MAX_WLANS]);
/* Remove only validated per-BSS multicast preferences from a comparison copy. */
bool uc_wlan_extract_multicast(char *config, const struct uc_wlan_binding *rows,
                               size_t count, int values[UC_MAX_WLANS]);
bool uc_wlan_steering_requested(const char *config, const struct uc_wlan_binding *binding,
                                bool *enabled);

#define UC_RADIUS_MAX_SERVERS 4
struct uc_radius_server {
    char address[46];
    char secret[65];
    unsigned port;
};
bool uc_wlan_radius_servers(const char *config, const char *aaa, bool accounting,
                            struct uc_radius_server servers[UC_RADIUS_MAX_SERVERS],
                            size_t *count);

struct uc_wlan_enterprise {
    struct uc_radius_server auth[UC_RADIUS_MAX_SERVERS];
    struct uc_radius_server accounting[UC_RADIUS_MAX_SERVERS];
    size_t auth_count, accounting_count;
    unsigned pmf;
    bool okc;
    const char *mode;
};
bool uc_wlan_enterprise_security(const char *config, const char *aaa,
                            struct uc_wlan_enterprise *security);

bool uc_lab_ssid(const char *ssid);
bool uc_wlan_key(const char *config, const char *ssid, const char *radio, char key[65]);
bool uc_wlan_option_scope(const char *baseline, const char *config, const char *ssid,
                          const char *const extra[], size_t count, char raw[][16],
                          char values[5][16]);
bool uc_wlan_pilot_edit(const char *baseline, char *incoming, const char *original,
                       char requested[33], char values[5][16]);
bool uc_wlan_test_options(const char *baseline, const char *config, const char *ssid,
                          char values[5][16]);
bool uc_wlan_identity(const char *config, const char *ssid, const char *radio,
                      char name[24], char id[25]);
bool uc_wlan_scope(const char *config);
bool uc_wlan_rename(const char *before, const char *after, const char *name,
                    char old[33], char key[65]);
bool uc_wlan_preview(const char *config, const char *ssid, const char *radio);

struct uc_wlan_edit {
    char ssid[33], mode[16];
    int pmf;
    bool rrm, bss_transition, hidden, uapsd;
    unsigned dtim, eapol, group_rekey;
    unsigned data_rate, beacon_rate, management_rate;
    bool cck_rates, cck_disabled, pureg;
};
struct uc_wlan_change {
    struct uc_wlan_edit old, next;
    char id[25], radius_row[24];
    bool five_ghz, isolation_changed, isolation_requested;
    bool steering_changed, steering_requested;
    bool beacon_rate_changed;
};
size_t uc_wlan_plan_edits(const char *current, const char *incoming,
                          struct uc_wlan_change changes[UC_MAX_WLANS]);

struct uc_radio_rate_plan {
    unsigned minimum, basic;
    bool legacy;
};
bool uc_wlan_uniform_legacy_defaults(const char *config);
bool uc_wlan_shared_rates(const char *config, bool five_ghz,
                          struct uc_radio_rate_plan *plan);

bool uc_wlan_create_identity(const char *config, const char *ssid,
                             const char *band, struct uc_wlan_edit *edit,
                             char id[25], char key[65]);

struct uc_wlan_create {
    unsigned vid; /* Zero selects the native LAN. */
    struct uc_wlan_edit edit;
    char section[32], key[65], isolation_id[25];
    struct uc_wlan_enterprise enterprise;
    char deny[UC_WLAN_LOCK_LIMIT][18];
    size_t deny_count;
    bool steering;
    bool five_ghz;
};
typedef bool (*uc_wlan_rate_check)(bool five_ghz, const struct uc_wlan_edit *rates);
size_t uc_wlan_plan_create_checked(const char *current, const char *incoming,
                                  struct uc_wlan_create plans[UC_MAX_WLANS],
                                  uc_wlan_rate_check check_rates);
size_t uc_wlan_plan_create(const char *current, const char *incoming,
                         struct uc_wlan_create plans[UC_MAX_WLANS]);

struct uc_wlan_remove {
    char section[32], ssid[33];
    bool five_ghz;
};
/* Set live_survivor_acls only after verifying every incoming BSS deny list. */
size_t uc_wlan_plan_remove_checked(const char *current, const char *incoming,
                                   struct uc_wlan_remove plans[UC_MAX_WLANS],
                                   bool live_survivor_acls);
size_t uc_wlan_plan_remove_with_locks(const char *current, const char *incoming,
                                     struct uc_wlan_remove plans[UC_MAX_WLANS],
                                     struct uc_lock_delta *locks);
size_t uc_wlan_plan_remove(const char *current, const char *incoming,
                           struct uc_wlan_remove plans[UC_MAX_WLANS]);

bool uc_wlan_reconcile_options(char *baseline, size_t capacity, const char *incoming,
                               const char *ssid, const char *band, bool hidden,
                               unsigned pmf, const char *dtim, bool uapsd);

#endif
