# lattice-settings
PREFIX  ?= $(HOME)/.local
PKG_CONFIG ?= pkg-config
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Icore \
	-DLS_DATADIR=\"$(PREFIX)/share/lattice-settings\"
CORE_PKGS = glib-2.0 gio-2.0 xkbcommon
CORE_SRC  = core/settings.c core/keys.c core/generate.c core/apply.c core/porting.c
TEST_SRC  = tests/test_core.c tests/test_apply.c

all:

tests/run-tests: $(CORE_SRC) $(TEST_SRC) core/*.h
	$(CC) $(CFLAGS) -o $@ $(CORE_SRC) $(TEST_SRC) `$(PKG_CONFIG) --cflags --libs $(CORE_PKGS)`

LATTICE_SRC ?= $(HOME)/lattice
test: tests/run-tests
	LATTICE_SRC=$(LATTICE_SRC) LATTICE_SETTINGS_DATA=$(CURDIR)/data ./tests/run-tests

clean:
	rm -f tests/run-tests

.PHONY: all test clean
