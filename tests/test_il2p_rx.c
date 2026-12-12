// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The PACKET/P Authors
// The bit-stream receiver (pkt_il2p_rx.c) and the burst builder: frames found in bursts, either sense, sync words
// with bits wrong, payload errors fixed by Reed-Solomon, the 4-level (dibit) sync and its inversion, noise alone,
// reset, and the builder's limits.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pkt_il2p_rx.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
	printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t rng = 777;
static uint32_t rnd(void)
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return rng;
}

// A UI frame from Q1ABC-1 to APZTST with `text`
static size_t ui_frame(uint8_t *f, const char *text)
{
	static const char *calls[2] = { "APZTST", "Q1ABC " };
	size_t n = 0;
	for (int a = 0; a < 2; a++) {
		for (int i = 0; i < 6; i++)
			f[n++] = (uint8_t)(calls[a][i] << 1);
		f[n++] = (uint8_t)(0x60 | (a ? 1u << 1 : 0u) | (a ? 1u : 0u));	// SSID 0 / 1, the last address bit
	}
	f[n++] = 0x03;	// UI
	f[n++] = 0xF0;	// no layer 3
	size_t l = strlen(text);
	memcpy(f + n, text, l);
	return n + l;
}

static struct {
	int n;
	uint8_t f[4][PKT_AX25_MAX];
	size_t len[4];
} got;

static void on_frame(const uint8_t *ax25, size_t n, void *ctx)
{
	(void)ctx;
	if (got.n < 4) {
		memcpy(got.f[got.n], ax25, n);
		got.len[got.n] = n;
	}
	got.n++;
}

// Bytes in, MSB first; xr flips every byte (an inverted channel: 0xFF two-level, 0xAA four-level)
static void feed(pkt_il2p_rx_t *r, const uint8_t *b, size_t n, uint8_t xr)
{
	for (size_t i = 0; i < n; i++) {
		uint8_t x = b[i] ^ xr;
		for (int k = 7; k >= 0; k--)
			pkt_il2p_rx_bit(r, (x >> k) & 1u);
	}
}

static uint8_t buf[2 * (PKT_IL2P_ENC_MAX + 8u) + 64u];

