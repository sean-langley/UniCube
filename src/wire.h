#ifndef UNICUBE_WIRE_H
#define UNICUBE_WIRE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { UC_HEADER = 40, UC_LIMIT = 65536 };
struct uc_wire {
    unsigned char packet[UC_LIMIT + UC_HEADER + 16];
    unsigned char work[UC_LIMIT + 16];
    unsigned char plain[UC_LIMIT + 1];
};

int uc_encode(struct uc_wire *, const unsigned char mac[6],
              const unsigned char key[16], bool gcm, const char *json,
              size_t *size);
int uc_decode(struct uc_wire *, const unsigned char mac[6],
              const unsigned char key[16], bool require_gcm, size_t size);

#endif
