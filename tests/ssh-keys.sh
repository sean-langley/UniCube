#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
set -eu
cd "$(dirname "$0")/.."
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cat >"$dir/apply.c" <<'C'
#include "ssh-keys.h"
#include <stdio.h>
int main(int argc, char **argv)
{
    char config[4096];
    if (argc != 2)
        return 2;
    size_t size = fread(config, 1, sizeof(config) - 1, stdin);
    if (!feof(stdin) || ferror(stdin))
        return 2;
    config[size] = 0;
    return uc_ssh_keys_apply(config, argv[1]) != 0;
}
C
"${CC:-cc}" -D_GNU_SOURCE -std=c11 -Wall -Wextra -Werror -Isrc \
    "$dir/apply.c" src/ssh-keys.c -o "$dir/apply"
ssh-keygen -q -t ed25519 -N '' -f "$dir/key"
read -r type blob comment <"$dir/key.pub"
printf 'command="echo local only",no-pty %s %s local\n' "$type" "$blob" >"$dir/local"
printf 'sshd.auth.key.1.status=enabled\nsshd.auth.key.1.type=%s\nsshd.auth.key.1.value=%s\n' \
    "$type" "$blob" >"$dir/push"
cp "$dir/local" "$dir/authorized_keys"
printf '# BEGIN UNICUBE CONTROLLER SSH KEYS\n%s %s\n# END UNICUBE CONTROLLER SSH KEYS\n' \
    "$type" "$blob" >>"$dir/authorized_keys"
"$dir/apply" "$dir/authorized_keys" <"$dir/push"
cmp "$dir/local" "$dir/authorized_keys"
: >"$dir/authorized_keys"
"$dir/apply" "$dir/authorized_keys" <"$dir/push"
grep -Fxq "$type $blob" "$dir/authorized_keys"
"$dir/apply" "$dir/authorized_keys" </dev/null
test ! -s "$dir/authorized_keys"
echo 'Restricted local key precedence and controller key revocation passed'
