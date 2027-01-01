UNAME := $(shell uname -s)
CC ?= cc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2
CFLAGS += -fPIC -std=c11 -Wall -Wextra -Wno-cast-function-type
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
DEPS_CFLAGS ?= $(shell $(PKG_CONFIG_ENV) $(PKG_CONFIG) --cflags libwebsockets jansson)
DEPS_LIBS ?= $(shell $(PKG_CONFIG_ENV) $(PKG_CONFIG) --libs libwebsockets jansson)

ifeq ($(UNAME),Darwin)
# libwebsockets headers use Darwin/BSD networking types and include OpenSSL.
# Homebrew's OpenSSL is keg-only, so its headers are not on the default path.
CPPFLAGS += -D_DARWIN_C_SOURCE
HOMEBREW ?= brew
BREW_PREFIX ?= $(shell $(HOMEBREW) --prefix 2>/dev/null)
OPENSSL_PREFIX ?= $(shell $(HOMEBREW) --prefix openssl@3 2>/dev/null)
ifneq ($(strip $(OPENSSL_PREFIX)),)
CPPFLAGS += -I"$(OPENSSL_PREFIX)/include"
endif
# Discover the Homebrew pkg-config files even when the shell has no custom
# PKG_CONFIG_PATH. Preserve existing paths (e.g. custom installations).
ifneq ($(strip $(BREW_PREFIX)),)
BREW_PKG_CONFIG_PATH := $(BREW_PREFIX)/opt/libwebsockets/lib/pkgconfig:$(BREW_PREFIX)/opt/jansson/lib/pkgconfig
PKG_CONFIG_ENV := PKG_CONFIG_PATH="$(BREW_PKG_CONFIG_PATH)$(if $(PKG_CONFIG_PATH),:$(PKG_CONFIG_PATH))"
endif
PD_APP ?= /Applications/Pd.app
PD_INCLUDE ?= $(PD_APP)/Contents/Resources/src
TARGET = wsjson.pd_darwin
BUNDLE = -bundle -undefined dynamic_lookup
else
PD_INCLUDE ?= /usr/include/pd
TARGET = wsjson.pd_linux
BUNDLE = -shared
endif

INSTALL_DIR ?= $(HOME)/Documents/Pd/externals/wsjson
SOURCES = wsjson.c ws_client.c json_decode.c netchimes_pd.c netchimes_protocol.c
HEADERS = ws_client.h netchimes_protocol.h

.PHONY: all install clean test
all: $(TARGET)

$(TARGET): $(SOURCES) $(HEADERS) Makefile
	@test -f "$(PD_INCLUDE)/m_pd.h" || (echo "m_pd.h not found: set PD_INCLUDE=/path/to/pd/src"; exit 1)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I"$(PD_INCLUDE)" $(DEPS_CFLAGS) $(BUNDLE) $(LDFLAGS) -o "$@" $(SOURCES) $(DEPS_LIBS) -pthread -lm

tests/test_json: tests/test_json.c json_decode.c $(HEADERS) Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. $(DEPS_CFLAGS) $(LDFLAGS) -o "$@" tests/test_json.c json_decode.c $(DEPS_LIBS) -lm

tests/test_netchimes: tests/test_netchimes.c netchimes_protocol.c $(HEADERS) Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. $(DEPS_CFLAGS) $(LDFLAGS) -o "$@" tests/test_netchimes.c netchimes_protocol.c $(DEPS_LIBS) -lm

tests/test_session: tests/test_session.c netchimes_pd.c netchimes_protocol.c $(HEADERS) Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. -I"$(PD_INCLUDE)" $(DEPS_CFLAGS) $(LDFLAGS) -o "$@" tests/test_session.c netchimes_protocol.c $(DEPS_LIBS) -lm

test: tests/test_json tests/test_netchimes tests/test_session
	./tests/test_json
	./tests/test_netchimes
	./tests/test_session

install: $(TARGET)
	mkdir -p "$(INSTALL_DIR)"
	cp "$(TARGET)" wsjson-help.pd README.md "$(INSTALL_DIR)/"
	cp ../../abstractions/netchimes/netchimes.pd ../../abstractions/netchimes/netchimes-help.pd ../../abstractions/netchimes/netchimesQuery.pd ../../abstractions/netchimes/netchimesQuery-help.pd "$(INSTALL_DIR)/"
	cp ../../abstractions/netchimes/README.md "$(INSTALL_DIR)/netchimes-README.md"

clean:
	rm -f wsjson.pd_darwin wsjson.pd_linux tests/test_json tests/test_netchimes tests/test_session
