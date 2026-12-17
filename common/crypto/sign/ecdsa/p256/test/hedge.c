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

/* Hedged RFC 6979 (section 3.6). Not linked into the firmware.
 * MP_CRYPTO_ECDSA_DETERMINISTIC is off, so two draws produce two signatures.
 * A failed draw falls back to the pure RFC 6979 known answer. */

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
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P256
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define MP_CRYPTO_ECDSA_VERIFY_SIGNED
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/rng.h>
#include <crypto/ecdsa_p256.h>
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
#include "../ecdsa_p256.c"

static const uint8_t kat_priv[32] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
};
/* First draw is bytes 1..32, RFC 6979 section 3.6 additional input. */
static const uint8_t hedge_sig[64] = {
	0xb7, 0xde, 0x98, 0x12, 0xf6, 0x87, 0x47, 0x18, 0x0b, 0x14, 0x25, 0xa8, 0x9a, 0xcc, 0xde, 0x61,
	0xa8, 0xf2, 0xc7, 0x11, 0xbb, 0x24, 0x12, 0x50, 0x61, 0x77, 0xfa, 0xf7, 0xb1, 0x94, 0x18, 0x67,
	0x30, 0x38, 0xfc, 0x07, 0xf0, 0x42, 0x0c, 0xf7, 0x3c, 0x95, 0x7c, 0x8f, 0x99, 0x00, 0xd7, 0x23,
	0x45, 0x70, 0x05, 0xce, 0x44, 0xf6, 0xb8, 0x42, 0xc7, 0xcb, 0x0b, 0xc5, 0xc6, 0xbb, 0x44, 0x33,
};
static const uint8_t kat_sig[64] = {
	0xef, 0xd4, 0x8b, 0x2a, 0xac, 0xb6, 0xa8, 0xfd, 0x11, 0x40, 0xdd, 0x9c, 0xd4, 0x5e, 0x81, 0xd6,
	0x9d, 0x2c, 0x87, 0x7b, 0x56, 0xaa, 0xf9, 0x91, 0xc3, 0x4d, 0x0e, 0xa8, 0x4e, 0xaf, 0x37, 0x16,
	0xf7, 0xcb, 0x1c, 0x94, 0x2d, 0x65, 0x7c, 0x41, 0xd4, 0x36, 0xc7, 0xa1, 0xb6, 0xe2, 0x9f, 0x65,
	0xf3, 0xe9, 0x00, 0xdb, 0xb9, 0xaf, 0xf4, 0x06, 0x4d, 0xc4, 0xab, 0x2f, 0x84, 0x3a, 0xcd, 0xa8,
};

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_P256_PRIV];
	uint8_t pub[64];
	uint8_t a[64], b[64];

	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_p256_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("hedge import"));
	mp_crypto_ecdsa_p256_public(priv, pub);
	if(mp_crypto_ecdsa_p256_sign(priv, "sample", 6, a) != 64 || memcmp(a, hedge_sig, 64) != 0)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_p256_sign(priv, "sample", 6, b) != 64)
		return(host_fail("hedge b"));
	if(memcmp(a, b, 64) == 0)
		return(host_fail("hedge same"));
	if(memcmp(a, kat_sig, 64) == 0 || memcmp(b, kat_sig, 64) == 0)
		return(host_fail("hedge deterministic"));
	if(mp_crypto_ecdsa_p256_verify(pub, "sample", 6, a, 64) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_p256_verify(pub, "sample", 6, b, 64) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_p256_sign(priv, "sample", 6, a) != 64 || memcmp(a, kat_sig, 64) != 0)
		return(host_fail("hedge fallback"));
#ifdef MP_CRYPTO_SCA
	/* The hedge draw and the mask generator are different sources. No mask entropy fails the signature. */
	memset(a, 0xa5, 64);
	test_mask_entropy_fail = 1;
	rng_fail = 0;
	if(mp_crypto_ecdsa_p256_sign(priv, "sample", 6, a) != 0)
		return(host_fail("hedge entropy"));
	if(a[0] != 0xa5)
		return(host_fail("hedge entropy wrote"));
	test_mask_entropy_fail = 0;
#endif
	host_report("ecdsa hedge");
	return(0);
}
