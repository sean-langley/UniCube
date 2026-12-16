#include "config-scope.h"
// SPDX-License-Identifier: GPL-2.0-or-later
#include "http.h"
#include "lock.h"
#include "wlan.h"
#include "switch.h"
#include "radio.h"
#include "netstats.h"
#include "ssh-keys.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <json-c/json.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define AIR_CUBE_LED "/sys/class/leds/leds-spi-byte:white:status"
#define FACTORY_KEY "ba86f2bbe107c7c57eb5f2690775c712"

struct session {
    unsigned char key[16];
    bool gcm, adopted, led_enabled;
    time_t locate_until, compatibility_restart;
    char cfgversion[64];
    char compatibility_version[32];
    size_t binding_count;
    struct uc_wlan_binding bindings[UC_MAX_WLANS];
    char managed_name[33], managed_key[65], managed_devname[24], managed_id[25];
    const char *managed_second;
    char managed_radio[5][16];
    char managed_pilot_ssid[33];
    char *lock_applied;
};

static struct uc_wire wire;
static volatile sig_atomic_t stopping;

static void stop(int signal_number)
{
    (void)signal_number;
    stopping = 1;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c = (char)tolower((unsigned char)c);
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static bool hex_decode(const char *s, unsigned char *out, size_t count,
                       bool colon)
{
    size_t stride = colon ? 3 : 2;
    if (strlen(s) != count * stride - (colon ? 1 : 0))
        return false;
    for (size_t i = 0; i < count; i++, s += stride) {
        int hi = hex_digit(s[0]), lo = hex_digit(s[1]);
        if (hi < 0 || lo < 0 || (colon && i + 1 < count && s[2] != ':'))
            return false;
        out[i] = (unsigned char)(hi * 16 + lo);
    }
    return true;
}

static void hex_encode(const unsigned char *bytes, size_t size, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < size; i++, out += 2) {
        out[0] = digits[bytes[i] >> 4];
        out[1] = digits[bytes[i] & 15];
    }
    *out = 0;
}

static bool firmware_version(const char *version)
{
    for (unsigned component = 0; component < 4; component++) {
        size_t digits = strspn(version, "0123456789");
        if (!digits || digits > 7)
            return false;
        version += digits;
        if (!*version)
            return component >= 2;
        if (*version != '.' || component == 3)
            return false;
        version++;
    }
    return false;
}

static int load_state(const char *path, struct session *s)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return errno == ENOENT ? 0 : -1;
    struct stat st;
    char data[66] = {0};
    ssize_t length = -1;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && !(st.st_mode & 077) &&
        st.st_uid == geteuid())
        length = read(fd, data, sizeof(data) - 1);
    close(fd);
    if (length < 33 || st.st_size != length || (data[0] != 'g' && data[0] != 'c'))
        return -1;
    if (length > 33 && (data[33] != '\n' || !firmware_version(data + 34) ||
                        strlen(data + 34) != (size_t)length - 34))
        return -1;
    data[33] = 0;
    if (!hex_decode(data + 1, s->key, sizeof(s->key), false))
        return -1;
    if (length > 33)
        strcpy(s->compatibility_version, data + 34);
    s->gcm = data[0] == 'g';
    s->adopted = true;
    return 0;
}

static int save_state(const char *path, const struct session *s)
{
    char temp[1024], data[66];
    int length = snprintf(temp, sizeof(temp), "%s.XXXXXX", path);
    if (length < 0 || (size_t)length >= sizeof(temp))
        return -1;
    int fd = mkstemp(temp);
    if (fd < 0)
        return -1;
    data[0] = s->gcm ? 'g' : 'c';
    hex_encode(s->key, sizeof(s->key), data + 1);
    ssize_t size = 33;
    if (s->compatibility_version[0])
        size += snprintf(data + 33, sizeof(data) - 33, "\n%s", s->compatibility_version);
    int rc = write(fd, data, (size_t)size) == size && !fsync(fd) ? 0 : -1;
    if (close(fd))
        rc = -1;
    if (!rc && rename(temp, path))
        rc = -1;
    if (rc)
        unlink(temp);
    return rc;
}

static const char *field(struct json_object *obj, const char *name)
{
    struct json_object *value;
    if (!json_object_object_get_ex(obj, name, &value) ||
        !json_object_is_type(value, json_type_string))
        return "";
    const char *s = json_object_get_string(value);
    return strlen(s) == (size_t)json_object_get_string_len(value) ? s : "";
}

static bool setting(const char *lines, const char *key, char *value, size_t cap)
{
    size_t key_length = strlen(key);
    while (*lines) {
        size_t length = strcspn(lines, "\n");
        size_t end = length;
        if (end && lines[end - 1] == '\r')
            end--;
        if (end > key_length && lines[key_length] == '=' &&
            !memcmp(lines, key, key_length)) {
            size_t size = end - key_length - 1;
            if (size >= cap)
                return false;
            memcpy(value, lines + key_length + 1, size);
            value[size] = 0;
            return true;
        }
        lines += length;
        if (*lines)
            lines++;
    }
    return false;
}

static time_t monotonic_seconds(void)
{
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC, &now) ? 0 : now.tv_sec;
}

/* The helper is a local operator choice. Controller data travels on stdin. */
static bool pilot_apply(const char *helper, const char *ssid, const char *key,
                        const char *old, const char *method)
{
    int input[2];
    if (pipe(input))
        return false;
    pid_t child = fork();
    if (child == 0) {
        close(input[1]);
        if (dup2(input[0], STDIN_FILENO) < 0)
            _exit(126);
        if (input[0] != STDIN_FILENO)
            close(input[0]);
        if (method)
            execl(helper, helper, method, (char *)NULL);
        else
            execl(helper, helper, (char *)NULL);
        _exit(127);
    }
    close(input[0]);
    bool sent = false;
    if (child > 0) {
        char data[134];
        int size = old ? snprintf(data, sizeof(data), "%s\n%s\n%s\n", old, ssid, key)
                       : snprintf(data, sizeof(data), "%s\n%s\n", ssid, key);
        sent = size > 0 && (size_t)size < sizeof(data) &&
               write(input[1], data, (size_t)size) == size;
    }
    close(input[1]);
    if (child < 0)
        return false;
    int status;
    pid_t result;
    do {
        result = waitpid(child, &status, 0);
    } while (result < 0 && errno == EINTR);
    return sent && result == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* Attestation reads live state only and has no input to send. */
static bool scoped_helper_name(const char *helper, const char *method, char values[5][16],
                               const char *ssid)
{
    pid_t child = fork();
    if (child < 0)
        return false;
    if (child == 0) {
        if (values)
            execl(helper, helper, method, values[0], values[1], values[2],
                  values[3], values[4], ssid, (char *)NULL);
        else if (ssid && !strcmp(method, "--management-port-profiles"))
            execl(helper, helper, method, ssid, (char *)NULL);
        else
            execl(helper, helper, method, (char *)NULL);
        _exit(127);
    }

    int status;
    pid_t result;
    do {
        result = waitpid(child, &status, 0);
    } while (result < 0 && errno == EINTR);
    return result == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool scoped_helper(const char *helper, const char *method, char values[5][16])
{
    return scoped_helper_name(helper, method, values, NULL);
}

static bool address_value(const char *value, uint32_t *host)
{
    struct in_addr addr;
    if (inet_pton(AF_INET, value, &addr) != 1)
        return false;
    *host = ntohl(addr.s_addr);
    return (*host >> 24) > 0 && (*host >> 24) < 224 &&
           (*host >> 24) != 127 && (*host >> 16) != 0xa9fe;
}

/* A controller display name is independent of the OpenWrt hostname. */
static void ignore_display_name(char *config)
{
    const char prefix[] = "resolv.host.1.name=";
    char *line = config;
    while (*line) {
        char *end = strchr(line, '\n');
        if (!end)
            end = line + strlen(line);
        if (!strncmp(line, prefix, sizeof(prefix) - 1)) {
            memmove(line + sizeof(prefix) - 1, end, strlen(end) + 1);
            end = line + sizeof(prefix) - 1;
        }
        line = *end ? end + 1 : end;
    }
}

/* UniFi can retain the previous numeric value when power mode is Auto. */
static void normalize_auto_power(char *config)
{
    char mode[16];
    if (!setting(config, "radio.2.txpower_mode", mode, sizeof(mode)) ||
        strcmp(mode, "auto"))
        return;
    for (char *line = config; *line;) {
        size_t length = strcspn(line, "\n");
        static const char prefix[] = "radio.2.txpower=";
        const size_t offset = sizeof(prefix) - 1;
        if (length > offset && !memcmp(line, prefix, offset) &&
            ((length == offset + 4 && !memcmp(line + offset, "auto", 4)) ||
             strspn(line + offset, "0123456789") == length - offset)) {
            line[offset] = '0';
            memmove(line + offset + 1, line + length, strlen(line + length) + 1);
            length = offset + 1;
        }
        line += length + (line[length] == '\n');
    }
}

/* Preserve the established WLAN and network scope while validating the
 * channel independently. Require exactly one channel record on each side. */
static const char *channel24_method(const char *approved, const char *incoming)
{
    static const char *const keys[] = {"radio.1.channel="};
    char value[1][16];
    if (!uc_config_scope(approved, incoming, keys, 1, value))
        return NULL;
    if (!strcmp(value[0], "auto")) return "--management-channel-auto";
    if (!strcmp(value[0], "1")) return "--management-channel1";
    if (!strcmp(value[0], "6")) return "--management-channel6";
    if (!strcmp(value[0], "11")) return "--management-channel11";
    return NULL;
}

/* Only these radio records may differ from the established WLAN scope. */
static const char *const radio_keys[] = {
        "radio.2.channel=", "radio.2.ieee_mode=",
        "radio.2.txpower_mode=", "radio.2.txpower=", "radio.1.channel="
};

static bool radio_values_valid(char values[5][16])
{
    if ((strcmp(values[4], "auto") && strcmp(values[4], "1") &&
         strcmp(values[4], "6") && strcmp(values[4], "11")) ||
        (strcmp(values[0], "36") && strcmp(values[0], "44")) ||
        (strcmp(values[1], "11naht40") && strcmp(values[1], "11naht80")))
        return false;
    return (!strcmp(values[2], "auto") && !strcmp(values[3], "0")) ||
           (!strcmp(values[2], "custom") && !strcmp(values[3], "12"));
}

static bool radio5_values(const char *approved, const char *incoming, char values[5][16])
{
    return uc_config_scope(approved, incoming, radio_keys, 5, values) &&
           radio_values_valid(values);
}

/* Compare the entire approved configuration, allowing only five IPv4 values. */
static bool static_values(const char *approved, const char *incoming, char values[5][16])
{
    static const char *const keys[] = {
        "netconf.1.ip=", "netconf.1.netmask=", "route.1.gateway=",
        "resolv.nameserver.1.ip=", "resolv.nameserver.2.ip="
    };
    uint32_t ip, mask, gateway, primary, secondary;
    if (!uc_config_scope(approved, incoming, keys, 5, values) ||
        !address_value(values[0], &ip) || !address_value(values[2], &gateway) ||
        !address_value(values[3], &primary) || !address_value(values[4], &secondary))
        return false;
    struct in_addr netmask;
    if (inet_pton(AF_INET, values[1], &netmask) != 1)
        return false;
    mask = ntohl(netmask.s_addr);
    uint32_t hosts = ~mask;
    return mask && hosts >= 3 && !(hosts & (hosts + 1)) &&
           (ip & mask) == (gateway & mask) && ip != gateway &&
           (ip & hosts) && (ip & hosts) != hosts &&
           (gateway & hosts) && (gateway & hosts) != hosts && primary != secondary;
}

static bool scoped_version(struct json_object *root, const char *mgmt,
                           char result[64])
{
    json_object_object_foreach(root, key, value) {
        (void)value;
        if (strcmp(key, "_type") && strcmp(key, "system_cfg") &&
            strcmp(key, "cfgversion") && strcmp(key, "mgmt_cfg") &&
            strcmp(key, "server_time_in_utc"))
            return false;
    }
    const char *version = field(root, "cfgversion");
    if (*mgmt) {
        if (strncmp(mgmt, "cfgversion=", 11) || strspn(mgmt + 11, "0123456789abcdef") != 16)
            return false;
        const char *end = mgmt + 27;
        if (*end && strcmp(end, "\n"))
            return false;
        if (*version && (strlen(version) != 16 || memcmp(version, mgmt + 11, 16)))
            return false;
        memcpy(result, mgmt + 11, 16);
        result[16] = 0;
    } else {
        if (strlen(version) != 16 || strspn(version, "0123456789abcdef") != 16)
            return false;
        memcpy(result, version, 17);
    }
    return true;
}

static char *read_baseline(const char *path)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return NULL;
    struct stat st;
    char *data = NULL;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && !(st.st_mode & 077) &&
        st.st_uid == geteuid() && st.st_size >= 0 && st.st_size <= UC_LIMIT) {
        size_t length = (size_t)st.st_size;
        data = malloc(length + 1);
        if (data) {
            size_t done = 0;
            while (done < length) {
                ssize_t n = read(fd, data + done, length - done);
                if (n < 0 && errno == EINTR)
                    continue;
                if (n <= 0)
                    break;
                done += (size_t)n;
            }
            char trailing;
            if (done != length || memchr(data, 0, length) ||
                read(fd, &trailing, 1) != 0) {
                free(data);
                data = NULL;
            } else {
                data[length] = 0;
            }
        }
    }
    close(fd);
    return data;
}

