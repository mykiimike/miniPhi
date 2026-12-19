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

/* Hedged RFC 6979 for brainpoolP384r1. Not linked into the firmware.
 * MP_CRYPTO_ECDSA_BRAINPOOLP384R1_DETERMINISTIC is off. A failed draw is the pure
 * RFC 6979 known answer. The hedged signature uses extra bytes 1..48 and
 * was independently verified. With MP_CRYPTO_SCA the same signatures come
 * from shares, and a missing mask generator writes nothing. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_RNG
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1
#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_VERIFY_SIGNED
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/rng.h>
#include "../ecdsa_brainpoolp384r1.h"
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static int rng_fail;
static uint8_t rng_fill;

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	uint8_t *p = out;
	unsigned int i;

	if(rng_fail)
		return(FALSE);
	for(i = 0; i < size; i++)
		p[i] = (uint8_t)(rng_fill + i);
	rng_fill++;
	return(TRUE);
}

#include "../../../../hash/sha512/sha512.c"
#include "../../../../hash/sha384/sha384.c"
#include "../../../../hash/index.c"
#include "../../../../mac/hmac/hmac.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_brainpoolp384r1.c"

static const uint8_t kat_priv[48] = {
	0x6b, 0x9d, 0x3d, 0xad, 0x2e, 0x1b, 0x8c, 0x1c, 0x05, 0xb1, 0x98, 0x75, 0xb6, 0x65, 0x9f, 0x4d,
	0xe2, 0x3c, 0x3b, 0x66, 0x7b, 0xf2, 0x97, 0xba, 0x9a, 0xa4, 0x77, 0x40, 0x78, 0x71, 0x37, 0xd8,
	0x96, 0xd5, 0x72, 0x4e, 0x4c, 0x70, 0xa8, 0x25, 0xf8, 0x72, 0xc9, 0xea, 0x60, 0xd2, 0xed, 0xf5
};
/* First draw is bytes 1..48. */
static const uint8_t hedge_sig[96] = {
	0x3b, 0x5d, 0xbe, 0xef, 0x16, 0x57, 0x71, 0x11, 0x1b, 0x61, 0x6d, 0x99, 0x7d, 0x3f, 0x37, 0xcd,
	0xa6, 0xc1, 0x14, 0x6c, 0x5c, 0xf3, 0xb9, 0x8e, 0x17, 0x16, 0x8c, 0x3e, 0xed, 0x77, 0xc2, 0x15,
	0xc5, 0x33, 0x4f, 0x85, 0xc9, 0xde, 0xe0, 0x74, 0x5a, 0x81, 0xf7, 0x15, 0x3f, 0xb4, 0xdc, 0x5c,
	0x7f, 0xfc, 0x4c, 0x89, 0x54, 0x3a, 0x25, 0xb9, 0x95, 0xe8, 0xbd, 0xa4, 0xb2, 0x6c, 0x5c, 0xd7,
	0xf3, 0xb8, 0x5f, 0x95, 0x3f, 0x54, 0x14, 0x61, 0x01, 0xc5, 0x45, 0x07, 0xf4, 0x8d, 0x0b, 0x23,
	0x50, 0x24, 0xe5, 0xc8, 0x82, 0x13, 0xa7, 0xff, 0x70, 0x8a, 0xcb, 0x5b, 0x50, 0x4b, 0xde, 0x9d
};
static const uint8_t kat_sig[96] = {
	0x30, 0x71, 0x46, 0x65, 0x5f, 0x40, 0x7e, 0x66, 0x05, 0x7d, 0xfa, 0x6c, 0x89, 0xc4, 0x23, 0xe2,
	0x0f, 0x04, 0xcb, 0xbc, 0xe9, 0xf5, 0x3b, 0xb6, 0xd6, 0x40, 0x9e, 0xfb, 0x66, 0x92, 0x76, 0x61,
	0x64, 0xae, 0x06, 0x0c, 0x07, 0x13, 0x33, 0xa3, 0xa4, 0x3b, 0xc1, 0xa2, 0x97, 0x53, 0x24, 0xea,
	0x6f, 0xb4, 0x3a, 0x1c, 0xb6, 0x65, 0x05, 0xd5, 0xe8, 0x82, 0xcc, 0x20, 0x49, 0xe3, 0xf8, 0x34,
	0x08, 0xdc, 0xe5, 0x37, 0x3c, 0xb8, 0x0c, 0x8d, 0x1d, 0xaa, 0x68, 0x61, 0x53, 0x91, 0x9c, 0x86,
	0x2a, 0xe1, 0xbf, 0x19, 0xc4, 0x64, 0xc1, 0xf9, 0x49, 0xb6, 0x78, 0x37, 0x08, 0xa1, 0x1b, 0xe3
};

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV];
	uint8_t pub[96];
	uint8_t a[96], b[96];

#ifdef MP_CRYPTO_SCA
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp384r1_public(priv, pub) != TRUE)
		return(host_fail("public"));
	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, "sample", 6, a) != 96 || memcmp(a, hedge_sig, 96) != 0)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, a, 96) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, "sample", 6, b) != 96 || memcmp(a, b, 96) == 0)
		return(host_fail("hedge b"));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, b, 96) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, "sample", 6, a) != 96 || memcmp(a, kat_sig, 96) != 0)
		return(host_fail("fallback"));
	memset(a, 0xa5, 96);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, "sample", 6, a) != 0 || a[0] != 0xa5)
		return(host_fail("entropy"));
	test_mask_entropy_fail = 0;
#else
	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp384r1_public(priv, pub) != TRUE)
		return(host_fail("public"));
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, "sample", 6, a) != 96 || memcmp(a, hedge_sig, 96) != 0)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, "sample", 6, b) != 96)
		return(host_fail("hedge b"));
	if(memcmp(a, b, 96) == 0)
		return(host_fail("hedge same"));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, a, 96) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, b, 96) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, "sample", 6, a) != 96 || memcmp(a, kat_sig, 96) != 0)
		return(host_fail("fallback"));
#endif
	host_report("ecdsa brainpoolp384r1 hedge");
	return(0);
}
