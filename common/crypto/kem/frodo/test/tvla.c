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

/* Leakage of the masked Frodo core at level 640: CDF sampling, message
 * decode and the ciphertext comparison. The secret input is fixed or
 * random; the public input is random in both classes. A full decapsulation
 * is too slow to trace. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_KEM_FRODO
#define MP_CRYPTO_FRODO_LEVEL 640
#define MP_CRYPTO_FRODO_PRG SHAKE
#define MP_CRYPTO_FRODO_VARIANT FRODO
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/frodo.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../frodo.c"

static uint16_t _pub16(void) {
	return((uint16_t)rand());
}

static void op(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint32_t acc[2];
	uint16_t pubc[8];
	uint8_t packed[16];
	unsigned i;
	static const uint16_t secret[8] = { 1u, 4u, 9u, 2u, 7u, 3u, 8u, 5u };

	(void)ctx;
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	for(i = 0; i < 8; i++) {
		uint32_t sec = fixed ? secret[i] : (uint32_t)_pub16();
		uint32_t mask = mp_crypto_mask_word(&rng);
		uint16_t coeff = fixed ? secret[i] : (uint16_t)(_pub16() & _QMASK);
		uint16_t r = (uint16_t)(mp_crypto_mask_word(&rng) & _QMASK);

		_sca_coeff(&rng, (sec & 0xFFFFu) ^ mask, mask, &_m[i], &_m1[i]);
		_m[8 + i] = r;
		_m1[8 + i] = (uint16_t)((coeff + (uint32_t)_QMASK + 1u - r) & _QMASK);
		pubc[i] = (uint16_t)(_pub16() & _QMASK);
	}
	for(i = 16; i < 64; i++) {
		uint16_t coeff = fixed ? (uint16_t)(i * 3u + 1u) : (uint16_t)(_pub16() & _QMASK);
		uint16_t r = (uint16_t)(mp_crypto_mask_word(&rng) & _QMASK);

		_m[i] = r;
		_m1[i] = (uint16_t)((coeff + (uint32_t)_QMASK + 1u - r) & _QMASK);
		(void)_pub16();
	}
	_sca_decode(&rng, (uint8_t *)_arow, (uint8_t *)_arow + _MU);
	_pack(packed, pubc, 8);
	acc[0] = 0;
	acc[1] = 0;
	_sca_cmp(&rng, _m + 8, _m1 + 8, packed, 8, acc);
	mp_crypto_mask_stop(&rng);
	_wipe();
}

int main(void) {
	return(tvla_check("frodo", op, NULL, 800));
}
