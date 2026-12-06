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

/* Host leakage test for ChaCha20-Poly1305. Not linked into the firmware.
 * Secret is the key (fixed versus random). Nonce, AAD and plaintext are
 * public and drawn fresh in both classes. One block 0 for the one-time
 * Poly1305 key, one 64-byte message block. Poly1305 is not masked and has
 * no probe: its one-time key is outside this test.
 */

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

#define SUPPORT_COMMON_CRYPTO_CIPHER_CHACHA20
#define SUPPORT_COMMON_CRYPTO_MAC_POLY1305
#define SUPPORT_COMMON_CRYPTO_MODE_CHACHA20_POLY1305
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/chacha20.h>
#include <crypto/poly1305.h>
#include <crypto/chacha20_poly1305.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#define _le32 _cc_le32
#define _le32_put _cc_le32_put
#include "../../../cipher/chacha20/chacha20.c"
#undef _le32
#undef _le32_put
#include "../../../mac/poly1305/poly1305.c"
#include "../chacha20_poly1305.c"

static uint32_t _rnd32(void) {
	return(((uint32_t)rand() << 1) ^ (uint32_t)rand());
}

static void _rnd(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)_rnd32();
}

static void _op(int fixed, void *ctx) {
	const uint8_t *fixedKey = ctx;
	uint8_t key[32];
	uint8_t nonce[12];
	uint8_t aad[16];
	uint8_t pt[64];
	uint8_t ct[64];
	uint8_t tag[16];

	if(fixed)
		memcpy(key, fixedKey, 32);
	else
		_rnd(key, 32);
	_rnd(nonce, 12);
	_rnd(aad, 16);
	_rnd(pt, 64);
	mp_crypto_chacha20_poly1305_encrypt(key, 32, nonce, 12, aad, 16, pt, 64, ct, tag);
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(ct, sizeof(ct));
}

int main(void) {
	uint8_t key[32];

	srand(1);
	memset(key, 0x3c, sizeof(key));
	return(tvla_check("chacha20-poly1305", _op, key, 400));
}
