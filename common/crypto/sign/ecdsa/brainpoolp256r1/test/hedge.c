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

/* Hedged RFC 6979 for brainpoolP256r1. Not linked into the firmware.
 * MP_CRYPTO_ECDSA_BRAINPOOLP256R1_DETERMINISTIC is off. A failed draw is the pure
 * RFC 6979 known answer. The hedged signature uses extra bytes 1..32 and
 * was independently verified. With MP_CRYPTO_SCA the same signatures come
 * from shares, and a missing mask generator writes nothing. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_RNG
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_VERIFY_SIGNED
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/rng.h>
#include "../ecdsa_brainpoolp256r1.h"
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

#include "../../../../ct/ct.c"
#define _sha256_k _phi_sha256_k
#define _sha256_iv _phi_sha256_iv
#define _sha256_block _phi_sha256_block
#include "../../../../hash/sha256/sha256.c"
#undef _sha256_k
#undef _sha256_iv
#undef _sha256_block
#include "../../../../hash/index.c"
#include "../../../../mac/hmac/hmac.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_brainpoolp256r1.c"

static const uint8_t kat_priv[32] = {
	0x1f, 0xb4, 0x51, 0xfc, 0xa3, 0xcb, 0xcb, 0x5a, 0x2c, 0xf6, 0x16, 0xc6, 0xca, 0x2e, 0x49, 0x21,
	0xc2, 0x17, 0x49, 0x37, 0x81, 0x86, 0xf4, 0x1a, 0xeb, 0x6c, 0x53, 0xa8, 0x7a, 0xc7, 0x10, 0x7a
};
/* First draw is bytes 1..32. */
static const uint8_t hedge_sig[64] = {
	0x84, 0x87, 0xdd, 0x51, 0xe5, 0xe3, 0x3c, 0x5d, 0xdc, 0x2e, 0x53, 0x95, 0xb6, 0x3b, 0xf3, 0x83,
	0x0e, 0xcc, 0x7e, 0xd9, 0x6f, 0x1c, 0x82, 0xe1, 0x76, 0xef, 0xcc, 0xc3, 0x60, 0xbb, 0xe1, 0x77,
	0x97, 0xcb, 0x24, 0x1e, 0x19, 0xab, 0x6f, 0x4a, 0x3d, 0x87, 0x3b, 0x69, 0x47, 0xa0, 0x6d, 0x5b,
	0x89, 0x37, 0xde, 0xca, 0xc4, 0xb8, 0xde, 0x61, 0x82, 0x95, 0xc5, 0x3e, 0xc8, 0xc0, 0x42, 0x5c
};
static const uint8_t kat_sig[64] = {
	0x8a, 0x0d, 0xd0, 0x8a, 0x98, 0x5f, 0xf3, 0x65, 0x4c, 0x57, 0x40, 0x6b, 0x4d, 0x70, 0x3d, 0xb6,
	0x23, 0x0d, 0xcc, 0x51, 0xb4, 0x9f, 0x9e, 0x33, 0xc4, 0x2b, 0xb3, 0xbf, 0x9c, 0xb9, 0x4d, 0x40,
	0x88, 0x08, 0x1f, 0x34, 0x84, 0xd1, 0x3c, 0xe4, 0x9d, 0xc4, 0x58, 0x77, 0x22, 0x09, 0x50, 0x3f,
	0x28, 0xbc, 0x74, 0xdc, 0xef, 0xd4, 0x46, 0x76, 0x51, 0x91, 0x3e, 0xd8, 0xb4, 0xfb, 0x15, 0x7b
};

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV];
	uint8_t pub[64];
	uint8_t a[64], b[64];

#ifdef MP_CRYPTO_SCA
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp256r1_public(priv, pub) != TRUE)
		return(host_fail("public"));
	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, "sample", 6, a) != 64 || memcmp(a, hedge_sig, 64) != 0)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, a, 64) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, "sample", 6, b) != 64 || memcmp(a, b, 64) == 0)
		return(host_fail("hedge b"));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, b, 64) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, "sample", 6, a) != 64 || memcmp(a, kat_sig, 64) != 0)
		return(host_fail("fallback"));
	memset(a, 0xa5, 64);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, "sample", 6, a) != 0 || a[0] != 0xa5)
		return(host_fail("entropy"));
	test_mask_entropy_fail = 0;
#else
	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp256r1_public(priv, pub) != TRUE)
		return(host_fail("public"));
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, "sample", 6, a) != 64 || memcmp(a, hedge_sig, 64) != 0)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, "sample", 6, b) != 64)
		return(host_fail("hedge b"));
	if(memcmp(a, b, 64) == 0)
		return(host_fail("hedge same"));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, a, 64) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, b, 64) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, "sample", 6, a) != 64 || memcmp(a, kat_sig, 64) != 0)
		return(host_fail("fallback"));
#endif
	host_report("ecdsa brainpoolp256r1 hedge");
	return(0);
}
