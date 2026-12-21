# macOS: use Xcode Command Line Tools + Homebrew dependencies.
# Linux target is included for development/test convenience.
UNAME := $(shell uname -s)
CC ?= cc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2
CFLAGS += -fPIC -std=c11 -Wall -Wextra -Wno-cast-function-type
CPPFLAGS += -D_POSIX_C_SOURCE=200809L

ifeq ($(UNAME),Darwin)
PD_APP ?= /Applications/Pd.app
PD_INCLUDE ?= $(PD_APP)/Contents/Resources/src
LAME_PREFIX ?= $(shell brew --prefix lame 2>/dev/null)
DEPS_CFLAGS ?= $(shell $(PKG_CONFIG) --cflags shout vorbisenc ogg) -I$(LAME_PREFIX)/include
DEPS_LIBS ?= $(shell $(PKG_CONFIG) --libs shout vorbisenc vorbis ogg) -L$(LAME_PREFIX)/lib -lmp3lame
TARGET = icecast~.pd_darwin
BUNDLE = -bundle -undefined dynamic_lookup
INSTALL_DIR ?= $(HOME)/Documents/Pd/externals/icecast~
else
PD_INCLUDE ?= /usr/include/pd
DEPS_CFLAGS ?= $(shell $(PKG_CONFIG) --cflags shout vorbisenc ogg)
DEPS_LIBS ?= $(shell $(PKG_CONFIG) --libs shout vorbisenc vorbis ogg) -lmp3lame
TARGET = icecast~.pd_linux
BUNDLE = -shared
INSTALL_DIR ?= $(HOME)/Documents/Pd/externals/icecast~
endif

SOURCES = icecast~.c stream.c encoder.c
HEADERS = stream.h ring.h encoder.h

.PHONY: all clean install test
all: $(TARGET)

$(TARGET): $(SOURCES) $(HEADERS)
	@test -f "$(PD_INCLUDE)/m_pd.h" || (echo "m_pd.h not found: set PD_INCLUDE=/path/to/pd/src"; exit 1)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I"$(PD_INCLUDE)" $(DEPS_CFLAGS) $(BUNDLE) $(LDFLAGS) -o "$@" $(SOURCES) $(DEPS_LIBS) -pthread -lm

tests/test_encoder: tests/test_encoder.c encoder.c encoder.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. $(DEPS_CFLAGS) $(LDFLAGS) -o "$@" tests/test_encoder.c encoder.c $(DEPS_LIBS) -pthread -lm

tests/test_ring: tests/test_ring.c ring.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. $(LDFLAGS) -o "$@" tests/test_ring.c -pthread

test: tests/test_encoder tests/test_ring
	./tests/test_ring
	./tests/test_encoder

install: $(TARGET)
	mkdir -p "$(INSTALL_DIR)"
	cp "$(TARGET)" icecast~-help.pd README.md "$(INSTALL_DIR)/"

clean:
	rm -f icecast~.pd_darwin icecast~.pd_linux tests/test_encoder tests/test_ring tests/test-*.mp3 tests/test-*.ogg
