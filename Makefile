# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The PACKET/P Authors
# libil2p: IL2P (Improved Layer 2 Protocol) for small systems. Plain C99, standard headers only, no heap.
#   make              libil2p.a
#   make test         the unit tests (with ASan and UBSan; SAN= to build without them)
#   make xcheck       the cross-check against Nino Carrillo's il2p-test (tools/fetch-il2p-test.sh first)
CC      ?= cc
AR      ?= ar
SAN     ?= -fsanitize=address,undefined
CFLAGS  ?= -O2 -g
WARN     = -std=c99 -Wall -Wextra -Werror -Wshadow -Wconversion -Wno-sign-conversion
B        = build
SRC      = src/il2p.c src/pkt_il2p_rx.c
HDR      = src/il2p.h src/pkt_il2p_rx.h src/pkt_limits.h
IL2P_TEST ?= third_party/il2p-test

all: $(B)/libil2p.a

$(B)/%.o: src/%.c $(HDR) | $(B)
	$(CC) $(CFLAGS) $(WARN) -Isrc -c -o $@ $<

$(B)/libil2p.a: $(B)/il2p.o $(B)/pkt_il2p_rx.o
	$(AR) rcs $@ $^

$(B)/test_%: tests/test_%.c $(SRC) $(HDR) | $(B)
	$(CC) $(CFLAGS) $(SAN) -std=c99 -Wall -Wextra -Werror -Isrc -o $@ $< $(SRC)

test: $(B)/test_il2p $(B)/test_il2p_rx
	$(B)/test_il2p
	$(B)/test_il2p_rx
	$(MAKE) -s -C tests/mk

# il2p-test's sources, less its main(); its own warnings aren't ours to fix
NINO_SRC = $(filter-out %/main.c,$(wildcard $(IL2P_TEST)/src/*.c))
$(B)/xcheck_il2p_test: tests/xcheck_il2p_test.c $(SRC) $(HDR) | $(B)
	@[ -f $(IL2P_TEST)/src/il2p.h ] || { echo "no $(IL2P_TEST): run tools/fetch-il2p-test.sh"; exit 1; }
	$(CC) $(CFLAGS) $(SAN) -std=gnu99 -w -Isrc '-DIL2P_TEST_IL2P_H="$(abspath $(IL2P_TEST))/src/il2p.h"' \
		'-DIL2P_TEST_KISS_H="$(abspath $(IL2P_TEST))/src/kiss-frame-handlers.h"' -o $@ $< $(SRC) $(NINO_SRC) -lm

xcheck: $(B)/xcheck_il2p_test
	$(B)/xcheck_il2p_test

$(B):
	mkdir -p $@

clean:
	rm -rf $(B)

.PHONY: all test xcheck clean
