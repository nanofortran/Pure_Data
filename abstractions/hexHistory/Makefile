UNAME := $(shell uname -s)
CC ?= cc
CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra -Wno-cast-function-type -fPIC
ifeq ($(UNAME),Darwin)
PD_APP ?= /Applications/Pd.app
PD_INCLUDE ?= $(PD_APP)/Contents/Resources/src
TARGET := hexHistoryCore.pd_darwin
LINK := -bundle -undefined dynamic_lookup
else
PD_INCLUDE ?= /usr/include/pd
TARGET := hexHistoryCore.pd_linux
LINK := -shared
endif
INSTALL_DIR ?= $(HOME)/Documents/Pd/externals/hexHistory
.PHONY: all test clean install
all: $(TARGET)
$(TARGET): hexHistoryCore.c hex_history.c hex_history.h
	@test -f "$(PD_INCLUDE)/m_pd.h" || (echo "m_pd.h not found; set PD_INCLUDE to Pd's src directory"; exit 1)
	$(CC) $(CFLAGS) -I"$(PD_INCLUDE)" $(LINK) $(LDFLAGS) -o "$@" hexHistoryCore.c hex_history.c -lm
tests/test_core: tests/test_core.c hex_history.c hex_history.h
	$(CC) $(CFLAGS) -I. -o $@ tests/test_core.c hex_history.c -lm
test: tests/test_core
	./tests/test_core
install: $(TARGET)
	mkdir -p "$(INSTALL_DIR)"
	cp $(TARGET) *.pd README.md "$(INSTALL_DIR)/"
clean:
	rm -f hexHistoryCore.pd_darwin hexHistoryCore.pd_linux tests/test_core