/* Extract optional management fields exactly once, keeping all other
 * records for comparison. Only known LED encodings are accepted. */
static bool management_fields(char *config, char version[17])
{
    bool led_seen = false;
    version[0] = '\0';
    char *out = config;
    while (*config) {
        size_t len = strcspn(config, "\n");
        size_t record = len + (config[len] == '\n');
        if (len >= 11 && !memcmp(config, "cfgversion=", 11)) {
            if (*version || len != 27 ||
                strspn(config + 11, "0123456789abcdef") != 16)
                return false;
            memcpy(version, config + 11, 16);
            version[16] = '\0';
        } else if (len >= 12 && !memcmp(config, "led_enabled=", 12)) {
            if (led_seen ||
                !((len == 13 && (config[12] == '0' || config[12] == '1')) ||
                  (len == 16 && !memcmp(config + 12, "true", 4)) ||
                  (len == 17 && !memcmp(config + 12, "false", 5))))
                return false;
            led_seen = true;
        } else {
            memmove(out, config, record);
            out += record;
        }
        config += record;
    }
    *out = '\0';
    return true;
}

/* A local baseline defines the immutable settings for this WLAN-only
 * pilot; the controller cannot authorize changes to that baseline. */
static bool managed_version(struct json_object *root, const char *mgmt,
                            const char *baseline, char version[64])
{
    json_object_object_foreach(root, key, value) {
        (void)value;
        if (strcmp(key, "_type") && strcmp(key, "system_cfg") &&
            strcmp(key, "cfgversion") && strcmp(key, "mgmt_cfg") &&
            strcmp(key, "server_time_in_utc") &&
            (strcmp(key, "blocked_sta") || strcmp(field(root, key), "")))
            return false;
    }
    char path[1024], management_version[17], saved_version[17];
    int size = snprintf(path, sizeof(path), "%s.mgmt", baseline);
    if (size <= 0 || (size_t)size >= sizeof(path))
        return false;
    char *saved = read_baseline(path);
    if (!saved)
        return false;

    char *current = strdup(mgmt);
    bool match = current && management_fields(saved, saved_version) &&
                 management_fields(current, management_version) &&
                 uc_config_scope(saved, current, NULL, 0, NULL);
    free(current);
    free(saved);
    if (!match)
        return false;

    const char *top = field(root, "cfgversion");
    if (*management_version) {
        if (*top && strcmp(top, management_version))
            return false;
        top = management_version;
    }
    if (strlen(top) != 16 || strspn(top, "0123456789abcdef") != 16)
        return false;
    memcpy(version, top, 17);
    return true;
}

/* Resolve ACL targets by band and SSID using the attested interface inventory. */
static const char *legacy_options_ssid(void)
{
    static char ssid[34];
    FILE *file = fopen("/etc/unicube/native-pilot/options-input", "r");
    ssid[0] = 0;
    if (file) {
        if (fgets(ssid, sizeof(ssid), file)) {
            size_t length = strcspn(ssid, "\r\n");
            ssid[length <= 32 ? length : 0] = 0;
        }
        fclose(file);
    }
    return ssid;
}

static bool lock_interface(const struct uc_wlan_binding *binding, char iface[16])
{
    FILE *file = fopen("/etc/unicube/wireless-cutover/interfaces", "r");
    if (!file)
        return false;
    char line[128];
    unsigned matches = 0;
    while (fgets(line, sizeof(line), file)) {
        char *space = strchr(line, ' ');
        if (!space)
            continue;
        *space++ = 0;
        space[strcspn(space, "\n")] = 0;
        const char *phy = binding->five_ghz ? "phy0-ap" : "phy1-ap";
        if (strlen(line) == 8 && !strncmp(line, phy, 7) &&
            line[7] >= '0' && line[7] <= '9' &&
            !strcmp(space, binding->ssid)) {
            memcpy(iface, line, 9);
            matches++;
        }
    }
    fclose(file);
    return matches == 1;
}

#define LOCK_SNAPSHOT "/etc/unicube/client-lock-config"
#define LOCK_PENDING "/etc/unicube/client-lock-pending"

static bool save_lock_snapshot(const char *config)
{
    char temp[] = LOCK_SNAPSHOT ".XXXXXX";
    int fd = mkstemp(temp);
    if (fd < 0)
        return false;
    FILE *file = fdopen(fd, "w");
    bool ok = file && fputs(config, file) >= 0 && !fflush(file) && !fsync(fd);
    if (file ? fclose(file) : close(fd))
        ok = false;
    if (ok && !rename(temp, LOCK_SNAPSHOT))
        return true;
    unlink(temp);
    return false;
}

/* A local marker enables a bounded inventory of controller field names.
 * Never log the values or unrecognized field names. */
static void trace_radius_fields(const char *config)
{
    static const char *const fields[] = {
        "ip", "port", "secret", "ca_cert", "client_cert", "private_key",
        "private_key_passwd"
    };
    unsigned reported = 0;
    for (const char *line = config; *line && reported < 64;) {
        size_t length = strcspn(line, "\n");
        if (length > 4 && !memcmp(line, "aaa.", 4)) {
            const char *row = line + 4;
            size_t digits = strspn(row, "0123456789");
            const char *kind = row + digits;
            if (digits && digits <= 5 && length >= 4 + digits + 16 &&
                (!memcmp(kind, ".radius.auth.", 13) || !memcmp(kind, ".radius.acct.", 13))) {
                const char *index = kind + 13;
                size_t index_digits = strspn(index, "0123456789");
                if (index_digits && index_digits <= 3 &&
                    length > (size_t)(index - line) + index_digits && index[index_digits] == '.') {
                    const char *name = index + index_digits + 1;
                    size_t remaining = length - (size_t)(name - line);
                    for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); i++) {
                        size_t size = strlen(fields[i]);
                        if (remaining > size && name[size] == '=' &&
                            !memcmp(name, fields[i], size)) {
                            fprintf(stderr, "UniCube RADIUS wire field %.*s%s\n",
                                    (int)(name - line), line, fields[i]);
                            reported++;
                            break;
                        }
                    }
                }
            }
        }
        line += length + (line[length] == '\n');
    }
}

#define WLAN_SNAPSHOT "/etc/unicube/wlan-edit-config"

static bool write_radius_group(FILE *plan, const struct uc_radius_server *servers,
                               size_t count)
{
    if (fprintf(plan, "%zu\n", count) < 0)
        return false;
    if (count && fprintf(plan, "%u\n%s\n", servers[0].port, servers[0].secret) < 0)
        return false;
    for (size_t i = 0; i < count; i++)
        if (fprintf(plan, "%s\n", servers[i].address) < 0)
            return false;
    return true;
}

