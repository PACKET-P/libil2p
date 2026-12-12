#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The PACKET/P Authors
# Fetch Nino Carrillo's il2p-test (BSD-3-Clause; IL2P's author's reference implementation) at the pinned commit into
# third_party/il2p-test, for `make xcheck`. It is never part of the library.
set -eu
cd "$(dirname "$0")/.."
PIN=87145b8
D=third_party/il2p-test
[ -d $D/.git ] || git clone -q https://github.com/ninocarrillo/il2p-test $D
git -C $D fetch -q origin
git -C $D checkout -q $PIN
echo "il2p-test at $(git -C $D log -1 --format='%h %cs')"
