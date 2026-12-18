// SPDX-License-Identifier: GPL-2.0-or-later
#include "radio.h"
#include "netstats.h"

#include <errno.h>
#include <fcntl.h>
#include <json-c/json.h>
#include <poll.h>
#include <net/if.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

struct channel {
    unsigned number, frequency, width;
    int power;
    bool has_power, conflicting;
};

struct bss {
    struct channel channel;
    char bssid[18], ifname[IF_NAMESIZE], ssid[33];
};

static long long milliseconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return -1;
    return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

/* One bounded nl80211 dump via the iw already shipped with the firmware. */
static bool read_iw(char *buffer, size_t capacity, const char *iface, const char *query, long long deadline)
{
    int fd[2];
    long long start = milliseconds();
    if (start < 0 || start >= deadline || pipe2(fd, O_CLOEXEC))
        return false;

    pid_t child = fork();
    if (child == 0) {
        close(fd[0]);
        if (dup2(fd[1], STDOUT_FILENO) < 0)
            _exit(127);
        close(fd[1]);
        if (iface)
            execl("/usr/sbin/iw", "iw", "dev", iface, query, "dump", (char *)NULL);
        else
            execl("/usr/sbin/iw", "iw", "dev", (char *)NULL);
        _exit(127);
    }
    close(fd[1]);
    bool complete = false;
    size_t used = 0;
    if (child > 0) {
        struct pollfd input = { .fd = fd[0], .events = POLLIN };
        while (used < capacity - 1) {
            long long now = milliseconds();
            if (now < 0 || now >= deadline)
                break;
            int ready = poll(&input, 1, (int)(deadline - now));
            if (ready < 0 && errno == EINTR)
                continue;
            if (ready <= 0)
                break;
            ssize_t n = read(fd[0], buffer + used, capacity - 1 - used);
            if (!n)
                complete = true;
            if (n <= 0)
                break;
            used += (size_t)n;
        }
    }
    close(fd[0]);
    if (child < 0)
        return false;
    if (!complete)
        kill(child, SIGKILL);
    int status;
    pid_t reaped;
    do {
        reaped = waitpid(child, &status, 0);
    } while (reaped < 0 && errno == EINTR);
    buffer[used] = '\0';
    return complete && reaped == child && WIFEXITED(status) && !WEXITSTATUS(status);
}

static void merge_channel(struct channel radios[2], const struct channel *ap)
{
    unsigned band;
    if (ap->number >= 1 && ap->number <= 14 &&
        ap->frequency == (ap->number == 14 ? 2484 : 2407 + 5 * ap->number))
        band = 0;
    else if (ap->frequency >= 5005 && ap->frequency <= 5895 &&
             ap->frequency == 5000 + 5 * ap->number)
        band = 1;
    else
        return;
    if (ap->width != 20 && ap->width != 40 && !(band == 1 && ap->width == 80))
        return;

    struct channel *radio = &radios[band];
    if (!radio->number)
        *radio = *ap;
    else if (radio->number != ap->number || radio->width != ap->width)
        radio->conflicting = true;
    else if (!ap->has_power || radio->power != ap->power)
        radio->has_power = false;
}

static void record_ap(struct channel radios[2], struct bss rows[UC_MAX_WLANS],
                      size_t *count, const struct bss *ap)
{
    merge_channel(radios, &ap->channel);
    if (*count < UC_MAX_WLANS && *ap->ifname && *ap->ssid && *ap->bssid)
        rows[(*count)++] = *ap;
}

static bool mac_address(const char *value)
{
    if (strlen(value) != 17)
        return false;
    for (size_t i = 0; i < 17; i++) {
        if ((i % 3 == 2 && value[i] != ':') ||
            (i % 3 != 2 && !strchr("0123456789abcdefABCDEF", value[i])))
            return false;
    }
    return true;
}

