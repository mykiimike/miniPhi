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

/* Leakage of SP 800-108 counter mode HMAC-SHA-256. The secret is the
 * KDK, fixed or random. Label and context are public and redrawn at
 * random in both classes. Two blocks so a PRF output stays in shares
 * before the derived key is written. The opened KDK control must be
 * detected. One share must not. */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA 1
#endif
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_SP800108
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/sp800108.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
#include "../../../ct/ct.c"
#include "../../../hash/sha256/sha256.c"
#include "../../../hash/index.c"
#include "../../../mac/hmac/hmac.c"
#include "../sp800108.c"

static void op(int fixed, void *ctx) {
	uint8_t kdk[16], label[8], context[8], dk[40];
	unsigned int i;

	(void)ctx;
	if(fixed)
		memset(kdk, 0x3c, sizeof(kdk));
	else {
		for(i = 0; i < sizeof(kdk); i++)
			kdk[i] = (uint8_t)rand();
	}
	for(i = 0; i < sizeof(label); i++)
		label[i] = (uint8_t)rand();
	for(i = 0; i < sizeof(context); i++)
		context[i] = (uint8_t)rand();
	mp_crypto_sp800108("HMAC-SHA256", MP_CRYPTO_SP800108_COUNTER, 32, MP_CRYPTO_SP800108_SPEC, kdk, sizeof(kdk), label, sizeof(label), context, sizeof(context), NULL, 0, dk, sizeof(dk));
	mp_crypto_wipe(kdk, sizeof(kdk));
	mp_crypto_wipe(dk, sizeof(dk));
}

static void leak(int fixed, void *ctx) {
	uint8_t kdk[16];
	unsigned int i;
	uint32_t w;

	(void)ctx;
	if(fixed)
		memset(kdk, 0x00, sizeof(kdk));
	else {
		for(i = 0; i < sizeof(kdk); i++)
			kdk[i] = (uint8_t)rand();
	}
	w = (uint32_t)kdk[0] | ((uint32_t)kdk[1] << 8) | ((uint32_t)kdk[2] << 16) | ((uint32_t)kdk[3] << 24);
	mp_crypto_mask_tvla_probe(w);
	mp_crypto_wipe(kdk, sizeof(kdk));
}

static void one(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint8_t kdk[16];
	unsigned int i;
	uint32_t s[2], w;

	(void)ctx;
	if(fixed)
		memset(kdk, 0x00, sizeof(kdk));
	else {
		for(i = 0; i < sizeof(kdk); i++)
			kdk[i] = (uint8_t)rand();
	}
	w = (uint32_t)kdk[0] | ((uint32_t)kdk[1] << 8) | ((uint32_t)kdk[2] << 16) | ((uint32_t)kdk[3] << 24);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	s[1] = mp_crypto_mask_word(&rng);
	s[0] = w ^ s[1];
	mp_crypto_mask_tvla_probe(s[0]);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(kdk, sizeof(kdk));
	mp_crypto_wipe(s, sizeof(s));
}

int main(void) {
	if(tvla_check("sp800108-sha256", op, NULL, 200) != 0)
		return(1);
	if(tvla_check("sp800108-open", leak, NULL, 40) != 1)
		return(1);
	if(tvla_check("sp800108-share", one, NULL, 40) != 0)
		return(1);
	return(0);
}
