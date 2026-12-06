# Host-side tests: compiles the logic modules of recorDS (recorder, player,
# settings, i18n, keyboard) against a mock of the libnds surface they use.
# No devkitARM needed.
CC ?= cc
CFLAGS ?= -std=c99 -Wall -Wextra -O2
override CFLAGS += -Itests/host/mock -Isource -DAPP_DIR='"/tmp/recorDS_host"'
SRC := tests/host/test_main.c \
       source/settings.c source/i18n.c source/recorder.c \
       source/player.c source/keyboard.c

.PHONY: test clean

test:
	@mkdir -p /tmp/recorDS_host/recordings
	$(CC) $(CFLAGS) $(SRC) -o /tmp/recorDS_host_tests
	/tmp/recorDS_host_tests

clean:
	rm -f /tmp/recorDS_host_tests
