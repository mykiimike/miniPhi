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

/* Fixed-vs-random ciphertext, one fixed 3072-bit key. The secret under test
 * is the ciphertext (the base of the private operation), not a second key.
 * Probes are the low words of the blinded CRT accumulator. */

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

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_SIGN_RSA
#define SUPPORT_COMMON_CRYPTO_KEM_RSAKEM
#define MP_CRYPTO_RSA_BITS 3072
#define MP_CRYPTO_SELFTEST_RSAKEM
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/rsa.h>
#include <crypto/rsakem.h>
#include <crypto/selftest.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

mp_ret_t mp_crypto_rsa_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	(void)seed;
	(void)seedlen;
	(void)priv;
	(void)pub;
	return(FALSE);
}

#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../rsa.c"
#define _ss _kat_ss
#include "../../../selftest/kem/rsakem.c"
#undef _ss

/* 3072-bit CRT twice per decapsulation, about 0.25 s at -O2.
 * 80 traces keep each half large enough that a null t stays under 4.5. */
#define _TRACES 240

static void tvla_decaps(int fixed, void *ctx) {
	uint8_t ct[MP_CRYPTO_RSA_MODULUS];
	uint8_t ss[32];
	unsigned int i;

	(void)ctx;
	if(fixed)
		memcpy(ct, _c, sizeof(ct));
	else {
		for(i = 0; i < sizeof(ct); i++)
			ct[i] = (uint8_t)(rand() & 0xff);
	}
	(void)mp_crypto_rsakem_decaps((void *)_priv, MP_CRYPTO_RSAKEM_PRIV, ct, sizeof(ct), ss, sizeof(ss));
	mp_crypto_wipe(ss, sizeof(ss));
	mp_crypto_wipe(ct, sizeof(ct));
}

int main(void) {
	srand(1);
	return(tvla_check("rsakem decaps", tvla_decaps, NULL, _TRACES));
}
