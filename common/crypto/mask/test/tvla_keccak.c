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

/* Leakage of masked SHAKE256. The 32-byte message is the secret (fixed
 * or fresh). Sixteen public bytes are drawn in both classes and absorbed
 * ahead of it. The squeeze is 64 bytes, still as two shares. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA
#endif

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <mp.h>
#include <tvla.h>

static const uint8_t _fixed[32] = {
	0x6b, 0x75, 0x6d, 0x71, 0x75, 0x61, 0x74, 0x2d,
	0x73, 0x68, 0x61, 0x6b, 0x65, 0x32, 0x35, 0x36,
	0x2d, 0x66, 0x69, 0x78, 0x65, 0x64, 0x2d, 0x6b,
	0x65, 0x79, 0x2d, 0x6d, 0x61, 0x74, 0x65, 0x72,
};

static void op(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_keccak_t k;
	uint8_t pub[16], sec[32], s0[32], s1[32], o0[64], o1[64];
	unsigned int i;

	(void)ctx;
	for(i = 0; i < sizeof(pub); i++)
		pub[i] = (uint8_t)rand();
	if(fixed) {
		memcpy(sec, _fixed, sizeof(sec));
	} else {
		for(i = 0; i < sizeof(sec); i++)
			sec[i] = (uint8_t)rand();
	}
	if(mp_crypto_mask_start(&rng) != TRUE) {
		fprintf(stderr, "keccak tvla: no entropy\n");
		exit(1);
	}
	for(i = 0; i < sizeof(sec); i++) {
		s1[i] = (uint8_t)mp_crypto_mask_word(&rng);
		s0[i] = (uint8_t)(sec[i] ^ s1[i]);
	}
	mp_crypto_mask_keccak_init(&k, 136, 0x1F);
	mp_crypto_mask_keccak_absorb(&k, &rng, pub, NULL, sizeof(pub));
	mp_crypto_mask_keccak_absorb(&k, &rng, s0, s1, sizeof(sec));
	mp_crypto_mask_keccak_squeeze(&k, &rng, o0, o1, sizeof(o0));
	mp_crypto_mask_keccak_wipe(&k);
	mp_crypto_wipe(sec, sizeof(sec));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	mp_crypto_wipe(pub, sizeof(pub));
	mp_crypto_mask_stop(&rng);
}

int main(void) {
	srand(1);
	return(tvla_check("keccak-shake256", op, NULL, 3000));
}
