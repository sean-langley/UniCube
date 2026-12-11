// SPDX-License-Identifier: GPL-2.0-or-later
#include "switch.h"
#include "uplink-lldp.h"
#include "netstats.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <ifaddrs.h>
#include <json-c/json.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

struct switch_port {
    const char *command, *name, *interface;
    unsigned hardware_port, speed;
    bool up, full_duplex, uplink;
    struct json_object *learned;
};

bool uc_aircube_ac(void)
{
    FILE *input = fopen("/tmp/sysinfo/board_name", "r");
    if (!input)
        return false;
    char board[64];
    bool match = fgets(board, sizeof(board), input) &&
                 !strcmp(board, "ubnt,aircube-ac\n");
    fclose(input);
    return match;
}

/* Parse explicit LAN profiles while preserving native management VLAN 1. */
enum uc_port2_vlan99 uc_port_profiles_request(const char *config, struct uc_port_profiles *profiles)
{
    enum { SLOTS = 32 };
    unsigned vids[SLOTS + 1] = {0};
    enum { DEFAULT_NONE, DEFAULT_TAGGED, DEFAULT_UNTAGGED } defaults[SLOTS + 1] = {0};
    bool row_status_seen[SLOTS + 1] = {0};
    bool switch_status_seen = false;
    enum { NONE, TAGGED, UNTAGGED, EXCLUDE } mode[UC_LAN_PORTS][SLOTS + 1] = {{0}};
    bool enabled = false, status_seen = false;
    bool override[UC_LAN_PORTS] = {0}, pvid_seen[UC_LAN_PORTS] = {0};
    struct uc_port_profiles plan = {0};
    *profiles = plan;
    if (!config)
        return UC_PORT2_VLAN_INVALID;

    while (*config) {
        const size_t len = strcspn(config, "\n");
        if (!strncmp(config, "switch.", 7)) {
            char row[128], word[16];
            unsigned slot, port, vid;
            int end = -1;

            if (len >= sizeof(row))
                return UC_PORT2_VLAN_INVALID;
            memcpy(row, config, len);
            row[len] = 0;
            /* scanf's unsigned conversion also accepts signs and whitespace. */
            if (strpbrk(row, " +\t\r\v\f") &&
                (!strncmp(row, "switch.vlan.", 12) ||
                 (!strncmp(row, "switch.port.", 12) && strstr(row, ".pvid"))))
                return UC_PORT2_VLAN_INVALID;
            if (!strncmp(row, "switch.vlan.status=", 19)) {
                if (status_seen || (strcmp(row + 19, "enabled") && strcmp(row + 19, "disabled")))
                    return UC_PORT2_VLAN_INVALID;
                status_seen = true;
                enabled = !strcmp(row + 19, "enabled");
            } else if (!strncmp(row, "switch.status=", 14)) {
                if (switch_status_seen || (strcmp(row + 14, "enabled") && strcmp(row + 14, "disabled")))
                    return UC_PORT2_VLAN_INVALID;
                switch_status_seen = true;
            } else if (sscanf(row, "switch.vlan.%4u.mode=%15[a-z]%n", &slot, word, &end) == 2 &&
                       end == (int)len) {
                if (!slot || slot > SLOTS || defaults[slot] ||
                    (strcmp(word, "tagged") && strcmp(word, "untagged")))
                    return UC_PORT2_VLAN_INVALID;
                defaults[slot] = !strcmp(word, "tagged") ? DEFAULT_TAGGED : DEFAULT_UNTAGGED;
            } else if (sscanf(row, "switch.vlan.%4u.status=%15[a-z]%n", &slot, word, &end) == 2 &&
                       end == (int)len) {
                if (!slot || slot > SLOTS || row_status_seen[slot] || strcmp(word, "enabled"))
                    return UC_PORT2_VLAN_INVALID;
                row_status_seen[slot] = true;
            } else if (sscanf(row, "switch.vlan.%4u.id=%4u%n", &slot, &vid, &end) == 2 &&
                       end == (int)len) {
                if (!slot || slot > SLOTS || !vid || vid > 4094 || vids[slot])
                    return UC_PORT2_VLAN_INVALID;
                for (unsigned other = 1; other <= SLOTS; other++)
                    if (vids[other] == vid)
                        return UC_PORT2_VLAN_INVALID;
                vids[slot] = vid;
            } else if (sscanf(row, "switch.vlan.%4u.port.%4u.mode=%15[a-z]%n",
                              &slot, &port, word, &end) == 3 && end == (int)len) {
                if (!port || port > UC_LAN_PORTS || !slot || slot > SLOTS || mode[port - 1][slot])
                    return UC_PORT2_VLAN_INVALID;
                if (!strcmp(word, "tagged"))
                    mode[port - 1][slot] = TAGGED;
                else if (!strcmp(word, "untagged"))
                    mode[port - 1][slot] = UNTAGGED;
                else if (!strcmp(word, "exclude"))
                    mode[port - 1][slot] = EXCLUDE;
                else
                    return UC_PORT2_VLAN_INVALID;
                override[port - 1] = true;
            } else if (sscanf(row, "switch.port.%4u.pvid=%4u%n", &port, &vid, &end) == 2 &&
                       end == (int)len) {
                if (!port || port > UC_LAN_PORTS || vid != 1 || pvid_seen[port - 1])
                    return UC_PORT2_VLAN_INVALID;
                pvid_seen[port - 1] = true;
            } else if ((!strncmp(row, "switch.vlan.", 12)) ||
                       (!strncmp(row, "switch.port.", 12) && strstr(row, ".pvid"))) {
                return UC_PORT2_VLAN_INVALID;
            }
        }
        config += len + (config[len] == '\n');
    }

