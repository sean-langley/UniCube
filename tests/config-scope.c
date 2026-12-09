// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/config-scope.h"

#include <assert.h>
#include <string.h>

int main(void)
{
    const char *const keys[] = {"radio.channel=", "radio.width="};
    const char *base = "radio.channel=36\nradio.width=80\nbridge=br-lan\nrepeat=x\nrepeat=y";
    char values[2][16];
    assert(uc_config_scope("x=1\ny=2", "y=2\nx=1", NULL, 0, NULL));
    assert(!uc_config_scope("x=1\ny=2", "y=3\nx=1", NULL, 0, NULL));

    assert(uc_config_scope(base,
           "repeat=y\nbridge=br-lan\nradio.width=40\nrepeat=x\nradio.channel=44\n",
           keys, 2, values));
    assert(!strcmp(values[0], "44") && !strcmp(values[1], "40"));
    assert(!uc_config_scope(base,
           "radio.channel=44\nradio.width=40\nbridge=guest\nrepeat=x\nrepeat=y",
           keys, 2, values));
    assert(!uc_config_scope(base,
           "radio.channel=44\nradio.width=40\nbridge=br-lan\nrepeat=y\nrepeat=y",
           keys, 2, values));
    assert(!uc_config_scope(base,
           "radio.channel=44\nradio.width=40\nbridge=br-lan\nrepeat=x\nrepeat=y\nradio.channel=36",
           keys, 2, values));
    assert(!uc_config_scope(base,
           "radio.width=40\nbridge=br-lan\nrepeat=x\nrepeat=y",
           keys, 2, values));
    assert(!uc_config_scope(base,
           "radio.channel=44\nradio.width=40\nbridge=br-lan\nrepeat=x\nrepeat=y\nsecurity=off",
           keys, 2, values));
}