static bool verify_live_wlan_rates(bool five_ghz, const struct uc_wlan_edit *rates)
{
    char data[8], beacon[8], management[8];
    snprintf(data, sizeof(data), "%u", rates->data_rate);
    snprintf(beacon, sizeof(beacon), "%u", rates->beacon_rate);
    snprintf(management, sizeof(management), "%u", rates->management_rate);
    pid_t child = fork();
    if (child == 0) {
        execl("/bin/sh", "sh", "/usr/libexec/unicube-lab/wlan-edit-apply.sh",
              "check-rates", five_ghz ? "5g" : "2g", data, beacon, management,
              rates->cck_rates ? "1" : "0", (rates->pureg || rates->cck_disabled) ? "1" : "0", (char *)NULL);
        _exit(127);
    }
    if (child < 0)
        return false;
    int status;
    pid_t result;
    do { result = waitpid(child, &status, 0); } while (result < 0 && errno == EINTR);
    return result == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool run_wlan_edit(const struct uc_wlan_change *changes, size_t count,
                          const struct uc_wlan_create *creates, size_t create_count,
                          const struct uc_wlan_remove *removes, size_t remove_count,
                          const char *pending, const char *incoming)
{
    FILE *plan = tmpfile();
    if (!plan)
        return false;
    bool ok = true;
    char shared_minimum[8] = "", shared_basic[8] = "", shared_legacy[2] = "";
    for (size_t i = 0; i < count; i++) {
        if (changes[i].five_ghz || !changes[i].beacon_rate_changed)
            continue;
        struct uc_radio_rate_plan rates;
        ok = uc_wlan_shared_rates(incoming, false, &rates);
        if (ok) {
            snprintf(shared_minimum, sizeof(shared_minimum), "%u", rates.minimum);
            snprintf(shared_basic, sizeof(shared_basic), "%u", rates.basic);
            strcpy(shared_legacy, rates.legacy ? "1" : "0");
        }
        break;
    }
    for (size_t i = 0; i < create_count; i++) {
        if (creates[i].five_ghz || !uc_wlan_uniform_legacy_defaults(incoming))
            continue;
        strcpy(shared_minimum, "1000");
        strcpy(shared_basic, "1000");
        strcpy(shared_legacy, "1");
        break;
    }
    if (create_count)
        ok = fprintf(plan, "%zu\n", create_count) > 0;
    for (size_t i = 0; i < create_count && ok; i++) {
        const struct uc_wlan_create *create = &creates[i];
        ok = fprintf(plan, "%s|%s|%s|%s|%d|%d|%d|%d|%d|%u|%u|%u|%u|%u|%u|%d|%d|%zu|%s|%d\n%s\n",
                     create->five_ghz ? "5g" : "2g", create->section,
                     create->edit.ssid, create->edit.mode, create->edit.pmf, create->edit.rrm, create->edit.bss_transition,
                     create->edit.hidden, create->edit.uapsd,
                     create->edit.dtim, create->edit.eapol, create->edit.group_rekey,
                     create->edit.data_rate, create->edit.beacon_rate,
                     create->edit.management_rate, create->edit.cck_rates, create->edit.pureg || create->edit.cck_disabled, create->deny_count,
                     create->isolation_id, create->steering, create->key) > 0;
        for (size_t j = 0; j < create->deny_count && ok; j++)
            ok = fprintf(plan, "%s\n", create->deny[j]) > 0;
        if (ok && create->enterprise.auth_count)
            ok = fprintf(plan, "%d\n", create->enterprise.okc) > 0 &&
                 write_radius_group(plan, create->enterprise.auth, create->enterprise.auth_count) &&
                 write_radius_group(plan, create->enterprise.accounting, create->enterprise.accounting_count);
    }
    for (size_t i = 0; i < count && ok; i++) {
        const struct uc_wlan_change *c = &changes[i];
        ok = fprintf(plan, "%s|%s|%s|%d|%s|%s|%d|%s|%d|%d|%s|%d\n",
                     c->five_ghz ? "5g" : "2g", c->old.ssid, c->old.mode, c->old.pmf,
                     c->next.ssid, c->next.mode, c->next.pmf,
                     c->isolation_changed ? c->id : "", c->isolation_requested, !!c->radius_row[0],
                     c->steering_changed ? (c->steering_requested ? "1" : "0") : "",
                     c->beacon_rate_changed ? (c->next.beacon_rate == 1000 ? 0 : (int)c->next.beacon_rate) : -1) > 0;
        if (ok && c->radius_row[0]) {
            struct uc_wlan_enterprise radius;
            ok = uc_wlan_enterprise_security(incoming, c->radius_row, &radius) &&
                 write_radius_group(plan, radius.auth, radius.auth_count) &&
                 write_radius_group(plan, radius.accounting, radius.accounting_count);
        }
    }
    for (size_t i = 0; i < remove_count && ok; i++)
        ok = fprintf(plan, "%s|%s|%s\n", removes[i].five_ghz ? "5g" : "2g",
                     removes[i].section, removes[i].ssid) > 0;
    ok = ok && !fflush(plan) && !fseek(plan, 0, SEEK_SET);
    pid_t child = ok ? fork() : -1;
    if (!child) {
        if (dup2(fileno(plan), STDIN_FILENO) >= 0)
            execl("/bin/sh", "sh", "/usr/libexec/unicube-lab/wlan-edit-apply.sh",
                  create_count ? "create" : remove_count ? "remove" : "edit", pending, shared_minimum, shared_basic, shared_legacy, (char *)NULL);
        _exit(127);
    }
    fclose(plan);
    int status;
    pid_t result;
    if (child < 0)
        return false;
    do {
        result = waitpid(child, &status, 0);
    } while (result < 0 && errno == EINTR);
    return result == child && WIFEXITED(status) && !WEXITSTATUS(status);
}

/* The baseline may include an independently managed runtime pilot.
 * Require each WLAN introduced or renamed by the shared helper to be
 * present in the attested native inventory before reusing its snapshot. */
static bool wlan_snapshot_matches_inventory(const char *baseline, const char *saved)
{
    struct uc_wlan_binding old[UC_MAX_WLANS], current[UC_MAX_WLANS];
    size_t previous = uc_wlan_bindings(baseline, old);
    size_t count = uc_wlan_bindings(saved, current);
    if (!previous || !count)
        return false;
    for (size_t i = 0; i < count; i++) {
        bool unchanged = false;
        for (size_t j = 0; j < previous; j++)
            if (current[i].five_ghz == old[j].five_ghz &&
                !strcmp(current[i].id, old[j].id) &&
                !strcmp(current[i].ssid, old[j].ssid)) {
                unchanged = true;
                break;
            }
        char iface[16];
        if (!unchanged && !lock_interface(&current[i], iface))
            return false;
    }
    return true;
}

/* Legacy profiles may still match after a native WLAN is paused.
 * Route disappearing live WLANs through the transaction before those
 * profiles can acknowledge the controller configuration. */
static bool managed_wlan_missing(const char *incoming)
{
    char *saved = read_baseline(WLAN_SNAPSHOT);
    if (!saved)
        return false;
    struct uc_wlan_binding old[UC_MAX_WLANS], next[UC_MAX_WLANS];
    size_t count = uc_wlan_bindings(saved, old);
    size_t remaining = uc_wlan_bindings(incoming, next);
    free(saved);
    for (size_t i = 0; i < count; i++) {
        bool known = false;
        for (size_t j = 0; j < remaining; j++)
            if (old[i].five_ghz == next[j].five_ghz &&
                !strcmp(old[i].id, next[j].id)) {
                known = true;
                break;
            }
        char iface[16];
        if (!known && (lock_interface(&old[i], iface) ||
            (!old[i].five_ghz && !strcmp(old[i].ssid, legacy_options_ssid()) &&
             access("/sys/class/net/br-lan/brif/uc-test1", F_OK) == 0)))
            return true;
    }
    return false;
}

static bool live_acl_matches(const char *iface, char macs[][18], size_t count)
{
    char command[96];
    snprintf(command, sizeof(command), "hostapd_cli -i %s deny_acl SHOW", iface);
    FILE *reply = popen(command, "r");
    if (!reply)
        return false;
    char line[128];
    bool seen[UC_WLAN_LOCK_LIMIT] = {0};
    size_t matched = 0;
    bool valid = true;
    while (fgets(line, sizeof(line), reply)) {
        size_t length = strcspn(line, " \t\r\n");
        if (!length)
            continue;
        size_t index = 0;
        while (index < count && (length != 17 || memcmp(line, macs[index], 17)))
            index++;
        if (index == count || seen[index]) {
            valid = false;
            break;
        }
        seen[index] = true;
        matched++;
    }
    return pclose(reply) == 0 && valid && matched == count;
}

static bool live_wlan_acls_match(const char *incoming, int pilot_pmf)
{
    struct uc_wlan_binding bindings[UC_MAX_WLANS];
    size_t count = uc_wlan_bindings(incoming, bindings);
    if (!count)
        return false;
    for (size_t i = 0; i < count; i++) {
        const struct uc_wlan_binding *binding = &bindings[i];
        char iface[16], macs[UC_WLAN_LOCK_LIMIT][18];
        size_t entries;
        unsigned row;
        if (!uc_lock_creation_row(incoming, binding->name, &row, macs, &entries) || !row)
            return false;
        if (!lock_interface(binding, iface)) {
            if (pilot_pmf < 0 || binding->five_ghz ||
                strcmp(binding->ssid, legacy_options_ssid()))
                return false;
            strcpy(iface, "uc-test1");
        }
        if (!live_acl_matches(iface, macs, entries))
            return false;
    }
    return true;
}

/* Compare the whole configuration after removing only the VLAN matrix. */
static void remove_port_vlan_matrix(char *config)
{
    char *out = config;
    for (char *line = config; *line;) {
        size_t len = strcspn(line, "\n");
        size_t size = len + (line[len] == '\n');
        unsigned slot, port;
        int pos = -1;
        bool vlan = (len == 21 && !memcmp(line, "switch.status=enabled", len)) ||
                    (len == 22 && !memcmp(line, "switch.status=disabled", len)) ||
                    !strncmp(line, "switch.vlan.status=", 19);
        if (!vlan && sscanf(line, "switch.vlan.%4u.%n", &slot, &pos) == 1 && pos >= 0)
            vlan = !strncmp(line + pos, "id=", 3) || !strncmp(line + pos, "mode=", 5) ||
                   !strncmp(line + pos, "status=", 7) || !strncmp(line + pos, "port.", 5);
        if (!vlan && sscanf(line, "switch.port.%4u.pvid=%n", &port, &pos) == 1 && pos >= 0)
            vlan = (size_t)pos < len;
        if (!vlan) {
            memmove(out, line, size);
            out += size;
        }
        line += size;
    }
    *out = 0;
}

static void format_port_profiles(const struct uc_port_profiles *profiles, char output[82])
{
    char *next = output;
    for (unsigned port = 0; port < UC_LAN_PORTS; port++) {
        if (port)
            *next++ = ':';
        if (!profiles->count[port])
            *next++ = '-';
        for (unsigned i = 0; i < profiles->count[port]; i++) {
            if (i)
                *next++ = ',';
            next += sprintf(next, "%u", profiles->tags[port][i]);
        }
    }
    *next = 0;
}

static bool port_vlan_scope(const char *baseline, const char *incoming, int rssi[2])
{
    char *saved = read_baseline(WLAN_SNAPSHOT);
    char *request = strdup(incoming);
    bool match = false;
    char options_path[1024];
    int len = snprintf(options_path, sizeof(options_path), "%s.wlan-options", baseline);
    char *options = len > 0 && (size_t)len < sizeof(options_path) ?
                    read_baseline(options_path) : NULL;
    /* The original adoption profile can predate the production WLANs.
     * Validate the saved snapshot through the attested running inventory. */
    struct uc_wlan_binding bindings[UC_MAX_WLANS];
    size_t count = saved ? uc_wlan_bindings(saved, bindings) : 0;
    bool inventory = count > 0 &&
        scoped_helper("/usr/libexec/unicube-lab/attest-five-wlans.sh",
                      "--attest-wlans", NULL);
    for (size_t i = 0; inventory && i < count; i++) {
        char iface[16];
        inventory = lock_interface(&bindings[i], iface);
    }
    if (!inventory && saved && options && wlan_snapshot_matches_inventory(options, saved)) {
        char live[5][16] = {"1", "2", "1", "0", "auto"};
        for (unsigned pmf = 0; pmf <= 2; pmf++) {
            live[3][0] = (char)('0' + pmf);
            if (scoped_helper("/usr/libexec/unicube-lab/management-dispatch.sh",
                              "--health-wlan-options", live) &&
                live_wlan_acls_match(incoming, (int)pmf)) {
                inventory = true;
                break;
            }
        }
    }
    if (saved && request && inventory) {
        int previous_rssi[2];
        ignore_display_name(saved);
        normalize_auto_power(saved);
        remove_port_vlan_matrix(saved);
        remove_port_vlan_matrix(request);
        bool saved_radio = uc_config_radio_rssi(saved, previous_rssi);
        bool requested_radio = uc_config_radio_rssi(request, rssi);
        if (!saved_radio || !requested_radio)
            fprintf(stderr, "UniCube Port 2 station management invalid (saved=%d requested=%d)\n",
                    saved_radio, requested_radio);
        else if (!(match = uc_config_scope_creation(saved, request)))
            fputs("UniCube Port 2 push has unrelated configuration changes\n", stderr);
    } else {
        fputs("UniCube Port 2 saved WLAN inventory unavailable or mismatched\n", stderr);
    }
    free(options);
    free(request);
    free(saved);
    return match;
}

static bool live_radio_rssi_matches(unsigned radio, int threshold)
{
    char path[48], expected[48], line[256];
    snprintf(path, sizeof(path), "/var/run/hostapd-phy%u.conf", radio);
    snprintf(expected, sizeof(expected), "rssi_reject_assoc_rssi=%d\n", threshold);
    FILE *input = fopen(path, "r");
    if (!input)
        return false;
    bool seen = false, matches = true;
    while (fgets(line, sizeof(line), input)) {
        if (!strncmp(line, "bss=", 4))
            break;
        if (strncmp(line, "rssi_reject_assoc_rssi=", sizeof("rssi_reject_assoc_rssi=") - 1))
            continue;
        if (seen || strcmp(line, expected))
            matches = false;
        seen = true;
    }
    bool ok = !ferror(input) && matches && (seen || !threshold);
    fclose(input);
    return ok;
}

static void trace_wlan_rate_fields(const char *config)
{
    static const char *const fields[] = {
        "beacon_rate", "minrate_data", "mgmt_rate", "minrate_cck_rates.status", "pureg"
    };
    for (const char *line = config; *line;) {
        size_t length = strcspn(line, "\n");
        unsigned row;
        int offset = 0;
        if (sscanf(line, "wireless.%u.%n", &row, &offset) == 1 && offset > 0) {
            for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); i++) {
                size_t key = strlen(fields[i]);
                size_t start = (size_t)offset + key + 1;
                if (length <= start || length - start > 7 ||
                    memcmp(line + offset, fields[i], key) || line[start - 1] != '=')
                    continue;
                size_t count = length - start;
                const char *value = line + start;
                if (strspn(value, "0123456789") == count ||
                    (count == 4 && !memcmp(value, "true", count)) ||
                    (count == 5 && !memcmp(value, "false", count)))
                    fprintf(stderr, "UniCube rate request wireless.%u.%s=%.*s\n",
                            row, fields[i], (int)count, value);
                break;
            }
        }
        line += length + (line[length] == '\n');
    }
}

