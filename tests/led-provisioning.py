"""Exercise the production LED state transition during provisioning."""
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

source = (Path(__file__).resolve().parents[1] / "src/agent.c").read_text()


def function(name):
    match = re.search(r"^static [^\n]+\b" + name + r"\(.*?^}", source, re.M | re.S)
    assert match
    return match.group()


with TemporaryDirectory() as directory:
    binary = Path(directory) / "led-provisioning"
    program = r"""
#include <assert.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
struct session { bool led_enabled; };
""" + function("setting") + "\n" + function("update_led_override") + "\n" + function("management_trial_pending") + "\n" + function("snapshot_management_trial_pending") + r"""
int main(void)
{
    assert(!snapshot_management_trial_pending());
    assert(!fclose(fopen("token", "w")));
    assert(management_trial_pending());
    assert(!snapshot_management_trial_pending());
    assert(!fclose(fopen("snapshot-required", "w")));
    assert(snapshot_management_trial_pending());
    assert(!fclose(fopen("confirmed", "w")));
    assert(!snapshot_management_trial_pending());
    assert(!unlink("confirmed"));
    assert(!fclose(fopen("rolled-back", "w")));
    assert(!snapshot_management_trial_pending());
    struct session s = { .led_enabled = true };
    update_led_override(&s, "led_enabled=false\n", true, false, false);
    assert(s.led_enabled);
    update_led_override(&s, "led_enabled=false\n", false, false, true);
    assert(s.led_enabled);
    update_led_override(&s, "led_enabled=false\n", true, true, true);
    assert(s.led_enabled);
    update_led_override(&s, "led_enabled=false\n", true, true, false);
    assert(!s.led_enabled);
    update_led_override(&s, "led_enabled=invalid\n", false, false, false);
    assert(!s.led_enabled);
    update_led_override(&s, "led_enabled=1\n", false, false, false);
    assert(s.led_enabled);
}
"""
    subprocess.run(
        ["cc", "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", "-o", binary, "-"],
        input=program.replace("/tmp/unicube-management/", ""), text=True, check=True,
    )
    subprocess.run([binary], cwd=directory, check=True)
print("LED provisioning and management trial state transitions passed")
