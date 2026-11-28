# lattice-extensions — optional extras for the lattice compositor
PREFIX ?= $(HOME)/.local
BINDIR  = $(PREFIX)/bin
DATADIR = $(PREFIX)/share

all: bar

bar:
	$(MAKE) -C bar

test:
	$(MAKE) -C settings test

install: all
	$(MAKE) -C bar install PREFIX=$(PREFIX)
	install -Dm755 bar/lattice-status $(BINDIR)/lattice-status
	install -Dm755 session/lattice-session $(BINDIR)/lattice-session
	mkdir -p $(DATADIR)/lattice-extensions
	sed 's|@BINDIR@|$(BINDIR)|' session/lattice.desktop.in > $(DATADIR)/lattice-extensions/lattice.desktop
	chmod 644 $(DATADIR)/lattice-extensions/lattice.desktop

clean:
	$(MAKE) -C bar clean

.PHONY: all bar test install clean
