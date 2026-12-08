#ifndef UNICUBE_SWITCH_H
#define UNICUBE_SWITCH_H

#include <stdbool.h>

struct json_object;
bool uc_aircube_ac(void);
void uc_lab_switch(struct json_object *root, const char *mac, const char *ip);

#endif
