UNAME := $(shell uname -s)
CC ?= cc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2
CFLAGS += -fPIC -std=c11 -Wall -Wextra -Wno-cast-function-type
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
DEPS_CFLAGS ?= $(shell $(PKG_CONFIG) --cflags libwebsockets jansson)
DEPS_LIBS ?= $(shell $(PKG_CONFIG) --libs libwebsockets jansson)

ifeq ($(UNAME),Darwin)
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
SOURCES = wsjson.c ws_client.c json_decode.c
HEADERS = ws_client.h

.PHONY: all install clean test
all: $(TARGET)

$(TARGET): $(SOURCES) $(HEADERS)
	@test -f "$(PD_INCLUDE)/m_pd.h" || (echo "m_pd.h not found: set PD_INCLUDE=/path/to/pd/src"; exit 1)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I"$(PD_INCLUDE)" $(DEPS_CFLAGS) $(BUNDLE) $(LDFLAGS) -o "$@" $(SOURCES) $(DEPS_LIBS) -pthread -lm

tests/test_json: tests/test_json.c json_decode.c $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. $(DEPS_CFLAGS) $(LDFLAGS) -o "$@" tests/test_json.c json_decode.c $(DEPS_LIBS) -lm

test: tests/test_json
	./tests/test_json

install: $(TARGET)
	mkdir -p "$(INSTALL_DIR)"
	cp "$(TARGET)" wsjson-help.pd README.md "$(INSTALL_DIR)/"

clean:
	rm -f wsjson.pd_darwin wsjson.pd_linux tests/test_json