    for (unsigned slot = 1; slot <= SLOTS; slot++) {
        if ((defaults[slot] || row_status_seen[slot]) && !vids[slot])
            return UC_PORT2_VLAN_INVALID;
        if (defaults[slot] && defaults[slot] != (vids[slot] == 1 ? DEFAULT_UNTAGGED : DEFAULT_TAGGED))
            return UC_PORT2_VLAN_INVALID;
    }
    for (unsigned port = 0; port < UC_LAN_PORTS; port++) {
        if (!override[port]) {
            if (pvid_seen[port])
                return UC_PORT2_VLAN_INVALID;
            continue;
        }
        if (!enabled)
            return UC_PORT2_VLAN_INVALID;
        bool native = false;
        for (unsigned slot = 1; slot <= SLOTS; slot++) {
            unsigned vid = vids[slot];
            if (vid == 1 && mode[port][slot] == UNTAGGED) {
                native = true;
            } else if (vid > 1 && mode[port][slot] == TAGGED) {
                if (plan.count[port] == UC_PORT_PROFILE_TAGS)
                    return UC_PORT2_VLAN_INVALID;
                plan.tags[port][plan.count[port]++] = vid;
            } else if ((vid && mode[port][slot] != EXCLUDE) ||
                       (!vid && mode[port][slot])) {
                return UC_PORT2_VLAN_INVALID;
            }
        }
        if (!native || !plan.count[port])
            return UC_PORT2_VLAN_INVALID;
    }
    *profiles = plan;
    return plan.count[0] || plan.count[1] ? UC_PORT2_VLAN_TAGGED : UC_PORT2_VLAN_DEFAULT;
}

enum uc_port2_vlan99 uc_port2_tagged_vlan_request(const char *config, unsigned *tagged_vid)
{
    struct uc_port_profiles profiles;
    enum uc_port2_vlan99 result = uc_port_profiles_request(config, &profiles);
    *tagged_vid = 0;
    if (profiles.count[0] || profiles.count[1] > 1)
        return UC_PORT2_VLAN_INVALID;
    if (result == UC_PORT2_VLAN_TAGGED)
        *tagged_vid = profiles.tags[1][0];
    return result;
}

enum uc_port2_vlan99 uc_port2_vlan99_request(const char *config)
{
    unsigned tagged_vid;
    enum uc_port2_vlan99 result = uc_port2_tagged_vlan_request(config, &tagged_vid);
    if (result == UC_PORT2_VLAN_TAGGED && tagged_vid != 99)
        return UC_PORT2_VLAN_INVALID;
    return result;
}

