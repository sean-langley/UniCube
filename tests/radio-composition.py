"""Exercise the production scope check for combined radio provisioning."""

from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
agent = (root / "src/agent.c").read_text()
start = agent.index("static const char *const radio_keys[]")
end = agent.index("static bool radio5_values(", start)

program = r'''
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "config-scope.h"
#include "lock.h"
''' + agent[start:end] + r'''
#define BASE "radio.2.channel=36\nradio.2.ieee_mode=11naht80\n" \
             "radio.2.txpower_mode=auto\nradio.2.txpower=0\nradio.1.channel=auto\n"
#define NEXT "radio.2.channel=44\nradio.2.ieee_mode=11naht40\n" \
             "radio.2.txpower_mode=custom\nradio.2.txpower=12\nradio.1.channel=6\n"
#define WLAN "aaa.1.ssid=Production\n"

int main(void)
{
    char values[5][16];

    assert(radio_scope_values(BASE WLAN, NEXT WLAN, values, true));
    assert(!strcmp(values[0], "44"));
    assert(!strcmp(values[1], "11naht40"));
    assert(!strcmp(values[2], "custom"));
    assert(!strcmp(values[3], "12"));
    assert(!strcmp(values[4], "6"));
    assert(radio_scope_values(NEXT WLAN, BASE WLAN, values, true));
    assert(!strcmp(values[0], "36"));
    assert(!strcmp(values[1], "11naht80"));
    assert(!strcmp(values[2], "auto"));
    assert(!strcmp(values[3], "0"));
    assert(!strcmp(values[4], "auto"));

    assert(!radio_scope_values(BASE WLAN, NEXT WLAN "radio.1.channel=11\n", values, true));
    assert(!radio_scope_values(BASE WLAN, NEXT "aaa.1.ssid=Other\n", values, true));
    assert(!radio_scope_values(BASE WLAN, NEXT WLAN "radio.1.ieee_mode=11nght40\n", values, true));

    char unsupported_power[] = NEXT WLAN;
    memcpy(strstr(unsupported_power, "txpower=12") + sizeof("txpower=") - 1, "13", 2);
    assert(!radio_scope_values(BASE WLAN, unsupported_power, values, true));
}
'''

with TemporaryDirectory() as directory:
    source = Path(directory) / "radio-composition.c"
    binary = Path(directory) / "radio-composition"
    source.write_text(program)
    subprocess.run(
        ["cc", "-D_GNU_SOURCE", "-std=c11", "-Wall", "-Wextra", "-Werror",
         "-I", root / "src", source, root / "src/config-scope.c", root / "src/lock.c",
         "-o", binary],
        check=True,
    )
    subprocess.run([binary], check=True)

print("Combined radio apply, restore, and scope rejection passed")
