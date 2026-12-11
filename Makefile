CC ?= cc
CFLAGS ?= -Os -g
WARNINGS = -std=c11 -Wall -Wextra -Werror
CPPFLAGS += -D_GNU_SOURCE
LDLIBS += -lmbedcrypto -ljson-c -lz
SOURCES = src/config-scope.c src/agent.c src/http.c src/wire.c src/wlan.c src/switch.c src/radio.c src/netstats.c src/lock.c src/uplink-lldp.c src/ssh-keys.c
HEADERS = src/config-scope.h src/http.h src/wire.h src/wlan.h src/switch.h src/radio.h src/netstats.h src/lock.h src/uplink-lldp.h src/ssh-keys.h

unicube: $(SOURCES) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) $(LDFLAGS) -o $@ $(SOURCES) $(LDLIBS)

clean:
	rm -f unicube

.PHONY: clean
