// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/config-scope.h"

#include <assert.h>
#include <string.h>

static void radio_rssi(void)
{
    char enabled[] = "other=preserved\nstamgr.status=enabled\nstamgr.interval=1\n"
                     "stamgr.2.status=true\nstamgr.2.radio=na\n"
                     "stamgr.2.loadbalance.status=false\nstamgr.2.minrssi.status=true\n"
                     "stamgr.2.minrssi.rssi=15";
    char disabled[] = "stamgr.status=disabled\nother=preserved\n";
    char both[] = "stamgr.status=enabled\nstamgr.interval=1\n"
                  "stamgr.1.status=true\nstamgr.1.radio=ng\n"
                  "stamgr.1.loadbalance.status=false\nstamgr.1.minrssi.status=true\n"
                  "stamgr.1.minrssi.rssi=16\n"
                  "stamgr.2.status=true\nstamgr.2.radio=na\n"
                  "stamgr.2.loadbalance.status=false\nstamgr.2.minrssi.status=true\n"
                  "stamgr.2.minrssi.rssi=15\nother=preserved\n";
    char unsupported[sizeof(enabled)];
    memcpy(unsupported, enabled, sizeof(enabled));
    memcpy(strstr(unsupported, "radio=na"), "radio=ng", strlen("radio=na"));
    int dbm[2];
    assert(!uc_config_radio_rssi(unsupported, dbm));
    assert(strstr(unsupported, "stamgr.status=enabled"));
    assert(uc_config_radio_rssi(enabled, dbm) && dbm[0] == 0 && dbm[1] == -80);
    assert(!strcmp(enabled, "other=preserved\n"));
    assert(uc_config_radio_rssi(disabled, dbm) && dbm[0] == 0 && dbm[1] == 0);
    assert(!strcmp(disabled, "other=preserved\n"));
    assert(uc_config_radio_rssi(both, dbm) && dbm[0] == -79 && dbm[1] == -80);
    assert(!strcmp(both, "other=preserved\n"));
}

int main(void)
{
    radio_rssi();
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
    const char *qos = "qos.ebt.1.cmd=PREROUTING --in-interface ath0 -j mark --mark-or 0x1000 --mark-target CONTINUE\n"
                      "qos.ebt.2.cmd=POSTROUTING --out-interface ath0 -j mark --mark-or 0x1000 --mark-target CONTINUE";
    const char *renumbered = "qos.ebt.4.cmd=POSTROUTING --out-interface ath0 -j mark --mark-or 0x2000 --mark-target CONTINUE\n"
                             "qos.ebt.3.cmd=PREROUTING --in-interface ath0 -j mark --mark-or 0x2000 --mark-target CONTINUE";
    assert(uc_config_scope_refs(qos, renumbered, NULL, 0, NULL, true));
    assert(!uc_config_scope(qos, renumbered, NULL, 0, NULL));
    assert(!uc_config_scope_refs(qos,
           "qos.ebt.3.cmd=PREROUTING --in-interface ath0 -j mark --mark-or 0x1000 --mark-target CONTINUE\n"
           "qos.ebt.4.cmd=POSTROUTING --out-interface ath0 -j mark --mark-or 0x2000 --mark-target CONTINUE",
           NULL, 0, NULL, true));
    assert(!uc_config_scope_refs(qos,
           "qos.ebt.3.cmd=PREROUTING --in-interface ath1 -j mark --mark-or 0x2000 --mark-target CONTINUE\n"
           "qos.ebt.4.cmd=POSTROUTING --out-interface ath0 -j mark --mark-or 0x2000 --mark-target CONTINUE",
           NULL, 0, NULL, true));
}