static size_t plan_wlan_edits_with_live_rssi(const char *saved, const char *incoming,
                                            struct uc_wlan_change changes[UC_MAX_WLANS])
{
    size_t count = uc_wlan_plan_edits(saved, incoming, changes);
    if (count)
        return count;
    char *before = strdup(saved), *after = strdup(incoming);
    int previous[2], requested[2];
    bool old_valid = before && uc_config_radio_rssi(before, previous);
    bool new_valid = after && uc_config_radio_rssi(after, requested);
    bool live_match = new_valid && live_radio_rssi_matches(1, requested[0]) &&
        live_radio_rssi_matches(0, requested[1]);
    if (old_valid && live_match) {
        count = uc_wlan_plan_edits(before, after, changes);
        bool rates = false;
        for (size_t i = 0; i < count; i++)
            rates |= changes[i].beacon_rate_changed;
        if (!rates)
            count = 0;
    }
    if (!count && strstr(incoming, ".beacon_rate=")) {
        fprintf(stderr, "UniCube rate planning failed: saved station records=%d, requested=%d, live RSSI match=%d\n",
                old_valid, new_valid, live_match);
        trace_wlan_rate_fields(incoming);
    }
    free(before);
    free(after);
    return count;
}

static bool lock_delta_with_live_rssi(const char *before, const char *after,
                                     struct uc_lock_delta *delta);

static bool managed_wlan_edit(const char *baseline, const char *incoming, int pilot_pmf)
{
    struct uc_wlan_change changes[UC_MAX_WLANS];
    char *saved = read_baseline(WLAN_SNAPSHOT);
    if (saved && !wlan_snapshot_matches_inventory(baseline, saved)) {
        free(saved);
        saved = NULL;
    }
    char *locks = read_baseline(LOCK_SNAPSHOT);
    if (locks) {
        ignore_display_name(locks);
        normalize_auto_power(locks);
        struct uc_lock_delta delta;
        if (saved && lock_delta_with_live_rssi(saved, locks, &delta) &&
            live_wlan_acls_match(locks, pilot_pmf)) {
            free(saved);
            saved = locks;
            locks = NULL;
        }
    }
    struct uc_lock_delta reordered;
    bool restore_pilot = saved && pilot_pmf < 0 &&
        uc_lock_delta(saved, incoming, &reordered) &&
        !(reordered.added | reordered.removed);
    if (saved && pilot_pmf < 0 &&
        (restore_pilot || uc_config_scope_creation(saved, incoming)) &&
        scoped_helper("/usr/libexec/unicube-lab/management-dispatch.sh",
                      "--restore-wlan-options", NULL)) {
        char options[5][16] = {"1", "2", "1", "0", "auto"};
        for (unsigned pmf = 0; pmf <= 2; pmf++) {
            options[3][0] = (char)('0' + pmf);
            if (scoped_helper("/usr/libexec/unicube-lab/management-dispatch.sh",
                              "--health-wlan-options", options)) {
                pilot_pmf = (int)pmf;
                break;
            }
        }
    }
    if (saved && pilot_pmf >= 0) {
        size_t capacity = strlen(saved) + 256;
        char *expanded = realloc(saved, capacity);
        if (expanded) {
            saved = expanded;
            uc_wlan_reconcile_options(saved, capacity, incoming, legacy_options_ssid(),
                                      "wifi0", true, (unsigned)pilot_pmf, "2", true);
        }
    }
    struct uc_wlan_remove removals[UC_MAX_WLANS];
    size_t remove = 0;
    /* The lock snapshot may be newer than the WLAN snapshot. A removal
     * may use it only if the strict comparison and live survivor ACLs agree. */
    if (locks && saved && wlan_snapshot_matches_inventory(saved, locks)) {
        remove = uc_wlan_plan_remove(locks, incoming, removals);
        if (remove && !live_wlan_acls_match(incoming, pilot_pmf))
            remove = 0;
    }
    free(locks);
    if (!remove && saved && uc_config_scope(saved, incoming, NULL, 0, NULL) &&
        (!restore_pilot || live_wlan_acls_match(incoming, pilot_pmf))) {
        free(saved);
        return true;
    }
    if (!remove && saved && uc_lock_delta(saved, incoming, &reordered) &&
        !(reordered.added | reordered.removed) && live_wlan_acls_match(incoming, pilot_pmf)) {
        fprintf(stderr, "UniCube verified reordered WLAN ACLs against hostapd\n");
        free(saved);
        return true;
    }
    size_t count = remove ? 0 : plan_wlan_edits_with_live_rssi(saved ? saved : baseline, incoming, changes);
    struct uc_wlan_create creations[UC_MAX_WLANS];
    size_t create = count || remove ? 0 : uc_wlan_plan_create_checked(saved ? saved : baseline, incoming, creations, verify_live_wlan_rates);
    if (!remove && !count && !create && saved)
        remove = uc_wlan_plan_remove(saved, incoming, removals);
    if (!count && !create && !remove) {
        struct uc_lock_delta acl;
        const char *reference = saved ? saved : baseline;
        fprintf(stderr, "UniCube WLAN comparison: saved snapshot %s, pilot PMF %d, ACL-only delta %s\n",
                saved ? "available" : "unavailable", pilot_pmf,
                uc_lock_same_scope(reference, incoming) ? "yes" : "no");
        if (uc_lock_delta(reference, incoming, &acl))
            fprintf(stderr, "UniCube WLAN ACL row changes: add=%#x remove=%#x\n",
                    acl.added, acl.removed);
        bool same_effective_config = uc_config_scope_creation(reference, incoming);
        if (saved && same_effective_config && live_wlan_acls_match(incoming, pilot_pmf)) {
            fputs("UniCube verified equivalent WLAN configuration and live ACLs\n", stderr);
            free(saved);
            return true;
        }
    }
    free(saved);
    if (!count && !create && !remove) {
        struct uc_wlan_binding bindings[UC_MAX_WLANS];
        fprintf(stderr, "UniCube WLAN transaction did not produce a plan (%zu incoming bindings)\n",
                uc_wlan_bindings(incoming, bindings));
        return false;
    }

    char pending[] = WLAN_SNAPSHOT ".XXXXXX";
    int fd = mkstemp(pending);
    if (fd < 0)
        return false;
    FILE *file = fdopen(fd, "w");
    bool ok = file && fputs(incoming, file) >= 0 && !fflush(file) && !fsync(fd);
    if (file ? fclose(file) : close(fd))
        ok = false;
    if (ok && run_wlan_edit(changes, count, creations, create, removals, remove, pending, incoming)) {
        fprintf(stderr, "UniCube WLAN transaction applied: %zu created, %zu edited, %zu removed\n",
                create, count, remove);
        return true;
    }
    unlink(pending);
    return false;
}

static bool lock_delta_with_live_rssi(const char *before, const char *after,
                                     struct uc_lock_delta *delta)
{
    if (uc_lock_delta(before, after, delta))
        return true;
    char *old = strdup(before), *next = strdup(after);
    int previous[2], requested[2];
    bool ok = old && next && uc_config_radio_rssi(old, previous) &&
        uc_config_radio_rssi(next, requested) &&
        live_radio_rssi_matches(1, requested[0]) &&
        live_radio_rssi_matches(0, requested[1]) &&
        uc_lock_delta(old, next, delta);
    free(old);
    free(next);
    return ok;
}

