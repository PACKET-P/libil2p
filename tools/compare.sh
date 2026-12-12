#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The PACKET/P Authors
# Show how a project's copy of the IL2P files differs from this library's: tools/compare.sh DIR (the folder that
# holds the project's il2p.c and pkt_il2p_rx.c, e.g. ../DM32-packet/src/pkt). Nothing printed: the same.
set -eu
[ $# = 1 ] || { echo "usage: tools/compare.sh DIR"; exit 2; }
cd "$(dirname "$0")/.."
for f in il2p.c il2p.h pkt_il2p_rx.c pkt_il2p_rx.h pkt_limits.h; do
	if [ -f "$1/$f" ]; then diff -u "$1/$f" "src/$f" || true; else echo "$f: not in $1"; fi
done
