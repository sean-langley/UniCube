#ifndef UNICUBE_HTTP_H
#define UNICUBE_HTTP_H
#include <arpa/inet.h>
#include "wire.h"

/* Returns the HTTP status, or -1 on transport or framing failure. */
int uc_post(const struct sockaddr_in *, struct uc_wire *, size_t request,
            size_t *response, struct in_addr *source);
#endif