static void read_link(struct switch_port *port)
{
    FILE *pipe = popen(port->command, "r");
    if (!pipe)
        return;
    char line[160];
    if (fgets(line, sizeof(line), pipe)) {
        const char *speed = strstr(line, "speed:");
        unsigned value = 0;
        port->up = strstr(line, "link:up") != NULL;
        port->full_duplex = port->up && strstr(line, "full-duplex") != NULL;
        if (port->up && speed && sscanf(speed, "speed:%u", &value) == 1 &&
            (value == 10 || value == 100 || value == 1000))
            port->speed = value;
    }
    pclose(pipe);
}

static bool unicast_mac(char *address)
{
    if (strlen(address) != 17 || !strcmp(address, "00:00:00:00:00:00"))
        return false;
    for (size_t i = 0; i < 17; i++) {
        unsigned char c = (unsigned char)address[i];
        if (i % 3 == 2 ? c != ':' : !isxdigit(c))
            return false;
        address[i] = (char)tolower(c);
    }
    return strchr("02468ace", address[1]) != NULL;
}

static bool read_learned(struct switch_port *ports, size_t count,
                         const char *self, const char *peer)
{
    FILE *pipe = popen("/sbin/swconfig dev switch0 get arl_table", "r");
    if (!pipe)
        return false;
    bool peer_uplink = false, peer_other = false;
    char line[128], address[18];
    while (fgets(line, sizeof(line), pipe)) {
        unsigned hardware;
        if (sscanf(line, "Port %u: MAC %17s", &hardware, address) != 2 ||
            !unicast_mac(address) || !strcasecmp(address, self))
            continue;
        if (peer && !strcasecmp(address, peer)) {
            if (hardware == ports[count - 1].hardware_port)
                peer_uplink = true;
            else
                peer_other = true;
        }
        for (size_t i = 0; i < count; i++) {
            struct switch_port *port = &ports[i];
            if (port->hardware_port != hardware || !port->up || port->uplink ||
                !port->learned || json_object_array_length(port->learned) >= 32)
                continue;
            struct json_object *row = json_object_new_object();
            if (!row)
                continue;
            json_object_object_add(row, "mac", json_object_new_string(address));
            json_object_object_add(row, "vlan", json_object_new_int(1));
            json_object_object_add(row, "age", json_object_new_int(0));
            json_object_object_add(row, "static", json_object_new_boolean(false));
            json_object_array_add(port->learned, row);
        }
    }
    return pclose(pipe) == 0 && peer_uplink && !peer_other;
}

static bool reference_vlan(void)
{
    FILE *pipe = popen("/sbin/swconfig dev switch0 vlan 1 get ports", "r");
    if (!pipe)
        return false;
    char line[128], tail;
    unsigned cpu, uplink, first, second;
    bool match = fgets(line, sizeof(line), pipe) &&
                 sscanf(line, "%ut %u %u %u %c", &cpu, &uplink, &first,
                        &second, &tail) == 4 && cpu == 0 &&
                 uplink == 2 && first == 3 && second == 5;
    return pclose(pipe) == 0 && match;
}

static void add_netmask(struct json_object *row, const char *ip)
{
    struct in_addr expected;
    struct ifaddrs *interfaces = NULL;
    if (inet_pton(AF_INET, ip, &expected) != 1 || getifaddrs(&interfaces))
        return;
    for (const struct ifaddrs *it = interfaces; it; it = it->ifa_next) {
        if (!it->ifa_addr || !it->ifa_netmask || it->ifa_addr->sa_family != AF_INET)
            continue;
        const struct sockaddr_in *address = (const struct sockaddr_in *)it->ifa_addr;
        const struct sockaddr_in *mask = (const struct sockaddr_in *)it->ifa_netmask;
        if (address->sin_addr.s_addr == expected.s_addr) {
            char result[INET_ADDRSTRLEN];
            if (inet_ntop(AF_INET, &mask->sin_addr, result, sizeof(result)))
                json_object_object_add(row, "netmask", json_object_new_string(result));
            break;
        }
    }
    freeifaddrs(interfaces);
}

