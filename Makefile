# SentinelLog - Linux dev build and tests.  QNX build: scripts/build-qnx.sh
CC      ?= gcc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L
CORE    = core/sha256.c core/hashchain.c core/ewma.c
BUILD   = build/linux

.PHONY: all test clean

APPS    = $(BUILD)/sensor_sim $(BUILD)/watchdog $(BUILD)/cpu_hog

all: $(BUILD)/test_core $(BUILD)/chaincat $(BUILD)/test_chan $(BUILD)/test_store $(APPS)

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

# Apps (agent B). Portable C99 + plat.h; linked here against the POSIX dev stand-in.
$(BUILD)/sensor_sim: apps/sensor_sim/sensor_sim.c apps/common/sl_msg.h platform/plat_posix.c platform/plat.h | $(BUILD)
	$(CC) $(CFLAGS) -pthread -o $@ apps/sensor_sim/sensor_sim.c platform/plat_posix.c -lm

$(BUILD)/cpu_hog: apps/cpu_hog/cpu_hog.c apps/common/sl_sched.h platform/plat_posix.c platform/plat.h | $(BUILD)
	$(CC) $(CFLAGS) -pthread -o $@ apps/cpu_hog/cpu_hog.c platform/plat_posix.c -lm

$(BUILD)/watchdog: apps/watchdog/watchdog.c apps/common/sl_msg.h core/ewma.c platform/plat_posix.c platform/plat.h | $(BUILD)
	$(CC) $(CFLAGS) -pthread -o $@ apps/watchdog/watchdog.c core/ewma.c platform/plat_posix.c -lm

test: $(BUILD)/test_core $(BUILD)/chaincat $(BUILD)/test_chan $(BUILD)/test_store $(APPS)
	./$(BUILD)/test_core
	./$(BUILD)/test_chan
	./$(BUILD)/test_store
	bash apps/tests/e2e_linux.sh $(BUILD)
	python3 -m unittest discover -s host/tests -v

clean:
	rm -rf build
