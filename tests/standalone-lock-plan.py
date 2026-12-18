"""Exercise standalone lock planning against stale and live deny lists."""

from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
agent = (root / "src/agent.c").read_text()
start = agent.index("static bool plan_standalone_lock_delta(")
end = agent.index("static bool apply_client_lock(", start)

program = r'''
#include <assert.h>
#include <string.h>
#include "lock.h"
#define ACL "macacl.1.devname=ath1\nmacacl.1.status=enabled\nmacacl.1.acl.status=enabled\nmacacl.1.acl.policy=deny\n"
#define ENTRY "macacl.1.acl.1.status=enabled\nmacacl.1.acl.1.type=lock2ap\nmacacl.1.acl.1.mac=02:00:00:00:00:01\n"
static const char *live;
static bool live_wlan_acls_match(const char *cfg, int pmf)
{
    assert(pmf == 2);
    return live && !strcmp(cfg, live);
}
static bool lock_delta_with_live_rssi(const char *before, const char *next, struct uc_lock_delta *delta)
{
    return uc_lock_delta(before, next, delta);
}
''' + agent[start:end] + r'''
int main(void)
{
    struct uc_lock_delta delta;
    const char *locked = ACL ENTRY, *unlocked = ACL;
    live = unlocked;
    assert(plan_standalone_lock_delta(locked, NULL, unlocked, &delta) && !delta.count);
    assert(plan_standalone_lock_delta(locked, unlocked, locked, &delta) &&
           delta.count == 1 && delta.changes[0].add);
    live = locked;
    assert(plan_standalone_lock_delta(locked, NULL, unlocked, &delta) &&
           delta.count == 1 && !delta.changes[0].add);
    live = NULL;
    assert(!plan_standalone_lock_delta(locked, unlocked, unlocked, &delta));
    live = ACL "unrelated.change=1\n";
    assert(!plan_standalone_lock_delta(locked, unlocked, live, &delta));
}
'''

with TemporaryDirectory() as directory:
    source = Path(directory) / "standalone-lock-plan.c"
    binary = Path(directory) / "standalone-lock-plan"
    source.write_text(program)
    subprocess.run(
        ["cc", "-D_GNU_SOURCE", "-std=c11", "-Wall", "-Wextra", "-Werror",
         "-I", root / "src", source, root / "src/lock.c",
         root / "src/config-scope.c", "-o", binary],
        check=True,
    )
    subprocess.run([binary], check=True)

print("Standalone lock planning checks passed")
