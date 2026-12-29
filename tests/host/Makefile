# Host-side tests: compiles the logic modules of recorDS (recorder, player,
# settings, i18n, keyboard) against a mock of the libnds surface they use.
# No devkitARM needed.
CC ?= cc
CFLAGS ?= -std=c99 -Wall -Wextra -O2
override CFLAGS += -Itests/host/mock -Isource -DAPP_DIR='"/tmp/recorDS_host"'
SRC := tests/host/test_main.c \
       source/settings.c source/i18n.c source/recorder.c \
       source/player.c source/keyboard.c

.PHONY: test check clean

test:
	@mkdir -p /tmp/recorDS_host/recordings
	$(CC) $(CFLAGS) $(SRC) -o /tmp/recorDS_host_tests -lm
	/tmp/recorDS_host_tests

# Syntax check of the UI and main state machine against the mock libnds API
# (they are not linked on host, only parsed).
check:
	$(CC) $(CFLAGS) -fsyntax-only source/ui.c source/main.c

clean:
	rm -f /tmp/recorDS_host_tests
