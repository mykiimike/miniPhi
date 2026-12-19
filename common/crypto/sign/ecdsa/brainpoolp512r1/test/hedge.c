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

/* Hedged RFC 6979 for brainpoolP512r1. Not linked into the firmware.
 * MP_CRYPTO_ECDSA_BRAINPOOLP512R1_DETERMINISTIC is off. A failed draw is the pure
 * RFC 6979 known answer. The hedged signature uses extra bytes 1..64 and
 * was independently verified. With MP_CRYPTO_SCA the same signatures come
 * from shares, and a missing mask generator writes nothing. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA512
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_RNG
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1
#define MP_CRYPTO_ECDSA_BRAINPOOLP512R1_VERIFY_SIGNED
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/rng.h>
#include "../ecdsa_brainpoolp512r1.h"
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
#include "../../../../hash/index.c"
#include "../../../../mac/hmac/hmac.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_brainpoolp512r1.c"

static const uint8_t kat_priv[64] = {
	0x25, 0x90, 0x0c, 0xa9, 0xde, 0x51, 0x61, 0x47, 0xbb, 0x6b, 0x2c, 0x8f, 0x73, 0x8d, 0x24, 0x56,
	0x1b, 0x4e, 0xcd, 0xfc, 0x4d, 0xc6, 0x1c, 0x7d, 0xb0, 0x7e, 0x19, 0xc2, 0x0e, 0x42, 0xc2, 0x37,
	0x19, 0x9d, 0x97, 0xf1, 0x58, 0xb6, 0x08, 0x42, 0xa9, 0x69, 0x05, 0xa6, 0x89, 0x28, 0x93, 0x80,
	0xce, 0x56, 0xfc, 0xbd, 0x3a, 0x58, 0xc3, 0x66, 0xe3, 0x5e, 0x50, 0x93, 0x3e, 0x7d, 0xec, 0x45
};
/* First draw is bytes 1..64. */
static const uint8_t hedge_sig[128] = {
	0x13, 0xde, 0x9b, 0xbc, 0x80, 0x2b, 0xf1, 0xd4, 0xb2, 0x7e, 0xed, 0x8b, 0xc6, 0xeb, 0x83, 0x1d,
	0x14, 0x7f, 0x6d, 0x0f, 0x92, 0x11, 0x67, 0x38, 0x43, 0x24, 0x3d, 0x03, 0x50, 0x82, 0x90, 0xd3,
	0x9c, 0x5b, 0x86, 0x13, 0x3b, 0x34, 0xc8, 0x08, 0xa0, 0x31, 0xd2, 0xe1, 0x1e, 0xf3, 0x24, 0x7f,
	0x77, 0xd5, 0xe6, 0x93, 0xc4, 0xcf, 0xf6, 0xeb, 0xac, 0xe7, 0xc2, 0x31, 0xed, 0xd2, 0x8d, 0xcd,
	0x51, 0xf2, 0xe5, 0x7d, 0xd8, 0xcf, 0xe0, 0xb0, 0x24, 0x8f, 0x76, 0xa3, 0x29, 0x15, 0x6b, 0x55,
	0xde, 0xa7, 0xdd, 0x64, 0x26, 0x10, 0x2e, 0x3c, 0xa2, 0x05, 0x6e, 0x08, 0xa3, 0x43, 0xce, 0x00,
	0xcb, 0x7f, 0x2a, 0x7c, 0xa5, 0x4c, 0x35, 0x85, 0x02, 0x43, 0x9e, 0x25, 0x94, 0x89, 0x0a, 0x46,
	0x6d, 0x2a, 0x0b, 0x88, 0x66, 0xfe, 0x54, 0x68, 0x4e, 0x63, 0x56, 0x52, 0x10, 0x21, 0x78, 0x23
};
static const uint8_t kat_sig[128] = {
	0x5e, 0xbf, 0x8a, 0xcf, 0x5d, 0xd1, 0xf9, 0x78, 0xc5, 0x1d, 0x27, 0xbe, 0x83, 0x7b, 0x20, 0x9d,
	0xa5, 0xf2, 0xb5, 0xe4, 0x76, 0xa4, 0xfd, 0x20, 0x2d, 0x69, 0xf7, 0x49, 0x58, 0x51, 0x04, 0x6f,
	0x61, 0xd2, 0xb0, 0xd7, 0x29, 0xa1, 0x96, 0x94, 0x73, 0xf3, 0x32, 0xa9, 0x6b, 0x89, 0x4b, 0x30,
	0xe0, 0x8b, 0x32, 0xb9, 0x43, 0x8b, 0x85, 0xa3, 0xef, 0x3f, 0x4f, 0x81, 0x76, 0xb3, 0xfb, 0xc6,
	0x93, 0x7e, 0xe7, 0x1b, 0x18, 0x48, 0x82, 0x44, 0x99, 0x0a, 0x98, 0x45, 0x72, 0x4f, 0x52, 0x65,
	0xf0, 0xb1, 0xd7, 0x57, 0xe5, 0xc1, 0x34, 0xee, 0x92, 0x64, 0x5a, 0xde, 0xa0, 0xab, 0xc5, 0xd5,
	0xbf, 0x6c, 0xc9, 0xb5, 0x88, 0x0b, 0xc9, 0x2e, 0xb9, 0x14, 0x76, 0xa1, 0x0f, 0x68, 0x6a, 0xb6,
	0x39, 0x8f, 0x67, 0xcb, 0x49, 0x0e, 0xe4, 0xce, 0xc7, 0xb1, 0x90, 0xb5, 0x1a, 0x71, 0x88, 0x01
};

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV];
	uint8_t pub[128];
	uint8_t a[128], b[128];

#ifdef MP_CRYPTO_SCA
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp512r1_public(priv, pub) != TRUE)
		return(host_fail("public"));
	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, "sample", 6, a) != 128 || memcmp(a, hedge_sig, 128) != 0)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, a, 128) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, "sample", 6, b) != 128 || memcmp(a, b, 128) == 0)
		return(host_fail("hedge b"));
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, b, 128) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, "sample", 6, a) != 128 || memcmp(a, kat_sig, 128) != 0)
		return(host_fail("fallback"));
	memset(a, 0xa5, 128);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, "sample", 6, a) != 0 || a[0] != 0xa5)
		return(host_fail("entropy"));
	test_mask_entropy_fail = 0;
#else
	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp512r1_public(priv, pub) != TRUE)
		return(host_fail("public"));
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, "sample", 6, a) != 128 || memcmp(a, hedge_sig, 128) != 0)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, "sample", 6, b) != 128)
		return(host_fail("hedge b"));
	if(memcmp(a, b, 128) == 0)
		return(host_fail("hedge same"));
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, a, 128) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, b, 128) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, "sample", 6, a) != 128 || memcmp(a, kat_sig, 128) != 0)
		return(host_fail("fallback"));
#endif
	host_report("ecdsa brainpoolp512r1 hedge");
	return(0);
}
