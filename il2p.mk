# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The PACKET/P Authors
# For a project's Makefile (libil2p as a git submodule, or a copy):
#   include path/to/libil2p/il2p.mk
#   SRC    += $(IL2P_SRC)          the two .c files
#   CFLAGS += $(IL2P_INC)          -I for the headers
# $(IL2P_HDR) lists the headers (for dependencies). IL2P_DIR is where this file is, unless set before the include.
IL2P_DIR ?= $(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
IL2P_SRC := $(IL2P_DIR)/src/il2p.c $(IL2P_DIR)/src/pkt_il2p_rx.c
IL2P_HDR := $(IL2P_DIR)/src/il2p.h $(IL2P_DIR)/src/pkt_il2p_rx.h $(IL2P_DIR)/src/pkt_limits.h
IL2P_INC := -I$(IL2P_DIR)/src