static size_t parse_radios(char *buffer, struct channel radios[2], struct bss rows[UC_MAX_WLANS])
{
    struct bss ap = {0};
    bool in_ap = false;
    size_t count = 0;
    char *save = NULL;
    for (char *line = strtok_r(buffer, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        line += strspn(line, " \t");
        if (!strncmp(line, "Interface ", 10) || !strncmp(line, "phy#", 4)) {
            if (in_ap)
                record_ap(radios, rows, &count, &ap);
            ap = (struct bss){0};
            in_ap = false;
            if (!strncmp(line, "Interface ", 10) && uc_ifname(line + 10))
                strcpy(ap.ifname, line + 10);
        } else if (!strncmp(line, "ssid ", 5) && strlen(line + 5) <= 32) {
            strcpy(ap.ssid, line + 5);
        } else if (!strncmp(line, "addr ", 5) && mac_address(line + 5)) {
            memcpy(ap.bssid, line + 5, sizeof(ap.bssid));
        } else if (!strcmp(line, "type AP")) {
            in_ap = true;
        } else if (in_ap && !strncmp(line, "channel ", 8)) {
            unsigned number, frequency, width;
            if (sscanf(line, "channel %u (%u MHz), width: %u MHz", &number, &frequency, &width) == 3) {
                ap.channel.number = number;
                ap.channel.frequency = frequency;
                ap.channel.width = width;
            }
        } else if (in_ap && !strncmp(line, "txpower ", 8)) {
            int power;
            if (sscanf(line, "txpower %d", &power) == 1 && power >= 0 && power <= 60) {
                ap.channel.power = power;
                ap.channel.has_power = true;
            }
        }
    }
    if (in_ap)
        record_ap(radios, rows, &count, &ap);
    return count;
}

static void finish_station(struct json_object *table, struct json_object *station,
                           bool authorized, unsigned *count, unsigned *remaining)
{
    if (!station)
        return;
    if (authorized) {
        ++*count;
        if (*remaining) {
            --*remaining;
            json_object_array_add(table, station);
            return;
        }
    }
    json_object_put(station);
}

struct experience {
    unsigned sum, count;
};

enum { EXPERIENCE_STATIONS = 32 };
struct tx_sample {
    char mac[18], bssid[18];
    uint64_t packets, retries, failed, uptime;
};
static struct tx_sample tx_samples[2][EXPERIENCE_STATIONS];
static unsigned tx_bank, tx_count[2];

static int recent_tx_score(int score, const struct tx_sample *sample)
{
    unsigned previous = tx_bank ^ 1;
    if (tx_count[tx_bank] < EXPERIENCE_STATIONS)
        tx_samples[tx_bank][tx_count[tx_bank]++] = *sample;
    for (unsigned i = 0; i < tx_count[previous]; ++i) {
        const struct tx_sample *old = &tx_samples[previous][i];
        if (strcmp(sample->mac, old->mac) || strcmp(sample->bssid, old->bssid))
            continue;
        if (sample->uptime < old->uptime || sample->packets < old->packets ||
            sample->retries < old->retries || sample->failed < old->failed)
            break;
        double packets = sample->packets - old->packets;
        double retries = sample->retries - old->retries;
        double failed = sample->failed - old->failed;
        if (packets >= 10 || failed >= 10)
            return (int)(score * packets / (packets + 0.5 * retries + failed));
        break;
    }
    return score;
}

static void add_experience(struct json_object *vap, struct json_object *stations,
                           struct experience *band)
{
    struct experience bss = {0};
    for (size_t i = 0; i < json_object_array_length(stations); i++) {
        struct json_object *station = json_object_array_get_idx(stations, i);
        struct json_object *signal, *packets, *retries, *failed;
        if (!json_object_object_get_ex(station, "signal_avg", &signal) &&
            !json_object_object_get_ex(station, "signal", &signal))
            continue;
        int dbm = json_object_get_int(signal);
        if (dbm >= 0)
            continue;
        int score = dbm >= -55 ? 100 : dbm <= -90 ? 0 : (dbm + 90) * 100 / 35;
        struct json_object *mac, *bssid, *uptime;
        if (json_object_object_get_ex(station, "mac", &mac) &&
            json_object_object_get_ex(station, "bssid", &bssid) &&
            json_object_object_get_ex(station, "uptime", &uptime) &&
            json_object_object_get_ex(station, "tx_packets", &packets) &&
            json_object_object_get_ex(station, "tx_retries", &retries) &&
            json_object_object_get_ex(station, "tx_failed", &failed)) {
            struct tx_sample sample = {
                .packets = json_object_get_uint64(packets),
                .retries = json_object_get_uint64(retries),
                .failed = json_object_get_uint64(failed),
                .uptime = json_object_get_uint64(uptime),
            };
            snprintf(sample.mac, sizeof(sample.mac), "%s", json_object_get_string(mac));
            snprintf(sample.bssid, sizeof(sample.bssid), "%s", json_object_get_string(bssid));
            score = recent_tx_score(score, &sample);
        }
        json_object_object_add(station, "satisfaction", json_object_new_int(score));
        json_object_object_add(station, "satisfaction_real", json_object_new_int(score));
        json_object_object_add(station, "satisfaction_now", json_object_new_int(score));
        bss.sum += (unsigned)score;
        bss.count++;
    }
    if (bss.count) {
        json_object_object_add(vap, "satisfaction", json_object_new_int((int)(bss.sum / bss.count)));
        json_object_object_add(vap, "satisfaction_real", json_object_new_int((int)(bss.sum / bss.count)));
        band->sum += bss.sum;
        band->count += bss.count;
    }
}

static unsigned add_stations(struct json_object *vap, const struct bss *bss,
                             bool five_ghz, const char *ap_mac, char *buffer, unsigned *remaining,
                             struct experience *experience)
{
    static const struct { const char *input, *key; } counters[] = {
        {"rx bytes:", "rx_bytes"}, {"tx bytes:", "tx_bytes"},
        {"rx packets:", "rx_packets"}, {"tx packets:", "tx_packets"},
        {"tx retries:", "tx_retries"}, {"tx failed:", "tx_failed"},
        {"connected time:", "uptime"},
    };
    struct json_object *table = json_object_new_array(), *station = NULL;
    if (!table)
        return 0;
    unsigned count = 0;
    bool authorized = false;
    char *save = NULL;
    for (char *line = strtok_r(buffer, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        line += strspn(line, " \t");
        if (!strncmp(line, "Station ", 8)) {
            finish_station(table, station, authorized, &count, remaining);
            station = NULL;
            authorized = false;
            char mac[18];
            if (sscanf(line + 8, "%17s", mac) == 1 && mac_address(mac)) {
                station = json_object_new_object();
                if (station)
                    json_object_object_add(station, "mac", json_object_new_string(mac));
            }
        } else if (station) {
            if (!strncmp(line, "authorized:", 11) &&
                !strcmp(line + 11 + strspn(line + 11, " \t"), "yes")) {
                authorized = true;
                json_object_object_add(station, "active", json_object_new_boolean(true));
                json_object_object_add(station, "ap_mac", json_object_new_string(ap_mac));
                json_object_object_add(station, "authorized", json_object_new_boolean(true));
                json_object_object_add(station, "state", json_object_new_int(15));
                json_object_object_add(station, "radio", json_object_new_string(five_ghz ? "na" : "ng"));
                json_object_object_add(station, "essid", json_object_new_string(bss->ssid));
                json_object_object_add(station, "bssid", json_object_new_string(bss->bssid));
                json_object_object_add(station, "channel", json_object_new_int((int)bss->channel.number));
            }
            int signal;
            if (sscanf(line, "signal: %d", &signal) == 1 && signal <= 0 && signal >= -127)
                json_object_object_add(station, "signal", json_object_new_int(signal));
            if (sscanf(line, "signal avg: %d", &signal) == 1 && signal < 0 && signal >= -127)
                json_object_object_add(station, "signal_avg", json_object_new_int(signal));
            for (size_t i = 0; i < sizeof(counters) / sizeof(*counters); i++) {
                size_t n = strlen(counters[i].input);
                unsigned long long value;
                if (!strncmp(line, counters[i].input, n) && sscanf(line + n, "%llu", &value) == 1)
                    json_object_object_add(station, counters[i].key, json_object_new_uint64(value));
            }
            double rate;
            if (sscanf(line, "tx bitrate: %lf MBit/s", &rate) == 1 && rate >= 0 && rate <= 10000)
                json_object_object_add(station, "tx_rate", json_object_new_int((int)(rate * 1000)));
            if (sscanf(line, "rx bitrate: %lf MBit/s", &rate) == 1 && rate >= 0 && rate <= 10000)
                json_object_object_add(station, "rx_rate", json_object_new_int((int)(rate * 1000)));
        }
    }
    finish_station(table, station, authorized, &count, remaining);
    add_experience(vap, table, experience);
    json_object_object_add(vap, "num_sta", json_object_new_int((int)count));
    json_object_object_add(vap, "sta_table", table);
    return count;
}

static struct json_object *make_bss(const struct bss *bss,
                    const char *ssid, const char *devname, const char *id, bool five_ghz)
{
    struct json_object *row = json_object_new_object();
    if (!row)
        return NULL;
    json_object_object_add(row, "name", json_object_new_string(devname));
    if (*id) {
        json_object_object_add(row, "id", json_object_new_string(id));
        json_object_object_add(row, "wlanconf_id", json_object_new_string(id));
    }
    json_object_object_add(row, "radio_name", json_object_new_string(five_ghz ? "wifi1" : "wifi0"));
    json_object_object_add(row, "radio", json_object_new_string(five_ghz ? "na" : "ng"));
    json_object_object_add(row, "essid", json_object_new_string(ssid));
    json_object_object_add(row, "bssid", json_object_new_string(bss->bssid));
    json_object_object_add(row, "channel", json_object_new_int((int)bss->channel.number));
    json_object_object_add(row, "bw", json_object_new_int((int)bss->channel.width));
    if (bss->channel.has_power)
        json_object_object_add(row, "tx_power", json_object_new_int(bss->channel.power));
    json_object_object_add(row, "state", json_object_new_string("RUN"));
    json_object_object_add(row, "up", json_object_new_boolean(true));
    json_object_object_add(row, "usage", json_object_new_string("user"));
    uc_netstats(row, bss->ifname);
    return row;
}

struct survey {
    unsigned frequency;
    unsigned long long active, busy, rx, tx;
    bool has_rx, has_tx;
};

static void survey_stats(struct json_object *radio, struct json_object *stats, char *buffer,
                         unsigned band, unsigned frequency)
{
    static struct survey prior[2];
    struct survey sample = { .frequency = frequency };
    bool selected = false;
    int noise;
    char *save = NULL;
    for (char *line = strtok_r(buffer, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        line += strspn(line, " \t");
        unsigned mhz;
        if (sscanf(line, "frequency: %u MHz", &mhz) == 1) {
            if (selected)
                break;
            selected = mhz == frequency && strstr(line, "[in use]");
        } else if (selected) {
            if (sscanf(line, "noise: %d", &noise) == 1 && noise >= -127 && noise < 0)
                json_object_object_add(stats, "noise", json_object_new_int(noise));
            if (sscanf(line, "channel active time: %llu", &sample.active) == 1 ||
                sscanf(line, "channel busy time: %llu", &sample.busy) == 1)
                continue;
            if (sscanf(line, "channel receive time: %llu", &sample.rx) == 1)
                sample.has_rx = true;
            if (sscanf(line, "channel transmit time: %llu", &sample.tx) == 1)
                sample.has_tx = true;
        }
    }
    struct survey old = prior[band];
    if (!sample.active)
        return;
    prior[band] = sample;
    if (!old.active || old.frequency != frequency || sample.active <= old.active || sample.busy < old.busy)
        return;
    unsigned long long active = sample.active - old.active, busy = sample.busy - old.busy;
    if (busy > active)
        return;
    struct json_object *athstats = json_object_new_object();
    if (!athstats)
        return;
    int used = (int)(100.0 * (double)busy / (double)active + 0.5);
    json_object_object_add(athstats, "cu_total", json_object_new_int(used));
    if (old.has_rx && sample.has_rx && sample.rx >= old.rx &&
        old.has_tx && sample.has_tx && sample.tx >= old.tx) {
        unsigned long long rx = sample.rx - old.rx, tx = sample.tx - old.tx;
        if (rx <= busy && tx <= busy - rx) {
            json_object_object_add(athstats, "cu_self_rx",
                                   json_object_new_int((int)(100.0 * (double)rx / (double)active + 0.5)));
            json_object_object_add(athstats, "cu_self_tx",
                                   json_object_new_int((int)(100.0 * (double)tx / (double)active + 0.5)));
            json_object_object_add(athstats, "cu_interf",
                                   json_object_new_int((int)(100.0 * (double)(busy - rx - tx) /
                                                             (double)active + 0.5)));
        }
    }
    json_object_object_add(radio, "athstats", athstats);
}

static struct json_object *radio_row(struct json_object *table, const char *name, const char *band)
{
    for (size_t i = 0; i < json_object_array_length(table); i++) {
        struct json_object *row = json_object_array_get_idx(table, i), *value;
        if (json_object_object_get_ex(row, "name", &value) && !strcmp(json_object_get_string(value), name))
            return row;
    }
    struct json_object *row = json_object_new_object();
    if (row) {
        json_object_object_add(row, "name", json_object_new_string(name));
        json_object_object_add(row, "radio", json_object_new_string(band));
        json_object_array_add(table, row);
    }
    return row;
}

/* The inform field rssi is SNR in dB. Keep signal and noise in dBm. */
static void add_station_snr(struct json_object *table, const char *mode_name, int floor)
{
    for (size_t i = 0; i < json_object_array_length(table); i++) {
        struct json_object *vap = json_object_array_get_idx(table, i);
        struct json_object *mode, *stations;
        if (!json_object_object_get_ex(vap, "radio", &mode) ||
            strcmp(json_object_get_string(mode), mode_name) ||
            !json_object_object_get_ex(vap, "sta_table", &stations))
            continue;
        for (size_t j = 0; j < json_object_array_length(stations); j++) {
            struct json_object *station = json_object_array_get_idx(stations, j);
            struct json_object *signal;
            if (!json_object_object_get_ex(station, "signal", &signal))
                continue;
            int dbm = json_object_get_int(signal);
            if (dbm >= 0)
                continue;
            int snr = dbm - floor;
            json_object_object_add(station, "rssi", json_object_new_int(snr > 0 ? snr : 0));
            json_object_object_add(station, "noise", json_object_new_int(floor));
        }
    }
}

void uc_radio_stats(struct json_object *root, const char *managed_ssid, const char *devname,
                    const char *id, bool five_ghz,
                    const struct uc_wlan_binding *bindings, size_t count)
{
    struct json_object *device_mac;
    const char *ap_mac = json_object_object_get_ex(root, "mac", &device_mac) ?
        json_object_get_string(device_mac) : "";
    char buffer[8192];
    long long deadline = milliseconds() + 2000;
    if (!read_iw(buffer, sizeof(buffer), NULL, NULL, deadline))
        return;
    struct channel radios[2] = {0};
    struct bss rows[UC_MAX_WLANS] = {0};
    size_t length = parse_radios(buffer, radios, rows);
    struct json_object *table = json_object_new_array();
    tx_bank ^= 1;
    tx_count[tx_bank] = 0;
    unsigned remaining = EXPERIENCE_STATIONS, station_count[2] = {0};
    struct experience experience[2] = {0};
    bool complete[2] = {true, true};
    unsigned observed[2] = {0};
    const char *survey_interface[2] = {0};
    if (table) {
        for (size_t i = 0; i < length; i++) {
            const struct bss *bss = &rows[i];
            bool high = bss->channel.frequency >= 5000;
            const struct channel *radio = &radios[high];
            if (!radio->number || radio->conflicting || bss->channel.frequency != radio->frequency ||
                bss->channel.width != radio->width)
                continue;
            const char *name = bss->ifname, *identifier = "";
            bool test = !strcmp(bss->ifname, "uc-test0");
            if (test) {
                if (!*devname || strcmp(managed_ssid, bss->ssid) || high != five_ghz)
                    continue;
                name = devname;
                identifier = id;
            } else {
                for (size_t k = 0; k < count; k++) {
                    if (bindings[k].five_ghz == high && !strcmp(bindings[k].ssid, bss->ssid)) {
                        name = bindings[k].name;
                        identifier = bindings[k].id;
                        break;
                    }
                }
            }
            struct json_object *vap = make_bss(bss, bss->ssid, name, identifier, high);
            if (!vap) {
                complete[high] = false;
                continue;
            }
            ++observed[high];
            if (!survey_interface[high])
                survey_interface[high] = bss->ifname;
            if (read_iw(buffer, sizeof(buffer), bss->ifname, "station", deadline))
                station_count[high] += add_stations(vap, bss, high, ap_mac, buffer, &remaining,
                                                    &experience[high]);
            else
                complete[high] = false;
            json_object_array_add(table, vap);
        }
        if (json_object_array_length(table))
            json_object_object_add(root, "vap_table", table);
        else {
            json_object_put(table);
            table = NULL;
        }
    }
    if (complete[0] && complete[1] && observed[0] + observed[1] && length < UC_MAX_WLANS) {
        int total = (int)(station_count[0] + station_count[1]);
        json_object_object_add(root, "num_sta", json_object_new_int(total));
        json_object_object_add(root, "user-num_sta", json_object_new_int(total));
        struct json_object *stat;
        if (!json_object_object_get_ex(root, "stat", &stat)) {
            stat = json_object_new_object();
            if (stat)
                json_object_object_add(root, "stat", stat);
        }
        if (stat && json_object_is_type(stat, json_type_object))
            json_object_object_add(stat, "user-num_sta", json_object_new_int(total));
    }
    unsigned scored = experience[0].count + experience[1].count;
    if (scored)
        json_object_object_add(root, "satisfaction",
                               json_object_new_int((int)((experience[0].sum + experience[1].sum) / scored)));
    struct json_object *stats = json_object_new_array();
    if (!stats)
        return;
    struct json_object *summary;
    if (!json_object_object_get_ex(root, "radio_table", &summary)) {
        summary = json_object_new_array();
        if (summary)
            json_object_object_add(root, "radio_table", summary);
    }
    for (unsigned band = 0; band < 2; band++) {
        const struct channel *radio = &radios[band];
        if (!radio->number || radio->conflicting)
            continue;
        struct json_object *row = json_object_new_object();
        if (!row)
            continue;
        const char *width = radio->width == 80 ? "80" : radio->width == 40 ? "40" : "20";
        json_object_object_add(row, "name", json_object_new_string(band ? "wifi1" : "wifi0"));
        json_object_object_add(row, "radio", json_object_new_string(band ? "na" : "ng"));
        json_object_object_add(row, "channel", json_object_new_int((int)radio->number));
        json_object_object_add(row, "ht", json_object_new_string(width));
        if (radio->has_power)
            json_object_object_add(row, "tx_power", json_object_new_int(radio->power));
        if (complete[band] && observed[band] && length < UC_MAX_WLANS) {
            json_object_object_add(row, "num_sta", json_object_new_int((int)station_count[band]));
            json_object_object_add(row, "user-num_sta", json_object_new_int((int)station_count[band]));
        }
        struct json_object *settings = summary ? radio_row(summary, band ? "wifi1" : "wifi0",
                                                           band ? "na" : "ng") : NULL;
        if (settings) {
            json_object_object_add(settings, "channel", json_object_new_int((int)radio->number));
            json_object_object_add(settings, "ht", json_object_new_string(width));
            /* UniFi needs a nonempty range to enable its custom power control.
             * Use a conservative ceiling from the operating radio and never
             * replace an explicitly supplied capability. */
            struct json_object *limit;
            if (radio->has_power && radio->power >= 4 &&
                !json_object_object_get_ex(settings, "max_txpower", &limit)) {
                json_object_object_add(settings, "min_txpower", json_object_new_int(4));
                json_object_object_add(settings, "max_txpower",
                                       json_object_new_int(radio->power < 22 ? radio->power : 22));
            }
            /* The AirCube's 5 GHz QCA988x is an 802.11ac radio. */
            if (band == 1)
                json_object_object_add(settings, "is_11ac", json_object_new_boolean(true));
            if (radio->has_power)
                json_object_object_add(settings, "tx_power", json_object_new_int(radio->power));
            if (survey_interface[band] && read_iw(buffer, sizeof(buffer), survey_interface[band], "survey", deadline))
                survey_stats(settings, row, buffer, band, radio->frequency);
        }
        struct json_object *noise;
        if (table && json_object_object_get_ex(row, "noise", &noise))
            add_station_snr(table, band ? "na" : "ng", json_object_get_int(noise));
        if (experience[band].count) {
            int score = (int)(experience[band].sum / experience[band].count);
            json_object_object_add(row, "satisfaction", json_object_new_int(score));
            struct json_object *athstats;
            if (settings && json_object_object_get_ex(settings, "athstats", &athstats))
                json_object_object_add(athstats, "satisfaction", json_object_new_int(score));
        }
        json_object_array_add(stats, row);
    }
    if (json_object_array_length(stats))
        json_object_object_add(root, "radio_table_stats", stats);
    else
        json_object_put(stats);
}
