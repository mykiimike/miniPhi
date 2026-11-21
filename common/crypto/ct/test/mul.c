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

/* Host test of the split multiply a mulVartime series builds. Compared
 * with the host's own 64-bit product. Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CT
#define MP_ARCH_MUL_VARTIME 1
#include <mp.h>
#include <crypto/ct.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

static int _check(uint32_t a, uint32_t b) {
	if(mp_ct_mul(a, b) != (uint64_t)a * b)
		return(1);
	if(mp_ct_muls((int32_t)a, (int32_t)b) != (int64_t)(int32_t)a * (int32_t)b)
		return(1);
	return(0);
}

int main(void) {
	static const uint32_t edge[] = {
		0u, 1u, 2u, 0xFFFFu, 0x10000u, 0x10001u, 0x7FFFFFFFu, 0x80000000u,
		0x80000001u, 0xFFFF0000u, 0xFFFFFFFEu, 0xFFFFFFFFu, 3329u, 62209u,
		8380417u, 58728449u, 4236238847u, 1290167u,
	};
	uint32_t s = 0xC0FFEE11u, x;
	unsigned int i, j;

	for(i = 0; i < sizeof(edge) / sizeof(edge[0]); i++)
		for(j = 0; j < sizeof(edge) / sizeof(edge[0]); j++)
			if(_check(edge[i], edge[j]) || _check(edge[i], 0u - edge[j]))
				return(host_fail("ct mul edge"));
	for(i = 0; i < 4000000; i++) {
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		x = s;
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		if(_check(x, s) || _check(x & 0xFFFFFFu, s) || _check(x, s >> 9))
			return(host_fail("ct mul random"));
	}
	return(0);
}
