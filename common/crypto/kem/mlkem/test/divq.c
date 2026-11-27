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

/* Exhaustive host check of the division-free arithmetic: the Barrett
 * quotient over every input below 2^24, the reduction over every product
 * the module forms, and Compress_d for every coefficient and width. Built
 * with the split multiply of a variable-latency core, so that path is the
 * one proven. Not linked into the firmware. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define MP_ARCH_MUL_VARTIME 1
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_KEM_MLKEM
#define MP_CRYPTO_MLKEM_LEVEL 768
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/mlkem.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../../../ct/ct.c"
#include "../mlkem.c"

int main(void) {
	static const int widths[] = { 1, 4, 5, 10, 11 };
	uint32_t u;
	int32_t x;
	unsigned int w;

	for(u = 0; u < (1u << 24); u++)
		if(_divq(u) != u / _Q)
			return(host_fail("mlkem barrett quotient"));
	for(x = -_Q; x <= (_Q - 1) * (_Q - 1); x++)
		if(_freeze(x) != (int16_t)(((x % _Q) + _Q) % _Q))
			return(host_fail("mlkem freeze"));
	for(w = 0; w < sizeof(widths) / sizeof(widths[0]); w++) {
		int d = widths[w];

		for(x = 0; x < _Q; x++) {
			uint32_t want = ((((uint32_t)x << d) + _Q / 2) / _Q) & ((1u << d) - 1u);

			if((uint32_t)_compress((int16_t)x, d) != want)
				return(host_fail("mlkem compress"));
		}
	}
	return(0);
}
