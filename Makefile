# lattice-extensions — optional extras for the lattice compositor
PREFIX ?= $(HOME)/.local
BINDIR  = $(PREFIX)/bin
DATADIR = $(PREFIX)/share

all: bar settings

settings:
	$(MAKE) -C settings

bar:
	$(MAKE) -C bar

test:
	$(MAKE) -C settings test

install: all
	$(MAKE) -C bar install PREFIX=$(PREFIX)
	$(MAKE) -C settings install PREFIX=$(PREFIX)
	install -Dm755 bar/lattice-status $(BINDIR)/lattice-status
	install -Dm755 session/lattice-session $(BINDIR)/lattice-session
	install -Dm644 session/dbus/org.freedesktop.secrets.service $(DATADIR)/dbus-1/services/org.freedesktop.secrets.service
	mkdir -p $(DATADIR)/lattice-extensions
	sed 's|@BINDIR@|$(BINDIR)|' session/lattice.desktop.in > $(DATADIR)/lattice-extensions/lattice.desktop
	chmod 644 $(DATADIR)/lattice-extensions/lattice.desktop

clean:
	$(MAKE) -C bar clean
	$(MAKE) -C settings clean

.PHONY: all bar settings test install clean
