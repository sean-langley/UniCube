"""Exercise the SSH-key acknowledgment guard with a stale WLAN snapshot."""

from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
agent = (root / "src/agent.c").read_text()
start = agent.index("static void remove_ssh_key_rows(")
end = agent.index("static bool controller_ssh_keys_enabled(", start)
guard = agent.index("static bool ssh_key_scope_verified(", end)
guard_end = agent.index("static void remove_static_records(", guard)

program = r'''
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "config-scope.h"

#define WLAN_SNAPSHOT "/unused"
#define WLAN "wireless.1.ssid=Pilot\n"
#define OLD_KEY "sshd.auth.key.1.key=old\n"
#define NEW_KEY "sshd.auth.key.1.key=new\n"
static bool deny_lists_match;

static char *read_baseline(const char *path)
{
    (void)path;
    return strdup(WLAN OLD_KEY);
}
static void ignore_display_name(char *config) { (void)config; }
static void normalize_auto_power(char *config) { (void)config; }
static bool live_wlan_acls_match(const char *config, int pmf)
{
    (void)config;
    assert(pmf == 2);
    return deny_lists_match;
}
''' + agent[start:end] + agent[guard:guard_end] + r'''
int main(void)
{
    /* The incoming unlock matches the pre-lock snapshot. Live ACLs differ. */
    assert(!ssh_key_scope_verified(WLAN, WLAN OLD_KEY));
    assert(!ssh_key_scope_verified(WLAN, WLAN NEW_KEY));

    deny_lists_match = true;
    assert(ssh_key_scope_verified(WLAN, WLAN NEW_KEY));
    assert(ssh_key_scope_verified(WLAN, WLAN));
    assert(!ssh_key_scope_verified(WLAN, "wireless.1.ssid=Other\n" NEW_KEY));
}
'''

with TemporaryDirectory() as directory:
    source = Path(directory) / "ssh-ack-scope.c"
    binary = Path(directory) / "ssh-ack-scope"
    source.write_text(program)
    subprocess.run(
        ["cc", "-D_GNU_SOURCE", "-std=c11", "-Wall", "-Wextra", "-Werror",
         "-I", root / "src", source, root / "src/config-scope.c", "-o", binary],
        check=True,
    )
    subprocess.run([binary], check=True)

print("SSH-key acknowledgment scope checks passed")