/* Validate multicast preferences independently before comparing ACL scope. */
static bool lock_delta_with_multicast(const char *before, const char *after,
                                     struct uc_lock_delta *delta,
                                     int requested[UC_MAX_WLANS])
{
    struct uc_wlan_binding bindings[UC_MAX_WLANS];
    size_t count = uc_wlan_bindings(after, bindings);
    int previous[UC_MAX_WLANS];
    char *old = strdup(before), *next = strdup(after);
    bool ok = old && next &&
        uc_wlan_extract_multicast(old, bindings, count, previous) &&
        uc_wlan_extract_multicast(next, bindings, count, requested) &&
        lock_delta_with_live_rssi(old, next, delta);
    if (ok) {
        for (size_t i = 0; i < count; i++) {
            if (previous[i] == requested[i])
                requested[i] = -1;
            else if (requested[i] == -1)
                requested[i] = 0;
        }
    }
    free(old);
    free(next);
    return ok;
}

static bool apply_client_lock(struct session *s, const char *baseline, char *incoming)
{
    if (!access(LOCK_PENDING, F_OK))
        return false;
    char path[1024];
    int size = snprintf(path, sizeof(path), "%s.lock", baseline);
    if (size < 0 || (size_t)size >= sizeof(path))
        return false;
    char *base = read_baseline(path);
    if (!base) {
        size = snprintf(path, sizeof(path), "%s.five", baseline);
        if (size < 0 || (size_t)size >= sizeof(path))
            return false;
        base = read_baseline(path);
    }
    if (!base)
        return false;
    ignore_display_name(base);
    normalize_auto_power(base);
    normalize_auto_power(incoming);
    char *previous = s->lock_applied ? strdup(s->lock_applied) : NULL;
    if (previous)
        normalize_auto_power(previous);
    struct uc_lock_delta delta;
    int multicast[UC_MAX_WLANS];
    for (size_t i = 0; i < UC_MAX_WLANS; i++) multicast[i] = -1;
    char *wlan = read_baseline(WLAN_SNAPSHOT);
    if (wlan) {
        ignore_display_name(wlan);
        normalize_auto_power(wlan);
    }
    bool valid = previous ? lock_delta_with_live_rssi(previous, incoming, &delta) :
        (!s->lock_applied && lock_delta_with_live_rssi(base, incoming, &delta));
    /* A stale lock snapshot can predate WLAN edits. Only add verifiable
     * entries when falling back to the WLAN snapshot, preserving old locks. */
    if (!valid && wlan)
        valid = lock_delta_with_live_rssi(wlan, incoming, &delta) &&
            ((delta.added && !delta.removed) || live_wlan_acls_match(wlan, 2));
    if (!valid && previous)
        valid = lock_delta_with_multicast(previous, incoming, &delta, multicast) &&
                live_wlan_acls_match(previous, 2);
    if (!valid && wlan)
        valid = lock_delta_with_multicast(wlan, incoming, &delta, multicast) &&
                live_wlan_acls_match(wlan, 2);
    free(wlan);
    free(previous);
    free(base);
    if (!valid || !scoped_helper("/usr/libexec/unicube-lab/attest-five-wlans.sh",
                                 "--attest-lock-wlans", NULL))
        return false;
    bool multicast_changed = false;
    for (size_t i = 0; i < UC_MAX_WLANS; i++)
        multicast_changed |= multicast[i] >= 0;
    if (!multicast_changed && !(delta.added | delta.removed))
        return !s->lock_applied || save_lock_snapshot(s->lock_applied);
    struct uc_wlan_binding bindings[UC_MAX_WLANS];
    size_t binding_count = uc_wlan_bindings(incoming, bindings);
    char interfaces[8][16];
    char *args[3 + 3 * UC_LOCK_CHANGES] = {"/usr/libexec/unicube-lab/lock-ap-state.sh", "batch"};
    size_t count = 2;
    for (unsigned i = 0; i < 8; i++) {
        unsigned bit = 1u << i;
        if (!((delta.added | delta.removed) & bit))
            continue;
        const struct uc_wlan_binding *binding = NULL;
        for (size_t j = 0; j < binding_count; j++)
            if (!strcmp(bindings[j].name, delta.devices[i]))
                binding = &bindings[j];
        if (!binding)
            return false;
        if (!lock_interface(binding, interfaces[i])) {
            if (binding->five_ghz || strcmp(binding->ssid, legacy_options_ssid()) ||
                access("/sys/class/net/br-lan/brif/uc-test1", F_OK))
                return false;
            strcpy(interfaces[i], "uc-test1");
        }
    }
    for (size_t i = 0; i < delta.count; i++) {
        struct uc_lock_change *change = &delta.changes[i];
        args[count++] = interfaces[change->row - 1];
        args[count++] = change->add ? "add" : "remove";
        args[count++] = change->mac;
    }
    if (multicast_changed) {
        FILE *plan = tmpfile();
        if (!plan)
            return false;
        bool ok = true;
        for (size_t i = 0; i < binding_count && ok; i++) {
            char iface[16];
            if (multicast[i] < 0)
                continue;
            ok = lock_interface(&bindings[i], iface) &&
                 fprintf(plan, "multicast %s %d\n", iface, multicast[i]) > 0;
        }
        for (size_t i = 2; i < count && ok; i += 3)
            ok = fprintf(plan, "lock %s %s %s\n", args[i], args[i+1], args[i+2]) > 0;
        char pending[] = WLAN_SNAPSHOT ".XXXXXX";
        int fd = ok ? mkstemp(pending) : -1;
        FILE *snapshot = fd >= 0 ? fdopen(fd, "w") : NULL;
        ok = snapshot && fputs(incoming, snapshot) >= 0 &&
             !fflush(snapshot) && !fsync(fd) && !fflush(plan) && !fseek(plan, 0, SEEK_SET);
        if (snapshot ? fclose(snapshot) : fd >= 0 && close(fd))
            ok = false;
        pid_t child = ok ? fork() : -1;
        if (!child) {
            if (dup2(fileno(plan), STDIN_FILENO) >= 0)
                execl("/bin/sh", "sh", "/usr/libexec/unicube-lab/wlan-edit-apply.sh",
                      "multicast", pending, (char *)NULL);
            _exit(127);
        }
        fclose(plan);
        int status;
        pid_t result = child;
        if (child > 0)
            do { result = waitpid(child, &status, 0); } while (result < 0 && errno == EINTR);
        if (fd >= 0)
            unlink(pending);
        if (child <= 0 || result != child || !WIFEXITED(status) || WEXITSTATUS(status) ||
            !live_wlan_acls_match(incoming, 2) || !save_lock_snapshot(incoming))
            return false;
        free(s->lock_applied);
        s->lock_applied = strdup(incoming);
        fprintf(stderr, "UniCube multicast and client locks verified (%zu ACL changes)\n", delta.count);
        return true;
    }
    size_t clients = 0;
    for (size_t i = 0; i < delta.count; i++) {
        size_t j = 0;
        while (j < i && strcmp(delta.changes[i].mac, delta.changes[j].mac))
            j++;
        clients += i == j;
    }
    fprintf(stderr, "UniCube Lock to AP batch: %zu clients, %zu changes\n",
            clients, delta.count);
    char *saved = strdup(incoming);
    if (!saved)
        return false;
    int pending = open(LOCK_PENDING, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (pending < 0) {
        free(saved);
        return false;
    }
    close(pending);
    sync();
    pid_t child = fork();
    if (!child) {
        execv(args[0], args);
        _exit(127);
    }
    int status;
    pid_t result = child;
    if (child > 0)
        do { result = waitpid(child, &status, 0); } while (result < 0 && errno == EINTR);
    if (child < 0 || result != child || !WIFEXITED(status) || WEXITSTATUS(status)) {
        free(saved);
        return false;
    }
    free(s->lock_applied);
    s->lock_applied = saved;
    if (!save_lock_snapshot(saved))
        return false;
    sync();
    return !unlink(LOCK_PENDING);
}

/* Key-only pushes leave the verified WLAN and network inventory unchanged. */
static void remove_ssh_key_rows(char *config)
{
    static const char prefix[] = "sshd.auth.key.";
    char *out = config;
    for (char *line = config; *line;) {
        size_t length = strcspn(line, "\n");
        length += line[length] == '\n';
        if (length < sizeof(prefix) - 1 || memcmp(line, prefix, sizeof(prefix) - 1)) {
            memmove(out, line, length);
            out += length;
        }
        line += length;
    }
    *out = '\0';
}

static bool controller_ssh_keys_enabled(void)
{
    struct stat marker;
    return lstat("/etc/unicube/disable-controller-ssh-keys", &marker) < 0 &&
           errno == ENOENT;
}

static bool ssh_key_only_scope(const char *baseline, const char *config)
{
    char *previous = read_baseline(WLAN_SNAPSHOT);
    if (!previous)
        previous = strdup(baseline);
    char *incoming = strdup(config);
    bool match = false;
    if (previous && incoming) {
        remove_ssh_key_rows(previous);
        remove_ssh_key_rows(incoming);
        ignore_display_name(previous);
        ignore_display_name(incoming);
        normalize_auto_power(previous);
        normalize_auto_power(incoming);
        match = uc_config_scope(previous, incoming, NULL, 0, NULL);
    }
    free(incoming);
    free(previous);
    return match;
}

static unsigned apply_reply(struct session *s, const char *path, bool enroll,
                            const char *preview, const char *rename_to, const char *helper,
                            const char *baseline, bool attest, bool five_ghz,
                            bool *pilot_passed, bool *reboot_requested)
{
    struct json_tokener *tok = json_tokener_new_ex(16);
    if (!tok)
        return 15;
    json_tokener_set_flags(tok, JSON_TOKENER_STRICT);
    struct json_object *root = json_tokener_parse_ex(
        tok, (const char *)wire.plain, (int)strlen((const char *)wire.plain) + 1);
    bool valid = json_tokener_get_error(tok) == json_tokener_success &&
                 json_object_is_type(root, json_type_object);
    json_tokener_free(tok);
    unsigned delay = 15;
    if (!valid)
        goto done;

    const char *type = field(root, "_type");
    if (!strcmp(type, "reboot") ||
        (!strcmp(type, "cmd") && !strcmp(field(root, "cmd"), "reboot"))) {
        *reboot_requested = s->adopted && s->gcm;
        goto done;
    }
    const char *command = !strcmp(type, "cmd") ? field(root, "cmd") : type;
    if (!strcmp(command, "upgrade") || !strcmp(command, "upgrade2")) {
        const char *version = field(root, "version");
        char inferred[32];
        if (!strcmp(version, "unknown")) {
            const char *filename = strrchr(field(root, "url"), '/');
            const char *model = filename ? strstr(filename + 1, "-U7IW-") : NULL;
            if (model) {
                const char *start = model + sizeof("-U7IW-") - 1;
                size_t length = strspn(start, "0123456789.");
                const char *suffix = start + length;
                size_t end = strcspn(suffix, "?#");
                if (length < sizeof(inferred) && end > 5 && *suffix == '-' &&
                    !memcmp(suffix + end - 4, ".bin", 4)) {
                    memcpy(inferred, start, length);
                    inferred[length] = 0;
                    version = inferred;
                }
            }
        }
        if (*version == 'v')
            version++;
        if (s->adopted && s->gcm && firmware_version(version) &&
            strcmp(version, s->compatibility_version)) {
            struct session next = *s;
            strcpy(next.compatibility_version, version);
            if (!save_state(path, &next)) {
                next.compatibility_restart = monotonic_seconds();
                *s = next;
                fprintf(stderr, "UniCube recorded controller compatibility version %s; firmware unchanged\n",
                        version);
            } else {
                fputs("UniCube could not save controller compatibility version\n", stderr);
            }
        }
        goto done;
    }
    const char *mgmt = field(root, "mgmt_cfg");
    char value[64];
    if (!s->adopted && enroll && !strcmp(type, "setparam") &&
        setting(mgmt, "authkey", value, sizeof(value)) &&
        strcasecmp(value, FACTORY_KEY)) {
        struct session next = *s;
        if (hex_decode(value, next.key, sizeof(next.key), false)) {
            next.adopted = true;
            next.gcm = setting(mgmt, "use_aes_gcm", value, sizeof(value)) &&
                       !strcmp(value, "true");
            if (!save_state(path, &next)) {
                *s = next;
                fputs("UniCube stored the controller key\n", stderr);
                delay = 2;
            } else {
                fputs("UniCube could not save adoption state\n", stderr);
            }
        }
    } else if (s->adopted && s->gcm && !strcmp(type, "setparam")) {
        struct json_object *system_cfg;
        if (json_object_object_get_ex(root, "system_cfg", &system_cfg)) {
            const char *config = field(root, "system_cfg");
            if (!access("/etc/unicube/trace-radius-fields", F_OK))
                trace_radius_fields(config);
            s->binding_count = uc_wlan_bindings(config, s->bindings);
            if (baseline) {
                char *before = read_baseline(baseline);
                char old[33], key[65], version[64];
                if (attest && before && *config && uc_aircube_ac() &&
                    controller_ssh_keys_enabled() &&
                    managed_version(root, mgmt, baseline, version) &&
                    ssh_key_only_scope(before, config)) {
                    *pilot_passed = scoped_helper(helper, "--attest-lock-wlans", NULL) &&
                        !uc_ssh_keys_apply(config, "/etc/dropbear/authorized_keys");
                    if (*pilot_passed)
                        memcpy(s->cfgversion, version, 17);
                    fprintf(stderr, "UniCube controller SSH keys %s\n",
                            *pilot_passed ? "verified" : "rejected or failed");
                } else if (attest) {
                    const char *name = preview;
                    const char *radio = five_ghz ? "wifi1" : "wifi0";
                    const char *method = five_ghz ? "--attest-5ghz" : "--attest";
                    const char *second = NULL;
                    char *comparison = strdup(config);
                    if (comparison) {
                        ignore_display_name(comparison);
                        normalize_auto_power(comparison);
                    }
                    char static_address[5][16], radio_values[5][16] = {{0}};
                    bool radio5 = false, test_wlan = false;
                    char pilot_ssid[33] = {0}, port_profile[82];
                    bool dynamic_static = false;
                    bool lock_restore = false;
                    *pilot_passed = before && managed_version(root, mgmt, baseline, version);
                    if (*pilot_passed && !five_ghz && comparison && uc_aircube_ac()) {
                        struct uc_port_profiles profiles;
                        enum uc_port2_vlan99 vlan = uc_port_profiles_request(comparison, &profiles);
                        bool active = !access("/etc/unicube/port-profiles", F_OK);
                        int rssi[2];
                        if (vlan == UC_PORT2_VLAN_INVALID) {
                            fputs("UniCube LAN port VLAN matrix rejected\n", stderr);
                            *pilot_passed = false;
                        } else if ((active || vlan == UC_PORT2_VLAN_TAGGED ||
                                    (vlan == UC_PORT2_VLAN_DEFAULT &&
                                     strstr(comparison, "switch.vlan."))) &&
                                   port_vlan_scope(baseline, comparison, rssi)) {
                            format_port_profiles(&profiles, port_profile);
                            snprintf(radio_values[0], sizeof(radio_values[0]), "%d", rssi[1]);
                            snprintf(radio_values[1], sizeof(radio_values[1]), "%d", rssi[0]);
                            second = "--management-port-profiles";
                        } else if (active || vlan == UC_PORT2_VLAN_TAGGED)
                            *pilot_passed = false;
                    }
                    if (*pilot_passed && !second && !five_ghz && comparison &&
                        managed_wlan_missing(comparison)) {
                        char path[1024];
                        int n = snprintf(path, sizeof(path), "%s.wlan-options", baseline);
                        char *approved = n > 0 && (size_t)n < sizeof(path) ? read_baseline(path) : NULL;
                        *pilot_passed = false;
                        if (approved && scoped_helper(helper, "--attest-wlans", NULL)) {
                            ignore_display_name(approved);
                            normalize_auto_power(approved);
                            if (managed_wlan_edit(approved, comparison, -1)) {
                                second = "--attest-lock-wlans";
                                *pilot_passed = true;
                            }
                        }
                        free(approved);
                    }
                    if (*pilot_passed && !five_ghz && !second) {
                        static const struct { const char *suffix, *method; } profiles[] = {
                            {".second", "--ensure-second"},
                            {".second-sae", "--ensure-second-sae"},
                            {".second-mixed", "--ensure-second-mixed"},
                            {".management-static", "--management-static"},
                            {".management-dhcp", "--management-dhcp"},
                            {".radio40", "--management-radio40"},
                            {".power12", "--management-power12"},
                            {".channel44", "--management-channel44"},
                            {".channel-auto", "--management-channel-auto"},
                            {".channel6", "--management-channel6"},
                            {".five", "--management-remove-vlan99"},
                        };
                        for (size_t i = 0; i < sizeof(profiles) / sizeof(*profiles); i++) {
                            char path[1024];
                            int length = snprintf(path, sizeof(path), "%s%s", baseline, profiles[i].suffix);
                            char *approved = length > 0 && (size_t)length < sizeof(path) ?
                                             read_baseline(path) : NULL;
                            bool match = approved && !strcmp(approved, config);
                            if (approved && comparison &&
                                !strncmp(profiles[i].method, "--management-", 13)) {
                                ignore_display_name(approved);
                                normalize_auto_power(approved);
                                match = !strcmp(approved, comparison);
                                if (!strcmp(profiles[i].suffix, ".channel-auto") ||
                                    !strcmp(profiles[i].suffix, ".channel6")) {
                                    radio5 = radio5_values(approved, comparison, radio_values);
                                    if (radio5) {
                                        second = "--management-radio5";
                                        free(approved);
                                        break;
                                    }
                                }
                                if (!strcmp(profiles[i].suffix, ".channel6")) {
                                    second = channel24_method(approved, comparison);
                                    if (second) {
                                        free(approved);
                                        break;
                                    }
                                }
                            }
                            /* During the opt-in test, handle an exact static
                             * baseline as an unlock only with tracked ACLs. */
                            if (match && s->lock_applied && !strcmp(profiles[i].suffix, ".management-static")) {
                                lock_restore = true;
                                free(approved);
                                break;
                            }
                            if (approved && !match && !strcmp(profiles[i].suffix, ".management-static")) {
                                dynamic_static = comparison && static_values(approved, comparison, static_address);
                                match = dynamic_static;
                            }
                            free(approved);
                            if (match) {
                                second = profiles[i].method;
                                break;
                            }
                        }
                    }
                    if (*pilot_passed && !five_ghz && comparison && !second) {
                        char path[1024];
                        int n = snprintf(path, sizeof(path), "%s.wlan-options", baseline);
                        char *approved = n > 0 && (size_t)n < sizeof(path) ? read_baseline(path) : NULL;
                        if (approved) {
                            ignore_display_name(approved);
                            normalize_auto_power(approved);
                            char raw[11][16], pilot[5][16];
                            if (uc_wlan_option_scope(approved, comparison, legacy_options_ssid(),
                                                     radio_keys, 5, raw, pilot) &&
                                radio_values_valid(raw + 6) &&
                                scoped_helper(helper, "--health-wlan-options", pilot)) {
                                memcpy(radio_values, raw + 6, sizeof(radio_values));
                                radio5 = true;
                                second = "--management-radio5";
                            }
                            test_wlan = !radio5 && uc_wlan_pilot_edit(approved, comparison,
                                                            legacy_options_ssid(), pilot_ssid,
                                                            radio_values);
                            if (test_wlan)
                                second = "--management-wlan-options";
                            if (!second && scoped_helper(helper, "--attest-wlans", NULL)) {
                                char live_options[5][16] = {"1", "2", "1", "1", "auto"};
                                int pilot_pmf = -1;
                                for (unsigned pmf = 0; pmf <= 2; pmf++) {
                                    live_options[3][0] = (char)('0' + pmf);
                                    if (!scoped_helper(helper, "--health-wlan-options", live_options))
                                        continue;
                                    pilot_pmf = (int)pmf;
                                    size_t capacity = strlen(approved) + 256;
                                    char *expanded = realloc(approved, capacity);
                                    if (expanded) {
                                        approved = expanded;
                                        uc_wlan_reconcile_options(approved, capacity, comparison,
                                                                   legacy_options_ssid(), "wifi0", true, pmf,
                                                                   live_options[1], true);
                                    }
                                    break;
                                }
                                char *saved_radio = read_baseline(WLAN_SNAPSHOT);
                                char *requested_radio = saved_radio ? strdup(comparison) : NULL;
                                int old_rssi[2], new_rssi[2];
                                if (requested_radio) {
                                    ignore_display_name(saved_radio);
                                    normalize_auto_power(saved_radio);
                                    if (uc_config_radio_rssi(saved_radio, old_rssi) &&
                                        uc_config_radio_rssi(requested_radio, new_rssi) &&
                                        (radio5_values(saved_radio, requested_radio, radio_values) ||
                                         (uc_config_scope_creation(saved_radio, requested_radio) &&
                                          radio5_values(requested_radio, requested_radio, radio_values))) &&
                                        live_wlan_acls_match(comparison, pilot_pmf)) {
                                        snprintf(pilot_ssid, sizeof(pilot_ssid), "%d:%d", new_rssi[1], new_rssi[0]);
                                        second = "--management-radio5";
                                        radio5 = true;
                                    }
                                }
                                free(requested_radio);
                                free(saved_radio);
                                if (!second && managed_wlan_edit(approved, comparison, pilot_pmf))
                                    second = "--attest-lock-wlans";
                            }
                            free(approved);
                        }
                    }
                    if (comparison && !second) {
                        strcpy(comparison, config);
                        ignore_display_name(comparison);
                    }
                    if (*pilot_passed && !five_ghz && comparison &&
                        !second &&
                        apply_client_lock(s, baseline, comparison))
                        second = "--attest-lock-wlans";
                    if (lock_restore && !second)
                        *pilot_passed = false;
                    free(comparison);
                    bool five = second && (!strcmp(second, "--attest-lock-wlans") ||
                                           !strncmp(second, "--management-", 13));
                    if (five) {
                        bool ports = !strcmp(second, "--management-port-profiles");
                        name = "";
                        *pilot_passed = scoped_helper_name(helper,
                            dynamic_static ? "--management-static-values" :
                            !strcmp(second, "--management-remove-vlan99") ? "--remove-vlan99" : second,
                            dynamic_static ? static_address : (radio5 || test_wlan || ports) ? radio_values : NULL,
                            ports ? port_profile : (test_wlan || *pilot_ssid) ? pilot_ssid : NULL);
                    } else if (second) {
                        if (rename_to)
                            name = rename_to;
                        *pilot_passed = uc_wlan_key(config, name, radio, key) &&
                                        pilot_apply(helper, name, key, NULL, second);
                    } else if (*pilot_passed && !strcmp(before, config)) {
                        *pilot_passed = uc_wlan_key(config, name, radio, key) &&
                                        pilot_apply(helper, name, key, NULL, method);
                    } else if (*pilot_passed && !five_ghz) {
                        if (rename_to)
                            name = rename_to;
                        *pilot_passed = uc_wlan_rename(before, config, name, old, key) &&
                                        (pilot_apply(helper, name, key, NULL, method) ||
                                         pilot_apply(helper, name, key, old, "--rename"));
                    } else {
                        *pilot_passed = false;
                    }
                    if (second && !strcmp(second, "--management-port-profiles"))
                        fprintf(stderr, "UniCube LAN port switch transaction %s for tagged profile %s\n",
                                *pilot_passed ? "verified" : "failed", port_profile);
                    if (*pilot_passed) {
                        s->managed_second = second;
                        if (radio5 || test_wlan)
                            memcpy(s->managed_radio, radio_values, sizeof(radio_values));
                        strcpy(s->managed_pilot_ssid, pilot_ssid);
                        memcpy(s->cfgversion, version, 17);
                        strcpy(s->managed_name, name);
                        strcpy(s->managed_key, five ? "" : key);
                        if (!uc_wlan_identity(config, name, radio, s->managed_devname,
                                              s->managed_id))
                            s->managed_devname[0] = '\0';
                    }
                    fprintf(stderr, "UniCube scoped configuration %s\n",
                            *pilot_passed ? "verified" : "rejected or failed");
                } else {
                    *pilot_passed = before && uc_wlan_rename(before, config, preview, old, key) &&
                                    (!helper || pilot_apply(helper, preview, key, old, NULL));
                    fprintf(stderr, "UniCube WLAN rename %s\n",
                            *pilot_passed ? (helper ? "applied" : "validated") : "rejected or failed");
                }
                free(before);
            } else if (helper) {
                char key[65], version[64];
                const char *config = field(root, "system_cfg");
                *pilot_passed = (!attest || (uc_wlan_scope(config) &&
                                            scoped_version(root, mgmt, version))) &&
                                uc_wlan_key(config, preview, "wifi0", key) &&
                                pilot_apply(helper, preview, key, NULL, attest ? "--attest" : NULL);
                if (attest && *pilot_passed)
                    memcpy(s->cfgversion, version, 17);
                fprintf(stderr, "UniCube isolated WLAN %s %s\n",
                        attest ? "acknowledgment" : "pilot",
                        *pilot_passed ? "verified" : "rejected or failed");
            } else if (preview) {
                bool valid_wlan = uc_wlan_preview(field(root, "system_cfg"), preview, "wifi0");
                fprintf(stderr, "UniCube WLAN preview %s\n",
                        valid_wlan ? "accepted (WPA2/CCMP, wifi0)" : "rejected");
            } else {
                fputs("UniCube received a system configuration; apply is unavailable\n", stderr);
            }
        }
        if (setting(mgmt, "led_enabled", value, sizeof(value))) {
            if (!strcmp(value, "true") || !strcmp(value, "1"))
                s->led_enabled = true;
            if (!strcmp(value, "false") || !strcmp(value, "0"))
                s->led_enabled = false;
        }
    } else if (s->adopted && s->gcm && !strcmp(type, "cmd")) {
        const char *cmd = field(root, "cmd");
        if (!strcmp(cmd, "locate") || !strcmp(cmd, "set-locate") ||
            !strcmp(cmd, "locate-on"))
            s->locate_until = monotonic_seconds() + 120;
        if (!strcmp(cmd, "unset-locate") || !strcmp(cmd, "stop-locate") ||
            !strcmp(cmd, "locate-off"))
            s->locate_until = 0;
    } else if (!strcmp(type, "noop")) {
        struct json_object *interval;
        if (json_object_object_get_ex(root, "interval", &interval) &&
            json_object_is_type(interval, json_type_int)) {
            int n = json_object_get_int(interval);
            if (n >= 5 && n <= 30)
                delay = (unsigned)n;
        }
    }

done:
    json_object_put(root);
    return delay;
}

static bool write_led(const char *name, const char *value)
{
    char path[128];
    snprintf(path, sizeof(path), "%s/%s", AIR_CUBE_LED, name);
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    size_t length = strlen(value);
    bool written = write(fd, value, length) == (ssize_t)length;
    close(fd);
    return written;
}

static int update_led(const struct session *s, int previous)
{
    int mode = !s->led_enabled ? 0 :
               s->locate_until > monotonic_seconds() ? 2 : s->adopted ? 1 : 0;
    if (mode == previous)
        return previous;
    FILE *input = fopen(AIR_CUBE_LED "/max_brightness", "r");
    if (!input)
        return previous;
    unsigned maximum = 0;
    int rc = fscanf(input, "%u", &maximum);
    fclose(input);
    if (rc != 1 || !maximum)
        return previous;
    char value[24];
    snprintf(value, sizeof(value), "%u\n", mode ? maximum : 0);
    if (!write_led("trigger", "none\n") || !write_led("brightness", value))
        return previous;
    if (mode == 2 && !write_led("trigger", "timer\n"))
        return previous;
    return mode;
}

static void add_stats(struct json_object *root)
{
    uint64_t total = 0, available = 0;
    FILE *fp = fopen("/proc/meminfo", "r");
    if (fp) {
        char line[128];
        while (fgets(line, sizeof(line), fp)) {
            if (sscanf(line, "MemTotal: %" SCNu64, &total) == 1)
                continue;
            if (sscanf(line, "MemAvailable: %" SCNu64, &available) == 1)
                break;
        }
        fclose(fp);
    }
    struct json_object *stats = json_object_new_object();
    if (!stats)
        return;
    if (total && available && available <= total) {
        json_object_object_add(stats, "mem_total", json_object_new_uint64(total * 1024));
        json_object_object_add(stats, "mem_used",
                               json_object_new_uint64((total - available) * 1024));
        json_object_object_add(stats, "mem_available",
                               json_object_new_uint64(available * 1024));
    }
    fp = fopen("/proc/loadavg", "r");
    if (fp) {
        char one[16], five[16], fifteen[16];
        if (fscanf(fp, "%15s %15s %15s", one, five, fifteen) == 3) {
            json_object_object_add(stats, "loadavg_1", json_object_new_string(one));
            json_object_object_add(stats, "loadavg_5", json_object_new_string(five));
            json_object_object_add(stats, "loadavg_15", json_object_new_string(fifteen));
        }
        fclose(fp);
    }
    json_object_object_add(root, "sys_stats", stats);
}

static struct json_object *payload(const struct session *s, const char *mac,
                                   const unsigned char raw_mac[6],
                                   const char *ip, const char *controller,
                                   unsigned port, bool lab_radios, bool aircube,
                                   bool ethernet, bool radio_stats, bool five_ghz)
{
    struct json_object *root = json_object_new_object();
    if (!root)
        return NULL;
    char url[96], serial[13], host[64] = "UniCube";
    snprintf(url, sizeof(url), "http://%s:%u/inform", controller, port);
    hex_encode(raw_mac, 6, serial);
    for (char *c = serial; *c; c++)
        *c = (char)toupper((unsigned char)*c);
    if (!gethostname(host, sizeof(host)))
        host[sizeof(host) - 1] = 0;
    else
        strcpy(host, "UniCube");
    json_object_object_add(root, "mac", json_object_new_string(mac));
    json_object_object_add(root, "serial", json_object_new_string(serial));
    json_object_object_add(root, "type", json_object_new_string("uap"));
    json_object_object_add(root, "model", json_object_new_string(aircube ? "U7IW" : "U7PG2"));
    json_object_object_add(root, "version", json_object_new_string(s->compatibility_version[0] ?
                                              s->compatibility_version : "6.8.2.15592"));
    json_object_object_add(root, "hostname", json_object_new_string(host));
    json_object_object_add(root, "ip", json_object_new_string(ip));
    json_object_object_add(root, "inform_ip", json_object_new_string(controller));
    json_object_object_add(root, "inform_url", json_object_new_string(url));
    json_object_object_add(root, "cfgversion", json_object_new_string(s->cfgversion));
    json_object_object_add(root, "time", json_object_new_int64(time(NULL)));
    json_object_object_add(root, "uptime", json_object_new_int64(monotonic_seconds() - s->compatibility_restart));
    json_object_object_add(root, "default", json_object_new_boolean(!s->adopted));
    json_object_object_add(root, "_default_key", json_object_new_boolean(!s->adopted));
    json_object_object_add(root, "state", json_object_new_int(s->adopted ? 4 : 1));
    /* The AirCube has a Qualcomm Atheros switch. UniFi uses this capability
     * to include operational link data in the Port Manager port table. */
    json_object_object_add(root, "fw_caps", json_object_new_int(aircube && ethernet ? 3 | (1 << 4) | (1 << 8) : 3));
    if (aircube)
        json_object_object_add(root, "wifi_caps", json_object_new_int((1 << 17) |
            (access(LOCK_PENDING, F_OK) ? (1 << 24) : 0)));
    json_object_object_add(root, "x_aes_gcm", json_object_new_boolean(s->gcm));
    json_object_object_add(root, "locating",
                           json_object_new_boolean(s->locate_until > monotonic_seconds()));
    char key[33];
    hex_encode(s->key, sizeof(s->key), key);
    json_object_object_add(root, "x_authkey", json_object_new_string(key));
    if (lab_radios)
        json_object_object_add(root, "radio_table", json_tokener_parse("[{\"name\": \"wifi0\", \"radio\": \"ng\", \"channel\": 1, \"ht\": \"20\", \"min_txpower\": 5, \"max_txpower\": 22, \"nss\": 2, \"tx_power_mode\": \"auto\", \"radio_caps\": 0, \"antenna_gain\": 3, \"builtin_antenna\": true, \"builtin_ant_gain\": 3}, {\"name\": \"wifi1\", \"radio\": \"na\", \"channel\": 36, \"ht\": \"80\", \"min_txpower\": 5, \"max_txpower\": 22, \"nss\": 2, \"tx_power_mode\": \"auto\", \"radio_caps\": 0, \"antenna_gain\": 3, \"builtin_antenna\": true, \"builtin_ant_gain\": 3}]"));
    if (aircube && ethernet)
        uc_lab_switch(root, mac, ip);
    if (aircube && radio_stats && s->adopted && s->gcm)
        uc_radio_stats(root, s->managed_name, s->managed_devname, s->managed_id,
                       five_ghz, s->bindings, s->binding_count);
    /* The AirCube supports SAE on both radios. */
    struct json_object *radios;
    if (aircube && json_object_object_get_ex(root, "radio_table", &radios)) {
        for (size_t i = 0; i < json_object_array_length(radios); i++) {
            struct json_object *row = json_object_array_get_idx(radios, i);
            if (!strcmp(field(row, "name"), "wifi0") || !strcmp(field(row, "name"), "wifi1"))
                json_object_object_add(row, "radio_caps2", json_object_new_int(1));
        }
    }
    add_stats(root);
    uc_system_stats(root);
    return root;
}

int main(int argc, char **argv)
{
    bool enroll = false, led = false, once = false, lab_radios = false, ethernet = false;
    const char *preview = NULL, *helper = NULL, *reboot = NULL, *baseline = NULL;
    const char *rename_to = NULL;
    bool attest = false, radio_stats = false, five_ghz = false;
    int opt;
    while ((opt = getopt(argc, argv, "BelnrRtp:a:c:b:d:N:")) != -1) {
        switch (opt) {
        case 'B': five_ghz = true; break;
        case 'e': enroll = true; break;
        case 'l': led = true; break;
        case 'n': once = true; break;
        case 'R': radio_stats = true; break;
        case 'r': lab_radios = true; break;
        case 't': ethernet = true; break;
        case 'b': reboot = optarg; break;
        case 'd': baseline = optarg; break;
        case 'p': preview = optarg; break;
        case 'N': rename_to = optarg; break;
        case 'a': if (helper) return 2; helper = optarg; break;
        case 'c': if (helper) return 2; helper = optarg; attest = true; break;
        default: return 2;
        }
    }
    bool managed = !once && attest && helper && baseline;
    if ((five_ghz && (!managed || rename_to || reboot)) || argc - optind != 5 || (preview && !uc_lab_ssid(preview)) ||
        (helper && ((!once && !(attest && baseline)) || !preview || enroll ||
                    helper[0] != '/')) ||
        (baseline && ((!once && !attest) || !preview || enroll ||
                      baseline[0] != '/')) ||
        (rename_to && (!baseline || !attest || !uc_lab_ssid(rename_to) ||
                       !strcmp(preview, rename_to))) ||
        (reboot && (!(managed || (once && !helper && !baseline)) ||
                    enroll || led || reboot[0] != '/'))) {
        fputs("usage: unicube [-B] [-e] [-l] [-n] [-r] [-R] [-t] [-p SSID [-d /baseline] [-N NEW_SSID] [-a /lab/helper | -c /lab/helper]] [-b /lab/reboot] CONTROLLER_IP PORT AP_IP AP_MAC STATE_FILE\n", stderr);
        return 2;
    }
    char **arg = argv + optind;
    struct sockaddr_in peer = { .sin_family = AF_INET };
    struct in_addr local;
    unsigned char mac[6];
    char *end;
    unsigned long port = strtoul(arg[1], &end, 10);
    if (!port || port > 65535 || *end || !hex_decode(arg[3], mac, 6, true) ||
        mac[0] & 1 || !memcmp(mac, (unsigned char[6]){0}, 6) ||
        inet_pton(AF_INET, arg[0], &peer.sin_addr) != 1 ||
        inet_pton(AF_INET, arg[2], &local) != 1) {
        fputs("UniCube requires IPv4 addresses, a valid port and a unicast MAC\n", stderr);
        return 2;
    }
    peer.sin_port = htons((uint16_t)port);
    char mac_text[18];
    snprintf(mac_text, sizeof(mac_text), "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    struct session s = { .led_enabled = true, .cfgversion = "0" };
    hex_decode(FACTORY_KEY, s.key, sizeof(s.key), false);
    if (load_state(arg[4], &s)) {
        fputs("UniCube could not read private adoption state\n", stderr);
        return 1;
    }
    if (attest && baseline && access(LOCK_PENDING, F_OK)) {
        if ((!access("/etc/unicube/client-locks", F_OK) &&
             !scoped_helper("/usr/libexec/unicube-lab/attest-five-wlans.sh",
                            "--attest-lock-wlans", NULL)) ||
            !scoped_helper("/usr/libexec/unicube-lab/lock-ap-state.sh", "replay", NULL))
            return 1;
        s.lock_applied = read_baseline(LOCK_SNAPSHOT);
    }
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    signal(SIGPIPE, SIG_IGN);

    int led_mode = -1, result = 0, previous_status = 0;
    bool sending_ack = false;
    bool aircube = uc_aircube_ac();
    while (!stopping) {
        const char *health_method = s.managed_second ? s.managed_second :
                                    five_ghz ? "--attest-5ghz" : "--attest";
        if ((*s.managed_name || s.managed_second) &&
            !((!strcmp(health_method, "--attest-lock-wlans") ||
               !strncmp(health_method, "--management-", 13)) ? scoped_helper_name(helper, !strcmp(health_method, "--management-radio5") ?
                                             "--health-radio5" : !strcmp(health_method, "--management-port-profiles") ?
                                             "--health-port-profiles" : !strcmp(health_method, "--management-wlan-options") ?
                                             "--health-wlan-options" : !strcmp(health_method, "--management-radio40") ?
                                             "--health-radio40" : !strcmp(health_method, "--management-power12") ?
                                             "--health-power12" : !strcmp(health_method, "--management-channel44") ?
                                             "--health-channel44" : !strcmp(health_method, "--management-channel6") ?
                                             "--health-channel6" : !strcmp(health_method, "--management-channel1") ?
                                             "--health-channel1" : !strcmp(health_method, "--management-channel11") ?
                                             "--health-channel11" : !strcmp(health_method, "--management-channel-auto") ?
                                             "--health-channel-auto" : !strcmp(health_method, "--attest-lock-wlans") ?
                                             "--attest-lock-wlans" : "--attest-five",
                                             (!strcmp(health_method, "--management-radio5") ||
                                              !strcmp(health_method, "--management-wlan-options")) ? s.managed_radio : NULL,
                                             *s.managed_pilot_ssid ? s.managed_pilot_ssid : NULL) :
              pilot_apply(helper, s.managed_name, s.managed_key, NULL, health_method))) {
            fputs("UniCube withdrew the WLAN version after a failed health check\n", stderr);
            memset(s.managed_name, 0, sizeof(s.managed_name));
            memset(s.managed_key, 0, sizeof(s.managed_key));
            s.managed_second = NULL;
            strcpy(s.cfgversion, "0");
            if (sending_ack)
                return 1;
        }
        char active_ip[INET_ADDRSTRLEN];
        const char *reported_ip = arg[2];
        if (aircube && attest) {
            int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
            if (fd >= 0) {
                struct sockaddr_in source;
                socklen_t size = sizeof(source);
                if (!connect(fd, (struct sockaddr *)&peer, sizeof(peer)) &&
                    !getsockname(fd, (struct sockaddr *)&source, &size) &&
                    inet_ntop(AF_INET, &source.sin_addr, active_ip, sizeof(active_ip)))
                    reported_ip = active_ip;
                close(fd);
            }
        }
        struct json_object *msg = payload(&s, mac_text, mac, reported_ip, arg[0], (unsigned)port, lab_radios, aircube, ethernet, radio_stats, five_ghz);
        size_t request, response = 0;
        int status = -1;
        struct in_addr inform_source = {0};
        if (msg && !uc_encode(&wire, mac, s.key, s.gcm,
                              json_object_to_json_string_ext(msg, JSON_C_TO_STRING_PLAIN),
                              &request))
            status = uc_post(&peer, &wire, request, &response, &inform_source);
        json_object_put(msg);
        unsigned delay = 15;
        result = 1;
        if (status == 200) {
            if (!uc_decode(&wire, mac, s.key, s.gcm, response)) {
                bool pilot_passed = false, reboot_requested = false;
                if (sending_ack) {
                    fputs("UniCube sent the verified WLAN version\n", stderr);
                    return 0;
                }
                char prior[sizeof(s.cfgversion)];
                memcpy(prior, s.cfgversion, sizeof(prior));
                /* Only an authenticated inform on the active address can confirm a trial. */
                unsetenv("UNICUBE_INFORM_SOURCE");
                if (aircube && attest && s.adopted && s.gcm && inform_source.s_addr &&
                    inet_ntop(AF_INET, &inform_source, active_ip, sizeof(active_ip)))
                    setenv("UNICUBE_INFORM_SOURCE", active_ip, 1);
                delay = apply_reply(&s, arg[4], enroll, preview, rename_to, helper,
                                    baseline, attest, five_ghz, &pilot_passed, &reboot_requested);
                unsetenv("UNICUBE_INFORM_SOURCE");
                if (reboot_requested) {
                    if (reboot) {
                        fputs("UniCube accepted the authenticated reboot request\n", stderr);
                        execl(reboot, reboot, (char *)NULL);
                        fputs("UniCube could not execute the authorized reboot command\n", stderr);
                        return 1;
                    }
                    fputs("UniCube ignored the reboot request without local authorization\n",
                          stderr);
                } else if (reboot && once) {
                    fputs("UniCube received no authenticated reboot request\n", stderr);
                    return 1;
                }
                result = (helper || baseline) && !pilot_passed ? 1 : 0;
                if (attest && pilot_passed && (once || strcmp(prior, s.cfgversion))) {
                    sending_ack = once;
                    continue;
                }
            } else {
                status = -2;
            }
        } else if (status == 404 && !s.adopted) {
            result = 0;
        }
        if (status != previous_status) {
            fprintf(stderr, "UniCube inform result %d\n", status);
            previous_status = status;
        }
        if (led)
            led_mode = update_led(&s, led_mode);
        if (once)
            break;
        for (unsigned seconds = 0; seconds < delay && !stopping; seconds++) {
            sleep(1);
            if (led && s.locate_until && s.locate_until <= monotonic_seconds()) {
                s.locate_until = 0;
                led_mode = update_led(&s, led_mode);
            }
        }
    }
    if (led && led_mode == 2) {
        s.locate_until = 0;
        update_led(&s, led_mode);
    }
    free(s.lock_applied);
    return result;
}
