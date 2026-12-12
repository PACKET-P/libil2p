// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The PACKET/P Authors
// Built through il2p.mk: a UI frame encoded, then found in its bit stream
#include <stdio.h>
#include <string.h>

#include "pkt_il2p_rx.h"

static int got;

static void on_frame(const uint8_t *ax25, size_t n, void *ctx)
{
	got = (int)n == *(const int *)ctx ? got + 1 : -100;
	(void)ax25;
}

int main(void)
{
	uint8_t f[32] = { 'A' << 1, 'P' << 1, 'Z' << 1, 'T' << 1, 'S' << 1, 'T' << 1, 0xE0,
			  'Q' << 1, '1' << 1, 'A' << 1, 'B' << 1, 'C' << 1, ' ' << 1, 0x63, 0x03, 0xF0, 'h', 'i' };
	int n = 18;
	const uint8_t *fr[1] = { f };
	const size_t ln[1] = { 18 };
	static uint8_t burst[256];
	size_t b = pkt_il2p_burst(fr, ln, 1, 0x55, 4, 2, burst, sizeof burst);
	pkt_il2p_rx_t rx;
	pkt_il2p_rx_init(&rx, true, on_frame, &n);
	for (size_t i = 0; i < b; i++)
		for (int k = 7; k >= 0; k--)
			pkt_il2p_rx_bit(&rx, (burst[i] >> k) & 1u);
	printf("%s: il2p.mk build, %d frame back\n", got == 1 ? "PASS" : "FAIL", got);
	return got != 1;
}
