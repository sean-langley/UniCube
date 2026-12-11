// SPDX-License-Identifier: GPL-2.0-or-later
#include "ssh-keys.h"

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PREFIX "sshd.auth.key."
#define BEGIN "# BEGIN UNICUBE CONTROLLER SSH KEYS\n"
#define END "# END UNICUBE CONTROLLER SSH KEYS\n"
#define MAX_KEYS 32
#define MAX_FILE 65536

struct key_row {
    const char *type, *value, *status, *comment;
    size_t type_len, value_len, status_len;
};

static bool valid_key(const struct key_row *row)
{
    /* Match the SSH wire-format algorithm identifier at the start of the blob. */
    static const struct { const char *type, *prefix; } types[] = {
        {"ssh-rsa", "AAAAB3NzaC1yc2"}, {"ssh-ed25519", "AAAAC3NzaC1lZDI1NTE5"},
        {"ecdsa-sha2-nistp256", "AAAAE2VjZHNhLXNoYTItbmlzdHAyNTY"},
        {"ecdsa-sha2-nistp384", "AAAAE2VjZHNhLXNoYTItbmlzdHAzODQ"},
        {"ecdsa-sha2-nistp521", "AAAAE2VjZHNhLXNoYTItbmlzdHA1MjE"}
    };
    size_t base = 0;
    const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    while (base < row->value_len && strchr(alphabet, row->value[base]))
        ++base;
    size_t padding = row->value_len - base;
    if (row->value_len > 1500 || base < 24 || row->value_len % 4 || padding > 2 ||
        strspn(row->value + base, "=") != padding)
        return false;
    for (size_t i = 0; i < sizeof(types) / sizeof(*types); ++i) {
        if (strlen(types[i].type) == row->type_len &&
            !memcmp(types[i].type, row->type, row->type_len) &&
            row->value_len >= strlen(types[i].prefix) &&
            !memcmp(types[i].prefix, row->value, strlen(types[i].prefix)))
            return true;
    }
    return false;
}

static bool parse_rows(const char *line, struct key_row rows[MAX_KEYS])
{
    for (; *line; ) {
        size_t len = strcspn(line, "\n");
        const char *next = line + len + (line[len] == '\n');
        if (len && line[len - 1] == '\r')
            --len;
        if (len >= sizeof(PREFIX) - 1 && !memcmp(line, PREFIX, sizeof(PREFIX) - 1)) {
            const char *index = line + sizeof(PREFIX) - 1;
            const char *end = line + len;
            if (index == end || *index < '1' || *index > '9')
                return false;
            char *suffix;
            unsigned long number = strtoul(index, &suffix, 10);
            if (number > MAX_KEYS || suffix >= end)
                return false;
            struct key_row *row = &rows[number - 1];
            const char *equals = memchr(suffix, '=', (size_t)(end - suffix));
            if (!equals)
                return false;
            const char *value = equals + 1;
            size_t size = (size_t)(end - value);
            size_t field = (size_t)(equals - suffix);
            if (field == 5 && !memcmp(suffix, ".type", field) && !row->type) {
                row->type = value;
                row->type_len = size;
            } else if (field == 6 && !memcmp(suffix, ".value", field) && !row->value) {
                row->value = value;
                row->value_len = size;
            } else if (field == 7 && !memcmp(suffix, ".status", field) && !row->status) {
                row->status = value;
                row->status_len = size;
            } else if (field == 8 && !memcmp(suffix, ".comment", field) && !row->comment) {
                row->comment = value;
            } else {
                return false;
            }
        }
        line = next;
    }

    for (size_t i = 0; i < MAX_KEYS; ++i) {
        const struct key_row *row = &rows[i];
        if (!row->status && !row->type && !row->value && !row->comment)
            continue;
        if (row->status_len == 8 && !memcmp(row->status, "disabled", 8))
            continue;
        if (row->status_len != 7 || memcmp(row->status, "enabled", 7) ||
            !row->type || !row->value || !valid_key(row))
            return false;
    }
    return true;
}

/* SSH options form one field, even when quoted values contain spaces. */
static const char *field_end(const char *field, const char *end)
{
    bool quoted = false;
    while (field < end) {
        if (*field == '\\' && quoted && end - field > 1)
            ++field;
        else if (*field == '"')
            quoted = !quoted;
        else if ((*field == ' ' || *field == '\t') && !quoted)
            break;
        ++field;
    }
    return field;
}

