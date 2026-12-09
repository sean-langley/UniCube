#ifndef UNICUBE_CONFIG_SCOPE_H
#define UNICUBE_CONFIG_SCOPE_H

#include <stdbool.h>
#include <stddef.h>

bool uc_config_scope(const char *baseline, const char *incoming,
                     const char *const keys[], size_t count, char values[][16]);

bool uc_config_scope_refs(const char *baseline, const char *incoming,
                         const char *const keys[], size_t count, char values[][16],
                         bool references);

#endif
