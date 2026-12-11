#ifndef UNICUBE_SWITCH_H
#define UNICUBE_SWITCH_H

#include <stdbool.h>

enum uc_port2_vlan99 {
    UC_PORT2_VLAN_INVALID = -1,
    UC_PORT2_VLAN_DEFAULT,
    UC_PORT2_VLAN_TAGGED
};
enum uc_port2_vlan99 uc_port2_tagged_vlan_request(const char *config, unsigned *tagged_vid);
enum uc_port2_vlan99 uc_port2_vlan99_request(const char *config);

struct json_object;
bool uc_aircube_ac(void);
void uc_lab_switch(struct json_object *root, const char *mac, const char *ip);

#endif
