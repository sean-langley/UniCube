#ifndef UNICUBE_WLAN_H
#define UNICUBE_WLAN_H

#include <stdbool.h>
#include <stddef.h>

#define UC_MAX_WLANS 8
struct uc_wlan_binding {
    char ssid[33], name[24], id[25];
    bool five_ghz;
};
size_t uc_wlan_bindings(const char *config, struct uc_wlan_binding rows[UC_MAX_WLANS]);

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

#endif
