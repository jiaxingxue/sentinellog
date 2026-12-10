# SentinelLog - Linux dev build and tests.  QNX build: scripts/build-qnx.sh
CC      ?= gcc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L
CORE    = core/sha256.c core/hashchain.c core/ewma.c
BUILD   = build/linux

.PHONY: all test clean

all: $(BUILD)/test_core $(BUILD)/chaincat $(BUILD)/test_chan $(BUILD)/test_store

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/test_core: $(CORE) core/tests/test_core.c | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $^ -lm

# plat_chan_* API test against the POSIX dev stand-in (platform/plat_posix.c)
$(BUILD)/test_chan: platform/plat_posix.c platform/tests/test_chan.c platform/plat.h | $(BUILD)
	$(CC) $(CFLAGS) -pthread -o $@ platform/plat_posix.c platform/tests/test_chan.c

# auditlogd restart/resume policy (agent B): portable part of qnx/auditlogd, tested on Linux
$(BUILD)/test_store: $(CORE) qnx/auditlogd/al_store.c qnx/auditlogd/al_store.h qnx/auditlogd/tests/test_store.c | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $(CORE) qnx/auditlogd/al_store.c qnx/auditlogd/tests/test_store.c -lm

# chaincat: append events from stdin ("src|type|msg" lines) to a chain file - dev helper
$(BUILD)/chaincat: $(CORE) tools/chaincat.c | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $^ -lm

test: $(BUILD)/test_core $(BUILD)/chaincat $(BUILD)/test_chan $(BUILD)/test_store
	./$(BUILD)/test_core
	./$(BUILD)/test_chan
	./$(BUILD)/test_store
	python3 -m unittest discover -s host/tests -v

clean:
	rm -rf build
