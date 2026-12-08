// SPDX-License-Identifier: GPL-2.0-or-later
#include "http.h"
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

static int64_t millis(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return -1;
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static int ready(int fd, short events, int64_t deadline)
{
    struct pollfd pfd = { .fd = fd, .events = events };
    for (;;) {
        int64_t left = deadline - millis();
        if (left <= 0)
            return -1;
        int result = poll(&pfd, 1, (int)left);
        if (result < 0 && errno == EINTR)
            continue;
        return result > 0 ? 0 : -1;
    }
}

static ssize_t receive(int fd, void *out, size_t length, int64_t deadline)
{
    while (!ready(fd, POLLIN, deadline)) {
        ssize_t n = recv(fd, out, length, 0);
        if (n >= 0 || (errno != EAGAIN && errno != EINTR))
            return n;
    }
    return -1;
}

static int send_all(int fd, const void *data, size_t length, int64_t deadline)
{
    const unsigned char *next = data;
    while (length) {
        if (ready(fd, POLLOUT, deadline))
            return -1;
        ssize_t n = send(fd, next, length, 0);
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            continue;
        if (n <= 0)
            return -1;
        next += n;
        length -= (size_t)n;
    }
    return 0;
}

static int read_reply(int fd, struct uc_wire *wire, size_t *response,
                      int64_t deadline)
{
    char header[4096];
    size_t used = 0;
    char *end = NULL;
    while (!end && used < sizeof(header) - 1) {
        ssize_t n = receive(fd, header + used, sizeof(header) - 1 - used,
                            deadline);
        if (n <= 0)
            return -1;
        used += (size_t)n;
        header[used] = 0;
        end = strstr(header, "\r\n\r\n");
    }
    if (!end)
        return -1;

    int status;
    if (sscanf(header, "HTTP/1.%*1[01] %3d", &status) != 1 ||
        status < 100 || status > 599)
        return -1;
    if (status != 200)
        return status;

    size_t remaining = used - (size_t)(end + 4 - header);
    size_t expected = 0;
    bool have_length = false;
    for (char *line = strstr(header, "\r\n"); line && line < end;) {
        line += 2;
        char *next = strstr(line, "\r\n");
        if (!next)
            return -1;
        if (!strncasecmp(line, "Transfer-Encoding:", 18))
            return -1;
        if (!strncasecmp(line, "Content-Length:", 15)) {
            char *value = line + 15;
            while (*value == ' ' || *value == '\t')
                value++;
            if (have_length || *value < '0' || *value > '9')
                return -1;
            char *tail;
            errno = 0;
            unsigned long length = strtoul(value, &tail, 10);
            while (*tail == ' ' || *tail == '\t')
                tail++;
            if (errno || tail != next || length > sizeof(wire->packet))
                return -1;
            expected = length;
            have_length = true;
        }
        line = next;
    }

    if (have_length && remaining > expected)
        return -1;
    memcpy(wire->packet, end + 4, remaining);
    size_t limit = have_length ? expected : sizeof(wire->packet);
    while (remaining < limit) {
        ssize_t n = receive(fd, wire->packet + remaining, limit - remaining,
                            deadline);
        if (n < 0 || (n == 0 && have_length))
            return -1;
        if (!n)
            break;
        remaining += (size_t)n;
    }
    if (!have_length && remaining == limit) {
        char extra;
        if (receive(fd, &extra, 1, deadline) != 0)
            return -1;
    }
    *response = remaining;
    return status;
}

int uc_post(const struct sockaddr_in *peer, struct uc_wire *wire,
            size_t request, size_t *response, struct in_addr *source)
{
    char address[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET, &peer->sin_addr, address, sizeof(address)))
        return -1;
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;
    int64_t deadline = millis() + 5000;
    int rc = connect(fd, (const struct sockaddr *)peer, sizeof(*peer));
    if (rc && errno == EINPROGRESS) {
        int error = 0;
        socklen_t length = sizeof(error);
        rc = ready(fd, POLLOUT, deadline) ||
             getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) || error;
    }
    int status = -1;
    if (!rc) {
        struct sockaddr_in local;
        socklen_t size = sizeof(local);
        if (!getsockname(fd, (struct sockaddr *)&local, &size))
            *source = local.sin_addr;
        char header[256];
        int length = snprintf(header, sizeof(header),
                              "POST /inform HTTP/1.0\r\nHost: %s:%u\r\n"
                              "Content-Type: application/x-binary\r\n"
                              "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                              address, (unsigned)ntohs(peer->sin_port), request);
        if (length > 0 && (size_t)length < sizeof(header) &&
            !send_all(fd, header, (size_t)length, deadline) &&
            !send_all(fd, wire->packet, request, deadline))
            status = read_reply(fd, wire, response, deadline);
    }
    close(fd);
    return status;
}
