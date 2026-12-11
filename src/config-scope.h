#ifndef UNICUBE_CONFIG_SCOPE_H
#define UNICUBE_CONFIG_SCOPE_H

#include <stdbool.h>
#include <stddef.h>

bool uc_config_scope(const char *baseline, const char *incoming,
                     const char *const keys[], size_t count, char values[][16]);

bool uc_config_scope_refs(const char *baseline, const char *incoming,
                         const char *const keys[], size_t count, char values[][16],
                         bool references);

bool uc_config_scope_creation(const char *baseline, const char *incoming);

/* Remove a validated station-management block (2.4 GHz followed by 5 GHz) in place. */
bool uc_config_radio_rssi(char *config, int dbm[2]);

#endif
