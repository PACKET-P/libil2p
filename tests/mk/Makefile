# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The PACKET/P Authors
# il2p.mk as a project uses it: included from another directory, one frame encoded and found again
include ../../il2p.mk
B = ../../build
$(B)/mk_example: main.c $(IL2P_SRC) $(IL2P_HDR)
	mkdir -p $(B)
	$(CC) -std=c99 -Wall -Wextra -Werror $(IL2P_INC) -o $@ main.c $(IL2P_SRC)
	$@
