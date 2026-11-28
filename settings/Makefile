# lattice-settings
PREFIX  ?= $(HOME)/.local
PKG_CONFIG ?= pkg-config
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Icore \
	-DLS_DATADIR=\"$(PREFIX)/share/lattice-settings\"
CORE_PKGS = glib-2.0 gio-2.0 xkbcommon
CORE_SRC  = core/settings.c core/keys.c core/generate.c core/apply.c core/porting.c
TEST_SRC  = tests/test_core.c tests/test_apply.c
UI_PKGS   = gtk4 libsoup-3.0
UI_SRC    = ui/main.c ui/page_keybinds.c ui/page_apps.c ui/page_appearance.c ui/page_porting.c ui/page_gestures.c

all: lattice-settings

lattice-settings: $(CORE_SRC) $(UI_SRC) core/*.h ui/ui.h
	$(CC) $(CFLAGS) -Iui -o $@ $(CORE_SRC) $(UI_SRC) `$(PKG_CONFIG) --cflags --libs $(CORE_PKGS) $(UI_PKGS)`

install: lattice-settings
	install -Dm755 lattice-settings $(PREFIX)/bin/lattice-settings
	install -Dm644 data/defaults.conf $(PREFIX)/share/lattice-settings/defaults.conf
	install -Dm644 data/lattice-settings.desktop $(PREFIX)/share/applications/lattice-settings.desktop

tests/run-tests: $(CORE_SRC) $(TEST_SRC) core/*.h
	$(CC) $(CFLAGS) -o $@ $(CORE_SRC) $(TEST_SRC) `$(PKG_CONFIG) --cflags --libs $(CORE_PKGS)`

LATTICE_SRC ?= $(HOME)/lattice
test: tests/run-tests
	LATTICE_SRC=$(LATTICE_SRC) LATTICE_SETTINGS_DATA=$(CURDIR)/data ./tests/run-tests

clean:
	rm -f tests/run-tests lattice-settings

.PHONY: all test clean install
