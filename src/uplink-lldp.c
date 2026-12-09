// SPDX-License-Identifier: GPL-2.0-or-later
#include "uplink-lldp.h"

#ifdef __linux__
#include <arpa/inet.h>
#include <json-c/json.h>
#include <linux/if_packet.h>
#include <net/if.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define LLDP_ETHERTYPE 0x88cc

struct neighbor {
    char source[18], chassis[18], port[128], system[128], description[128];
    unsigned ttl;
};
static struct neighbor peer;
static time_t expires;
static int listener = -1;

static void format_mac(char out[18], const unsigned char *mac)
{
    snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static bool printable(char out[128], const unsigned char *data, size_t length)
{
    if (!length || length >= 128)
        return false;
    for (size_t i = 0; i < length; i++)
        if (data[i] < 32 || data[i] > 126)
            return false;
    memcpy(out, data, length);
    out[length] = 0;
    return true;
}

static bool decode(struct neighbor *result, const unsigned char *frame, size_t size)
{
    static const unsigned char destination[] = {1, 0x80, 0xc2, 0, 0, 0x0e};
    static const unsigned char zero_mac[6];
    if (size < 14 || memcmp(frame, destination, 6) || (frame[6] & 1) ||
        !memcmp(frame + 6, zero_mac, 6) || frame[12] != 0x88 || frame[13] != 0xcc)
        return false;
    format_mac(result->source, frame + 6);
    unsigned required = 1;
    for (size_t offset = 14; size - offset >= 2;) {
        unsigned header = (unsigned)frame[offset] << 8 | frame[offset + 1];
        unsigned type = header >> 9, length = header & 511;
        offset += 2;
        if (length > size - offset)
            return false;
        const unsigned char *data = frame + offset;
        offset += length;
        if (!type)
            return !length && required == 4;
        if (required <= 3 && type != required)
            return false;
        switch (type) {
        case 1:
            if (required != 1 || length != 7 || data[0] != 4 ||
                (data[1] & 1) || !memcmp(data + 1, zero_mac, 6))
                return false;
            format_mac(result->chassis, data + 1);
            required++;
            break;
        case 2:
            if (required != 2 || length < 2)
                return false;
            if (data[0] == 3 && length == 7)
                format_mac(result->port, data + 1);
            else if (!printable(result->port, data + 1, length - 1))
                return false;
            required++;
            break;
        case 3:
            if (required != 3 || length != 2)
                return false;
            result->ttl = (unsigned)data[0] << 8 | data[1];
            required++;
            break;
        case 4:
            printable(result->description, data, length);
            break;
        case 5:
            printable(result->system, data, length);
            break;
        }
    }
    return false;
}

static int open_listener(void)
{
    struct sockaddr_ll address = {
        .sll_family = AF_PACKET, .sll_protocol = htons(LLDP_ETHERTYPE),
        .sll_ifindex = (int)if_nametoindex("eth0"),
    };
    if (!address.sll_ifindex)
        return -1;
    int fd = socket(AF_PACKET, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC,
                    htons(LLDP_ETHERTYPE));
    if (fd >= 0 && bind(fd, (struct sockaddr *)&address, sizeof(address))) {
        close(fd);
        return -1;
    }
    return fd;
}

const char *uc_uplink_lldp_poll(bool link_up)
{
    struct timespec now;
    if (!link_up) {
        expires = 0;
        if (listener >= 0)
            close(listener);
        listener = -1;
        return NULL;
    }
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return NULL;
    if (listener < 0)
        listener = open_listener();
    if (listener < 0)
        return NULL;
    for (unsigned i = 0; i < 16; i++) {
        unsigned char frame[1536];
        struct sockaddr_ll sender;
        socklen_t sender_size = sizeof(sender);
        ssize_t size = recvfrom(listener, frame, sizeof(frame), MSG_TRUNC,
                                (struct sockaddr *)&sender, &sender_size);
        if (size < 0)
            break;
        struct neighbor candidate = {0};
        if ((size_t)size > sizeof(frame) || sender.sll_pkttype == PACKET_OUTGOING ||
            !decode(&candidate, frame, (size_t)size))
            continue;
        if (candidate.ttl) {
            peer = candidate;
            expires = now.tv_sec + candidate.ttl;
        } else if (!strcmp(peer.source, candidate.source) &&
                   !strcmp(peer.chassis, candidate.chassis) &&
                   !strcmp(peer.port, candidate.port)) {
            expires = 0;
        }
    }
    return now.tv_sec < expires ? peer.source : NULL;
}

void uc_uplink_lldp_report(struct json_object *root, int port, const char *interface)
{
    struct json_object *table = json_object_new_array();
    struct json_object *row = json_object_new_object();
    if (!table || !row) {
        json_object_put(table);
        json_object_put(row);
        return;
    }
    json_object_object_add(row, "local_port_idx", json_object_new_int(port));
    json_object_object_add(row, "local_port_name", json_object_new_string(interface));
    json_object_object_add(row, "is_wired", json_object_new_boolean(true));
    json_object_object_add(row, "chassis_id", json_object_new_string(peer.chassis));
    json_object_object_add(row, "port_id", json_object_new_string(peer.port));
    if (peer.system[0])
        json_object_object_add(row, "chassis_descr", json_object_new_string(peer.system));
    if (peer.description[0])
        json_object_object_add(row, "port_descr", json_object_new_string(peer.description));
    json_object_array_add(table, row);
    json_object_object_add(root, "lldp_table", table);
}
#else
const char *uc_uplink_lldp_poll(bool link_up)
{
    (void)link_up;
    return 0;
}

void uc_uplink_lldp_report(struct json_object *root, int port, const char *interface)
{
    (void)root;
    (void)port;
    (void)interface;
}
#endif
