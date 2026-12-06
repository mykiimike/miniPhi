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

/* Leakage of masked SHA-2. The secret is a 32-byte message, fixed or
 * random. There is no other input. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA 1
#endif
#include <mp.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static void _fill(uint8_t *p, unsigned int n, int fixed, uint8_t mark) {
	unsigned int i;

	if(fixed) {
		memset(p, mark, n);
		return;
	}
	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rand();
}

static void op_sha256(int fixed, void *ctx) {
	uint8_t msg[32], s0[32], s1[32], o0[32], o1[32];
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_sha256_t st;
	unsigned int i;

	(void)ctx;
	_fill(msg, sizeof(msg), fixed, 0x5a);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	for(i = 0; i < sizeof(msg); i++) {
		uint8_t r = (uint8_t)mp_crypto_mask_word(&rng);

		s0[i] = (uint8_t)(msg[i] ^ r);
		s1[i] = r;
	}
	mp_crypto_wipe(msg, sizeof(msg));
	mp_crypto_mask_sha256_init(&st);
	mp_crypto_mask_sha256_update(&st, &rng, s0, s1, sizeof(msg));
	mp_crypto_mask_sha256_final(&st, &rng, o0, o1);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
}

static void op_sha1(int fixed, void *ctx) {
	uint8_t msg[32], s0[32], s1[32], o0[20], o1[20];
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_sha1_t st;
	unsigned int i;

	(void)ctx;
	_fill(msg, sizeof(msg), fixed, 0xa5);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	for(i = 0; i < sizeof(msg); i++) {
		uint8_t r = (uint8_t)mp_crypto_mask_word(&rng);

		s0[i] = (uint8_t)(msg[i] ^ r);
		s1[i] = r;
	}
	mp_crypto_wipe(msg, sizeof(msg));
	mp_crypto_mask_sha1_init(&st);
	mp_crypto_mask_sha1_update(&st, &rng, s0, s1, sizeof(msg));
	mp_crypto_mask_sha1_final(&st, &rng, o0, o1);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
}

static void op_sha512(int fixed, void *ctx) {
	uint8_t msg[32], s0[32], s1[32], o0[64], o1[64];
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_sha512_t st;
	unsigned int i;

	(void)ctx;
	_fill(msg, sizeof(msg), fixed, 0x3c);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	for(i = 0; i < sizeof(msg); i++) {
		uint8_t r = (uint8_t)mp_crypto_mask_word(&rng);

		s0[i] = (uint8_t)(msg[i] ^ r);
		s1[i] = r;
	}
	mp_crypto_wipe(msg, sizeof(msg));
	mp_crypto_mask_sha512_init(&st, 64);
	mp_crypto_mask_sha512_update(&st, &rng, s0, s1, sizeof(msg));
	mp_crypto_mask_sha512_final(&st, &rng, o0, o1);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
}

int main(void) {
	if(tvla_check("sha256", op_sha256, NULL, 160))
		return(1);
	if(tvla_check("sha1", op_sha1, NULL, 120))
		return(1);
	if(tvla_check("sha512", op_sha512, NULL, 120))
		return(1);
	return(0);
}
