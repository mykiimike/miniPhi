/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Host test of the constant-time helpers. Every pair of a 12-bit grid and
 * of the words around 0, 2^31 and 2^32 - 1 is checked against plain C.
 * Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/ct.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../ct.c"

static int _pair(uint32_t a, uint32_t b) {
	uint32_t m = mp_ct_mask(a);

	if(mp_ct_lt(a, b) != (uint32_t)(a < b) || mp_ct_ge(a, b) != (uint32_t)(a >= b))
		return(1);
	if(mp_ct_eq(a, b) != (uint32_t)(a == b) || mp_ct_neq(a, b) != (uint32_t)(a != b))
		return(1);
	if(mp_ct_is_zero(a) != (uint32_t)(a == 0))
		return(1);
	if(m != ((a & 1u) ? 0xFFFFFFFFu : 0u))
		return(1);
	if(mp_ct_select(m, a, b) != ((a & 1u) ? a : b))
		return(1);
	return(0);
}

int main(void) {
	static const uint32_t edge[] = {
		0u, 1u, 2u, 3u, 0x7FFFFFFEu, 0x7FFFFFFFu, 0x80000000u, 0x80000001u,
		0xFFFFFFFDu, 0xFFFFFFFEu, 0xFFFFFFFFu, 3329u, 8380417u, 0xFFFFu, 0x10000u,
	};
	uint8_t a[64], b[64], c[64];
	uint32_t x, y, s;
	unsigned int i, j;

	for(x = 0; x < 4096; x++)
		for(y = 0; y < 4096; y++)
			if(_pair(x, y))
				return(host_fail("ct grid"));
	for(i = 0; i < sizeof(edge) / sizeof(edge[0]); i++)
		for(j = 0; j < sizeof(edge) / sizeof(edge[0]); j++)
			if(_pair(edge[i], edge[j]))
				return(host_fail("ct edge"));
	s = 0x12345678u;
	for(i = 0; i < 1000000; i++) {
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		x = s;
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		if(_pair(x, s) || _pair(s, x) || _pair(x, x))
			return(host_fail("ct random"));
	}

	host_fill(a, sizeof(a));
	memcpy(b, a, sizeof(b));
	if(mp_ct_memneq(a, b, sizeof(a)) != 0 || mp_ct_memneq(a, b, 0) != 0)
		return(host_fail("ct memneq same"));
	for(i = 0; i < sizeof(a); i++) {
		for(j = 0; j < 8; j++) {
			b[i] ^= (uint8_t)(1u << j);
			if(mp_ct_memneq(a, b, sizeof(a)) != 1)
				return(host_fail("ct memneq bit"));
			b[i] ^= (uint8_t)(1u << j);
		}
	}

	memset(c, 0x5A, sizeof(c));
	mp_ct_cmov(c, a, sizeof(c), 0);
	for(i = 0; i < sizeof(c); i++)
		if(c[i] != 0x5A)
			return(host_fail("ct cmov 0"));
	mp_ct_cmov(c, a, sizeof(c), 2);
	for(i = 0; i < sizeof(c); i++)
		if(c[i] != 0x5A)
			return(host_fail("ct cmov high bit"));
	mp_ct_cmov(c, a, sizeof(c), 1);
	if(memcmp(c, a, sizeof(c)) != 0)
		return(host_fail("ct cmov 1"));

	mp_crypto_wipe(c, sizeof(c));
	for(i = 0; i < sizeof(c); i++)
		if(c[i])
			return(host_fail("ct wipe"));
	mp_crypto_wipe(NULL, 0);
	mp_crypto_wipe(c, 0);
	for(i = 0; i < 32; i++) {
		uint8_t raw[7];
		uint32_t w = 0xA5A5A5A5u ^ (i * 0x01020304u);
		uint64_t wide = ((uint64_t)w << 32) | (w ^ 0xFFFFFFFFu);

		memset(raw, 0, sizeof(raw));
		mp_ct_store32(raw + (i & 3u), w);
		if(mp_ct_load32(raw + (i & 3u)) != w)
			return(host_fail("ct load32"));
		if(mp_ct_barrier64(wide) != wide)
			return(host_fail("ct barrier64"));
	}
	return(0);
}