void uc_lab_switch(struct json_object *root, const char *mac, const char *ip)
{
    if (!reference_vlan()) {
        uc_uplink_lldp_poll(false);
        return;
    }

    /* Reference AP wiring: VLAN 1 on ports 2, 3 and 5; port 2 is the
     * designated uplink. UniFi AC-IW numbers its uplink last. */
    struct switch_port ports[] = {
        { .command = "/sbin/swconfig dev switch0 port 3 get link",
          .name = "Port 1", .interface = "swp3", .hardware_port = 3 },
        { .command = "/sbin/swconfig dev switch0 port 5 get link",
          .name = "Port 2", .interface = "swp5", .hardware_port = 5 },
        { .command = "/sbin/swconfig dev switch0 port 2 get link",
          .name = "Uplink", .interface = "eth0", .hardware_port = 2, .uplink = true },
    };
    const size_t count = sizeof(ports) / sizeof(ports[0]);
    struct json_object *rows = json_object_new_array();
    struct json_object *interfaces = json_object_new_array();
    struct json_object *up = json_object_new_object();
    if (!rows || !interfaces || !up) {
        json_object_put(rows);
        json_object_put(interfaces);
        json_object_put(up);
        return;
    }
    for (size_t i = 0; i < count; i++) {
        read_link(&ports[i]);
        if (!ports[i].uplink)
            ports[i].learned = json_object_new_array();
    }
    const char *peer = uc_uplink_lldp_poll(ports[count - 1].up);
    if (read_learned(ports, count, mac, peer))
        uc_uplink_lldp_report(root, (int)count, ports[count - 1].interface);
    for (size_t i = 0; i < count; i++) {
        struct switch_port *port = &ports[i];
        struct json_object *row = json_object_new_object();
        if (!row) {
            json_object_put(port->learned);
            continue;
        }
        json_object_object_add(row, "port_idx", json_object_new_int((int)i + 1));
        json_object_object_add(row, "name", json_object_new_string(port->name));
        json_object_object_add(row, "ifname", json_object_new_string(port->interface));
        json_object_object_add(row, "media", json_object_new_string("GE"));
        json_object_object_add(row, "enable", json_object_new_boolean(true));
        json_object_object_add(row, "op_mode", json_object_new_string("switch"));
        json_object_object_add(row, "autoneg", json_object_new_boolean(true));
        json_object_object_add(row, "up", json_object_new_boolean(port->up));
        json_object_object_add(row, "speed", json_object_new_int((int)port->speed));
        json_object_object_add(row, "full_duplex", json_object_new_boolean(port->full_duplex));
        json_object_object_add(row, "is_uplink", json_object_new_boolean(port->uplink && port->up));
        if (port->uplink)
            json_object_object_add(row, "attr_no_edit", json_object_new_boolean(true));
        json_object_object_add(row, "poe_caps", json_object_new_int(0));
        json_object_object_add(row, "port_poe", json_object_new_boolean(false));
        /* UniFi's capability mask for 10/100/1000 Mb/s with autonegotiation. */
        json_object_object_add(row, "speed_caps", json_object_new_int(1048623));
        if (port->learned)
            json_object_object_add(row, "mac_table", port->learned);
        json_object_array_add(rows, row);
    }
    json_object_object_add(up, "name", json_object_new_string("eth0"));
    json_object_object_add(up, "mac", json_object_new_string(mac));
    json_object_object_add(up, "ip", json_object_new_string(ip));
    add_netmask(up, ip);
    uc_netstats(up, "eth0");
    json_object_object_add(up, "up", json_object_new_boolean(ports[2].up));
    json_object_object_add(up, "speed", json_object_new_int((int)ports[2].speed));
    json_object_object_add(up, "full_duplex", json_object_new_boolean(ports[2].full_duplex));
    json_object_object_add(up, "num_port", json_object_new_int((int)count));
    json_object_array_add(interfaces, up);
    json_object_object_add(root, "if_table", interfaces);
    json_object_object_add(root, "port_table", rows);
    json_object_object_add(root, "uplink", json_object_new_string("eth0"));
    json_object_object_add(root, "has_eth1", json_object_new_boolean(true));
}
