// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef UC_NETSTATS_H
#define UC_NETSTATS_H

#include <stdbool.h>
struct json_object;
bool uc_ifname(const char *name);
void uc_netstats(struct json_object *row, const char *name);
void uc_system_stats(struct json_object *root);

#endif