int main(void)
{
	pkt_il2p_rx_t r;
	uint8_t f1[PKT_AX25_MAX], f2[PKT_AX25_MAX];
	size_t n1 = ui_frame(f1, ">first frame of the burst");
	size_t n2 = ui_frame(f2, ">and a second, longer one to take more than one payload block: 0123456789 "
				 "abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789");
	const uint8_t *fr[2] = { f1, f2 };
	const size_t ln[2] = { n1, n2 };
	size_t b = pkt_il2p_burst(fr, ln, 2, 0x55, 8, 2, buf, sizeof buf);
	CHECK(b > 0, "a burst of two frames builds");

	// Both frames from the burst, byte for byte
	pkt_il2p_rx_init(&r, true, on_frame, NULL);
	got.n = 0;
	feed(&r, buf, b, 0x00);
	CHECK(got.n == 2 && got.len[0] == n1 && memcmp(got.f[0], f1, n1) == 0 && got.len[1] == n2 &&
	      memcmp(got.f[1], f2, n2) == 0, "both frames, as sent (%d)", got.n);
	CHECK(r.frames == 2 && r.bad_frames == 0 && r.fixed == 0, "counters: 2 frames, none fixed");
	CHECK(!pkt_il2p_rx_busy(&r), "hunting again after the burst");

	// An inverted channel: found by the inverted sync, read upside down
	pkt_il2p_rx_init(&r, true, on_frame, NULL);
	got.n = 0;
	feed(&r, buf, b, 0xFF);
	CHECK(got.n == 2 && memcmp(got.f[1], f2, n2) == 0, "inverted: both frames (%d)", got.n);

	// The sync with one bit wrong is taken (max_err 1), with two it isn't
	size_t s0 = 8;	// the first sync's first byte
	uint8_t one[sizeof buf];
	memcpy(one, buf, b);
	one[s0] ^= 0x01;
	pkt_il2p_rx_init(&r, true, on_frame, NULL);
	got.n = 0;
	feed(&r, one, b, 0x00);
	CHECK(got.n == 2, "one bit wrong in the sync: still found (%d)", got.n);
	one[s0 + 1] ^= 0x10;
	pkt_il2p_rx_init(&r, true, on_frame, NULL);
	got.n = 0;
	feed(&r, one, b, 0x00);
	CHECK(got.n == 1 && memcmp(got.f[0], f2, n2) == 0, "two bits wrong: the first frame lost, the second found (%d)",
	      got.n);

	// Payload errors within Reed-Solomon's reach (8 of 16 parity bytes: 4 a block) are fixed and counted
	uint8_t bad[sizeof buf];
	memcpy(bad, buf, b);
	size_t p0 = s0 + 3u + IL2P_HDR_ENC;	// the first frame's payload
	bad[p0 + 1] ^= 0x5A;
	bad[p0 + 7] ^= 0xFF;
	bad[p0 + 12] ^= 0x01;
	pkt_il2p_rx_init(&r, true, on_frame, NULL);
	got.n = 0;
	feed(&r, bad, b, 0x00);
	CHECK(got.n == 2 && memcmp(got.f[0], f1, n1) == 0 && r.fixed >= 3, "3 byte errors fixed (fixed %u)",
	      (unsigned)r.fixed);
	// Too many in one block: that frame is lost, counted, and the next one is still found
	for (int i = 0; i < 12; i++)
		bad[p0 + (size_t)i] ^= 0xA5;
	pkt_il2p_rx_init(&r, true, on_frame, NULL);
	got.n = 0;
	feed(&r, bad, b, 0x00);
	CHECK(got.n == 1 && r.bad_frames == 1 && memcmp(got.f[0], f2, n2) == 0,
	      "past RS's reach: one bad frame, the next found (%d, bad %u)", got.n, (unsigned)r.bad_frames);

	// The 4-level sync: 32 bits 5D 57 DF 7F as dibits; an inverted 4-level channel flips each symbol's first bit
	static const uint8_t c4sync[4] = { 0x5D, 0x57, 0xDF, 0x7F };
	size_t n = 0;
	memset(buf, 0x77, 6);
	n = 6;
	memcpy(buf + n, c4sync, 4);
	n += 4;
	size_t e = il2p_encode(f2, n2, true, true, buf + n, sizeof buf - n);
	CHECK(e > 0, "encodes");
	n += e;
	memset(buf + n, 0x77, 4);
	n += 4;
	for (int inv = 0; inv < 2; inv++) {
		pkt_il2p_rx_init(&r, true, on_frame, NULL);
		pkt_il2p_rx_sync(&r, 0x5D57DF7Fu, 32, 0xAA, 1);
		got.n = 0;
		feed(&r, buf, n, inv ? 0xAA : 0x00);
		CHECK(got.n == 1 && got.len[0] == n2 && memcmp(got.f[0], f2, n2) == 0, "4-level sync%s: found (%d)",
		      inv ? ", inverted" : "", got.n);
	}

	// Noise alone: no frames (a sync by chance is followed by a header that doesn't decode)
	pkt_il2p_rx_init(&r, true, on_frame, NULL);
	got.n = 0;
	for (int i = 0; i < 400000; i++)
		pkt_il2p_rx_bit(&r, rnd() & 1u);
	CHECK(got.n == 0 && r.frames == 0, "400k random bits: no frames (false syncs %u, bad headers %u)",
	      (unsigned)(r.syncs + r.bad_headers), (unsigned)r.bad_headers);

	// Reset mid-frame: hunting again, and the next whole frame is found
	b = pkt_il2p_burst(fr, ln, 1, 0x55, 8, 2, buf, sizeof buf);
	pkt_il2p_rx_init(&r, true, on_frame, NULL);
	got.n = 0;
	feed(&r, buf, 20, 0x00);
	CHECK(pkt_il2p_rx_busy(&r), "busy after the sync");
	pkt_il2p_rx_reset(&r);
	CHECK(!pkt_il2p_rx_busy(&r), "reset: hunting");
	feed(&r, buf, b, 0x00);
	CHECK(got.n == 1 && memcmp(got.f[0], f1, n1) == 0, "the next frame after a reset (%d)", got.n);

	// The builder's limits: a frame over PKT_AX25_MAX, or no room, gives 0
	static uint8_t big[PKT_AX25_MAX + 1];
	memcpy(big, f1, n1);
	const uint8_t *fb[1] = { big };
	const size_t lb[1] = { sizeof big };
	CHECK(pkt_il2p_burst(fb, lb, 1, 0x55, 8, 2, buf, sizeof buf) == 0, "a frame over PKT_AX25_MAX: 0");
	CHECK(pkt_il2p_burst(fr, ln, 1, 0x55, 8, 2, buf, 20) == 0, "no room: 0");

	printf("%s: %d checks, %d failed\n", fails ? "FAIL" : "PASS", checks, fails);
	return fails != 0;
}
