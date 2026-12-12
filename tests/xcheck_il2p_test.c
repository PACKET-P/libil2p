// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The PACKET/P Authors
// Cross-check against Nino Carrillo's (KK4HEJ, IL2P's author) reference C implementation, il2p-test
// (github.com/ninocarrillo/il2p-test, BSD-3-Clause; fetched by tools/fetch-il2p-test.sh, not part of this library).
// Random AX.25 frames of every kind (UI, I, S, U; translatable headers and ones sent transparent; payloads from
// empty to the IL2P maximum), each encoded by both: the bytes must match, and each decoder must read the other's.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "il2p.h"		// ours (-I src)
#include IL2P_TEST_IL2P_H	// theirs: il2p-test/src/il2p.h (by path: the same file name as ours)
#include IL2P_TEST_KISS_H	// il2p-test/src/kiss-frame-handlers.h: RipAX25Header

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (fails < 20) { printf("FAIL %s:%d: ", __FILE__, \
	__LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t rng = 20261212;
static uint32_t rnd(void)
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return rng;
}

// An address field: 6 callsign characters (upper case and digits, or with lower case: not SIXBIT, so transparent),
// the SSID byte with C (or H) and the extension bit
static void addr(uint8_t *a, bool sixbit, bool c, bool last)
{
	static const char up[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
	unsigned len = 3u + rnd() % 4u;
	for (unsigned i = 0; i < 6; i++) {
		char ch = ' ';
		if (i < len)
			ch = sixbit ? up[rnd() % 36u] : (char)('a' + rnd() % 26u);
		a[i] = (uint8_t)(ch << 1);
	}
	a[6] = (uint8_t)(0x60u | ((rnd() % 16u) << 1) | (c ? 0x80u : 0u) | (last ? 1u : 0u));
}

static const uint8_t pids[] = { 0xF0, 0xCF, 0xCC, 0xCD, 0xCE, 0x08, 0x01, 0x06, 0x07, 0xC3, 0xC4, 0xCA, 0xCB, 0x10, 0x20,
				0x42 };

// PIDs il2p-test translates and we send whole (il2p.c encode_pid: the two IL2P families decode them differently)
static bool ours_whole(uint8_t pid)
{
	return pid == 0x10 || pid == 0xC3 || pid == 0xC4 || pid == 0xCA || pid == 0xCB;
}

// A random frame; *kind says what it is, for the messages
static size_t gen(uint8_t *f, const char **kind)
{
	size_t n = 0;
	bool sixbit = rnd() % 8u != 0u;
	bool cmd = rnd() & 1u;	// I frames are made commands below: AX.25 has no I responses
	unsigned digis = rnd() % 8u == 0u ? 1u + rnd() % 2u : 0u;	// digipeaters: IL2P sends these transparent
	addr(f, sixbit, cmd, false);
	addr(f + 7, true, !cmd, digis == 0u);
	if (rnd() % 16u == 0u)
		f[13] &= (uint8_t)~0x40u;	// a reserved bit clear (DAMA and others): not carried by a type 1 header
	n = 14;
	for (unsigned d = 0; d < digis; d++) {
		addr(f + n, true, false, d + 1u == digis);
		n += 7;
	}
	unsigned t = rnd() % 10u;
	unsigned payload = 0;
	bool pid = false;
	if (t < 4) {			// UI
		f[n++] = (uint8_t)(0x03u | ((rnd() & 1u) << 4));
		pid = true;
		payload = rnd() % 4u == 0u ? rnd() % 1000u : rnd() % 256u;
		*kind = "UI";
	} else if (t < 7) {		// I: a command
		f[6] |= 0x80u;
		f[13] &= 0x7Fu;
		f[n++] = (uint8_t)(((rnd() % 8u) << 5) | ((rnd() & 1u) << 4) | ((rnd() % 8u) << 1));
		pid = true;
		payload = rnd() % 300u;
		*kind = "I";
	} else if (t < 8) {		// S: RR, RNR, REJ, SREJ
		f[n++] = (uint8_t)(((rnd() % 8u) << 5) | ((rnd() & 1u) << 4) | ((rnd() % 4u) << 2) | 0x01u);
		*kind = "S";
	} else {			// U: SABM, DISC, DM, UA, FRMR, XID, TEST
		static const uint8_t u[] = { 0x2F, 0x43, 0x0F, 0x63, 0x87, 0xAF, 0xE3 };
		f[n++] = (uint8_t)(u[rnd() % sizeof u] | ((rnd() & 1u) << 4));
		if (f[n - 1] == 0x87 || (f[n - 1] & 0xEF) == 0xAF || (f[n - 1] & 0xEF) == 0xE3)
			payload = rnd() % 40u;	// FRMR, XID, TEST carry an information field
		*kind = "U";
	}
	if (pid)
		f[n++] = pids[rnd() % sizeof pids];
	if (n + payload > IL2P_PAYLOAD_MAX)
		payload = (unsigned)(IL2P_PAYLOAD_MAX - n);
	for (unsigned i = 0; i < payload; i++)
		f[n++] = (uint8_t)rnd();
	return n;
}

static void dump(const char *what, const uint8_t *p, size_t n)
{
	printf("%s", what);
	for (size_t i = 0; i < n; i++)
		printf("%02x", p[i]);
	printf("\n");
}

static IL2P_TRX_struct trx;
static KISS_struct kiss;
static uint8_t theirs[2048], ours[2048], back[2048], dec[2048];

int main(int argc, char **argv)
{
	int runs = argc > 1 ? atoi(argv[1]) : 3000;
	int same = 0, transparent = 0, chosen = 0;
	InitIL2P(&trx);			// TrailingCRC on: IL2P+CRC, as the NinoTNC modes send it
	for (int run = 0; run < runs; run++) {
		const char *kind = "";
		memset(&kiss, 0, sizeof kiss);
		kiss.OutputCount = (int16_t)gen(kiss.Output, &kind);
		size_t n = (size_t)kiss.OutputCount;
		RipAX25Header(&kiss);
		memset(trx.TXBuffer, 0, sizeof trx.TXBuffer);	// its encoder leaves bits a U frame doesn't use as they were
		int tn = IL2PBuildPacket(&kiss, theirs, &trx);
		CHECK(tn > 3, "run %d (%s, %zu bytes): il2p-test encodes", run, kind, n);
		if (tn <= 3)
			continue;
		transparent += trx.TransparentMode;
		// The same encoding: payload blocks and CRC byte for byte, headers bit for bit but for byte 0 bit 7 (ours sets
		// it for maximum FEC as Dire Wolf reads it; draft v0.6 and il2p-test leave it clear). Not for the PIDs we
		// deliberately send whole while il2p-test translates them: those must still decode both ways
		size_t on = il2p_encode(kiss.Output, n, true, true, ours, sizeof ours);
		bool has_pid = (kiss.Output[14] & 1u) == 0u || (kiss.Output[14] & 0xEFu) == 0x03u;
		bool differ_ok = !trx.TransparentMode && has_pid && ours_whole(kiss.Output[14 + 1]);
		if (differ_ok) {
			chosen++;
		} else {
			il2p_hdr_t ht, ho;
			bool hok = on == (size_t)tn - 3u && il2p_header(theirs + 3, true, &ht) >= 0 &&
				   il2p_header(ours, true, &ho) >= 0;
			if (hok) {
				ht.hdr[0] &= 0x7Fu;
				ho.hdr[0] &= 0x7Fu;
			}
			bool eq = hok && memcmp(ht.hdr, ho.hdr, IL2P_HDR_BYTES) == 0 &&
				  memcmp(ours + IL2P_HDR_ENC, theirs + 3 + IL2P_HDR_ENC, on - IL2P_HDR_ENC) == 0;
			CHECK(eq, "run %d (%s, %zu bytes%s): the same encoding (ours %zu, theirs %d)", run, kind, n,
			      trx.TransparentMode ? ", transparent" : "", on, tn - 3);
			same += eq;
			if (!eq && getenv("XDUMP") != NULL && fails <= atoi(getenv("XDUMP"))) {
				dump("  frame  ", kiss.Output, n < 24 ? n : 24);
				if (hok) {
					dump("  theirs plain ", ht.hdr, IL2P_HDR_BYTES);
					dump("  ours plain   ", ho.hdr, IL2P_HDR_BYTES);
				}
			}
		}
		// Ours reads theirs
		il2p_hdr_t h;
		int rest = il2p_header(theirs + 3, true, &h);
		int k = rest < 0 ? -1 : il2p_frame(&h, theirs + 3 + IL2P_HDR_ENC, true, dec, sizeof dec, NULL);
		CHECK(k == (int)n && memcmp(dec, kiss.Output, n) == 0, "run %d (%s): ours decodes theirs (%d)", run, kind,
		      k);
		if (k != (int)n && getenv("XDUMP") != NULL && fails <= atoi(getenv("XDUMP"))) {
			dump("  frame        ", kiss.Output, n < 20 ? n : 20);
			printf("  header %d type1 %d payload %u blocks %u; frame bytes %zu\n", rest, rest >= 0 && h.type1,
			       rest >= 0 ? h.payload : 0u, rest >= 0 ? h.blocks : 0u, n);
			if (rest >= 0)
				dump("  theirs plain ", h.hdr, IL2P_HDR_BYTES);
		}
		// Theirs reads ours (after the sync word, as it would come off the air)
		back[0] = (uint8_t)(IL2P_SYNC_WORD >> 16);
		back[1] = (uint8_t)(IL2P_SYNC_WORD >> 8);
		back[2] = (uint8_t)IL2P_SYNC_WORD;
		memcpy(back + 3, ours, on);
		memset(back + 3 + on, 0x55, 8);
		memset(dec, 0, n);
		trx.RXState = IL2P_RX_SEARCH;
		IL2PReceive(&trx, back, (int)(3u + on + 8u), dec);
		CHECK(trx.Result == 1 && memcmp(dec, kiss.Output, n) == 0, "run %d (%s): il2p-test decodes ours (result %d)",
		      run, kind, trx.Result);
	}
	printf("%d frames, %d of them transparent (il2p-test); %d encoded the same, %d sent whole by us by choice\n", runs,
	       transparent, same, chosen);
	printf("%s: %d checks, %d failed\n", fails ? "FAIL" : "PASS", checks, fails);
	return fails != 0;
}