static bool local_key_matches(const char *line, const char *end,
                              const struct key_row *row)
{
    while (line < end && (*line == ' ' || *line == '\t'))
        ++line;
    if (line == end || *line == '#')
        return false;
    for (unsigned field = 0; field < 2; ++field) {
        const char *next = field_end(line, end);
        bool type_matches = (size_t)(next - line) == row->type_len &&
                            !memcmp(line, row->type, row->type_len);
        while (next < end && (*next == ' ' || *next == '\t'))
            ++next;
        if (type_matches) {
            const char *blob_end = field_end(next, end);
            return (size_t)(blob_end - next) == row->value_len &&
                   !memcmp(next, row->value, row->value_len);
        }
        line = next;
    }
    return false;
}

static bool render(FILE *out, const char *old, const struct key_row rows[MAX_KEYS])
{
    bool inside = false, seen = false, newline = true;
    bool locally_owned[MAX_KEYS] = {0};
    for (; *old; ) {
        size_t len = strcspn(old, "\n");
        if (old[len] == '\n')
            ++len;
        if (len == sizeof(BEGIN) - 1 && !memcmp(old, BEGIN, len)) {
            if (seen)
                return false;
            inside = seen = true;
        } else if (len == sizeof(END) - 1 && !memcmp(old, END, len)) {
            if (!inside)
                return false;
            inside = false;
        } else if (!inside) {
            if (fwrite(old, 1, len, out) != len)
                return false;
            newline = old[len - 1] == '\n';
            const char *end = old + len - newline;
            if (end > old && end[-1] == '\r')
                --end;
            for (size_t i = 0; i < MAX_KEYS; ++i)
                if (rows[i].status_len == 7 && !locally_owned[i])
                    locally_owned[i] = local_key_matches(old, end, &rows[i]);
        }
        old += len;
    }
    if (inside)
        return false;

    bool started = false;
    for (size_t i = 0; i < MAX_KEYS; ++i) {
        const struct key_row *row = &rows[i];
        if (row->status_len != 7 || locally_owned[i])
            continue;
        if (!started && (!newline || fputs(BEGIN, out) == EOF))
            return false;
        started = true;
        if (fprintf(out, "%.*s %.*s\n", (int)row->type_len, row->type,
                    (int)row->value_len, row->value) < 0)
            return false;
    }
    return !started || fputs(END, out) != EOF;
}

static bool file_unchanged(const char *path, bool exists, const struct stat *before)
{
    struct stat current;
    if (lstat(path, &current))
        return !exists && errno == ENOENT;
    return exists && current.st_dev == before->st_dev && current.st_ino == before->st_ino &&
           current.st_size == before->st_size &&
           current.st_mtime == before->st_mtime && current.st_ctime == before->st_ctime;
}

int uc_ssh_keys_apply(const char *config, const char *path)
{
    struct key_row rows[MAX_KEYS] = {{0}};
    if (!parse_rows(config, rows))
        return -1;

    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
    bool exists = fd >= 0;
    struct stat info;
    if ((!exists && errno != ENOENT) ||
        (exists && (fstat(fd, &info) || !S_ISREG(info.st_mode) ||
                    info.st_uid != geteuid() || (info.st_mode & 022) ||
                    info.st_size < 0 || info.st_size > MAX_FILE))) {
        if (exists)
            close(fd);
        return -1;
    }

    size_t length = exists ? (size_t)info.st_size : 0;
    char *old = calloc(length + 1, 1);
    bool ok = old && (!exists || read(fd, old, length) == (ssize_t)length) &&
              strlen(old) == length;
    if (exists)
        close(fd);

    char temp[1024];
    int n = snprintf(temp, sizeof(temp), "%s.unicube.XXXXXX", path);
    fd = ok && n > 0 && (size_t)n < sizeof(temp) ? mkstemp(temp) : -1;
    if (fd < 0) {
        free(old);
        return -1;
    }
    FILE *file = fdopen(fd, "w+");
    ok = file && render(file, old, rows) && !fflush(file) && !fseek(file, 0, SEEK_SET);
    bool same = ok;
    for (size_t i = 0; same && i < length; ++i)
        same = fgetc(file) == (unsigned char)old[i];
    if (same)
        same = fgetc(file) == EOF;
    ok = ok && file && !ferror(file) && (same || !fsync(fd));
    if (file ? fclose(file) : close(fd))
        ok = false;
    free(old);
    if (ok && !same)
        ok = file_unchanged(path, exists, &info) && !rename(temp, path);
    if (!ok || same)
        unlink(temp);
    return ok ? 0 : -1;
}
