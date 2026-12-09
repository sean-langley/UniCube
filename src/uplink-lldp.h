// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef UNICUBE_UPLINK_LLDP_H
#define UNICUBE_UPLINK_LLDP_H

#include <stdbool.h>

struct json_object;
const char *uc_uplink_lldp_poll(bool link_up);
void uc_uplink_lldp_report(struct json_object *root, int port, const char *interface);

#endif
