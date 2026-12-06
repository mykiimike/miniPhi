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

/* Leakage of one-shot HKDF-SHA-256. The secret is the IKM, fixed or
 * random. Salt and info are public and redrawn at random in both classes.
 * The PRK stays shared between extract and expand; the OKM is unmasked. */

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
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_HKDF
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>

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
#include "../hkdf.c"

static void op(int fixed, void *ctx) {
	uint8_t ikm[32], salt[16], info[8], okm[32];
	unsigned int i;

	(void)ctx;
	if(fixed)
		memset(ikm, 0x3c, sizeof(ikm));
	else {
		for(i = 0; i < sizeof(ikm); i++)
			ikm[i] = (uint8_t)rand();
	}
	for(i = 0; i < sizeof(salt); i++)
		salt[i] = (uint8_t)rand();
	for(i = 0; i < sizeof(info); i++)
		info[i] = (uint8_t)rand();
	mp_crypto_hkdf("SHA256", salt, sizeof(salt), ikm, sizeof(ikm), info, sizeof(info), okm, sizeof(okm));
	mp_crypto_wipe(ikm, sizeof(ikm));
	mp_crypto_wipe(okm, sizeof(okm));
}

int main(void) {
	return(tvla_check("hkdf-sha256", op, NULL, 400));
}
