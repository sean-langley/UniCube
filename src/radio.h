// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef UC_RADIO_H
#define UC_RADIO_H

#include "wlan.h"

struct json_object;
void uc_radio_stats(struct json_object *root, const char *managed_ssid, const char *devname,
                    const char *id, bool five_ghz,
                    const struct uc_wlan_binding *bindings, size_t count);

#endif
