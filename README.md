<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The PACKET/P Authors -->
# libil2p

IL2P (Improved Layer 2 Protocol, draft v0.6) for small systems: encode and decode AX.25 frames as IL2P with
Reed-Solomon FEC and the CRC trailer, and find IL2P frames in a received bit stream. Plain C99 with standard headers
only, no heap, no OS.

It runs on air in two TNCs today, which talk to each other:
- **PACKET/P**, the packet firmware for the Baofeng DM-32UV (C-SKY CK803), in every IL2P mode it carries;
- **PACKET-HS-7021**, KISS TNC firmware for the MMDVM_HS hat (STM32F103 with an ADF7021).

IL2P was designed by Nino Carrillo, KK4HEJ. This is an independent implementation, checked against the
specification's own examples and against Nino's reference implementation (below).

## What's in it

| File | What |
|---|---|
| `src/il2p.c`, `src/il2p.h` | The codec: `il2p_encode` (an AX.25 frame to IL2P, translated header or transparent), `il2p_header` and `il2p_frame` (decode, correcting what Reed-Solomon can), plus the scrambler, RS, Hamming and CRC building blocks |
| `src/pkt_il2p_rx.c`, `src/pkt_il2p_rx.h` | The receiver for a bit stream: hunts the sync word in either sense with bits wrong (IL2P's 24-bit word, or a 4-level channel's 32-bit dibit word), reads the header and the frame, and calls back with each AX.25 frame. Also `pkt_il2p_burst`, which builds a transmit burst (preamble, sync, IL2P+CRC per frame) |
| `src/pkt_limits.h` | `PKT_AX25_MAX`, the longest AX.25 frame the receiver keeps (400 by default; define it to change it) and the buffer size that follows from it |

AX.25 frames go in and come out without the FCS. The receiver keeps one frame's buffer in its state
(`pkt_il2p_rx_t`, about 500 bytes at the default `PKT_AX25_MAX`) and decodes into a static buffer, so run one decode at a time.

## Using it

Add it to a project as a git submodule, pinned to a commit or a tag:

```
git submodule add https://github.com/PACKET-P/libil2p deps/libil2p
```

From a Makefile, `il2p.mk` gives the file lists:

```make
include deps/libil2p/il2p.mk
SRC    += $(IL2P_SRC)
CFLAGS += $(IL2P_INC)
```

Any other build: compile `src/il2p.c` and `src/pkt_il2p_rx.c` with `src/` on the include path, or link `libil2p.a`
(`make`).

```c
#include "il2p.h"

uint8_t out[IL2P_ENC_MAX];
size_t n = il2p_encode(ax25, ax25_len, true /* 16 parity bytes a block, as NinoTNC */, true /* CRC */, out, sizeof out);
// send IL2P_SYNC_WORD (24 bits, MSB first), then out[0..n)
```

```c
#include "pkt_il2p_rx.h"

static void on_frame(const uint8_t *ax25, size_t n, void *ctx) { /* an AX.25 frame, no FCS */ }

pkt_il2p_rx_t rx;
pkt_il2p_rx_init(&rx, true /* IL2P+CRC */, on_frame, NULL);
// for a 4-level channel: pkt_il2p_rx_sync(&rx, 0x5D57DF7Fu, 32, 0xAA, 1);
pkt_il2p_rx_bit(&rx, bit);   // each received bit, as on air
```

`pkt_cap_event(uint8_t why)` is an optional hook: define it and the receiver calls it after each sync with what came
of it (2 a bad header, 3 a bad frame, 4 a good frame). It is a weak symbol, so GCC or Clang is needed.

## Interoperability

IL2P implementations differ on a few points the draft leaves open. Checked on 2026-12-12 against Nino Carrillo's
il2p-test and pymodem (the NinoTNC's author) and Dire Wolf:

| Point | il2p-test, pymodem | Dire Wolf | libil2p |
|---|---|---|---|
| Header byte 0 bit 7 (reserved in v0.6) | sent clear, ignored | the FEC level (1 = 16 parity symbols) | sent set, so Dire Wolf reads maximum FEC; ignored on receive (every sender uses maximum FEC) |
| IL2P PID code 2, "AX.25 layer 3" | sent for 0x10, read as 0x10 | sent for yy10yyyy and yy01yyyy, read as 0x20 | never sent (those frames go whole); read as 0x10 |
| PID codes 7-A ("Future" in v0.6) | 0xC3, 0xC4, 0xCA, 0xCB | read as 0xF0 | never sent (those frames go whole); read as 0xC3, 0xC4, 0xCA, 0xCB |
| SSID bytes with a reserved bit clear (DAMA and others) | whole | not checked | whole |
| An I frame sent as a response (not valid AX.25) | translated as a command, so its CRC then fails at every receiver | not checked | whole |

So a frame libil2p sends always comes back exactly, at every receiver: where the families would decode a translated
header differently, the frame goes whole (type 0) instead, which costs about two bytes. `tests/test_il2p.c` holds
these rules, and the cross-check below proves the rest bit for bit.

## Tests

```
make test                       # the codec and the receiver (ASan and UBSan on; SAN= without)
tools/fetch-il2p-test.sh        # Nino Carrillo's il2p-test at a pinned commit, into third_party/ (not committed)
make xcheck                     # random frames encoded by both: the same encoding, and each decodes the other's
```

- `tests/test_il2p.c`: Reed-Solomon correction limits, round trips over every frame shape, and byte-exact agreement
  with the IL2P specification's example packets and Hamming table, both ways.
- `tests/test_il2p_rx.c`: bursts of several frames, an inverted channel, sync words with bits wrong, payload errors
  fixed, the 4-level sync either way up, noise alone, reset, and the burst builder's limits.
- `tests/xcheck_il2p_test.c`: against [il2p-test](https://github.com/ninocarrillo/il2p-test) (BSD-3-Clause), IL2P's
  author's reference implementation in C.

## Keeping copies in step

Projects that carry their own copy of these files can check it against the library with
`tools/compare.sh DIR` (nothing printed: the same).

## Where it came from

Split out of PACKET/P (DM32-packet `src/pkt`, at its commit 3f8cf4e) on 2026-12-12. Changes since:
- the sync hunter no longer needs PACKET/P's `pkt_cap.h` for its hook's event numbers;
- the type 1 header rules and PID table in "Interoperability" above, found by the cross-check against il2p-test.

File and function names are kept, so PACKET/P and PACKET-HS-7021 can take this library in place of their copies
without code changes.

## Licence

MIT (`LICENSE`).
