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
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1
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
#include <crypto/ecdsa_secp256k1.h>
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
#include "../ecdsa_secp256k1.c"

static const uint8_t kat_priv[32] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
};
/* Pure RFC 6979, secp256k1, SHA-256, message "sample". */
static const uint8_t kat_sig[64] = {
	0x43, 0x23, 0x10, 0xe3, 0x2c, 0xb8, 0x0e, 0xb6, 0x50, 0x3a, 0x26, 0xce, 0x83, 0xcc, 0x16, 0x5c,
	0x78, 0x3b, 0x87, 0x08, 0x45, 0xfb, 0x8a, 0xad, 0x6d, 0x97, 0x08, 0x89, 0xfc, 0xd7, 0xa6, 0xc8,
	0x53, 0x01, 0x28, 0xb6, 0xb8, 0x1c, 0x54, 0x88, 0x74, 0xa6, 0x30, 0x5d, 0x93, 0xed, 0x07, 0x1c,
	0xa6, 0xe0, 0x50, 0x74, 0xd8, 0x58, 0x63, 0xd4, 0x05, 0x6c, 0xe8, 0x9b, 0x02, 0xbf, 0xab, 0x69,
};

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
	uint8_t pub[64];
	uint8_t a[64], b[64];

	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_secp256k1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("hedge import"));
	mp_crypto_ecdsa_secp256k1_public(priv, pub);
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, a) != 64)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, b) != 64)
		return(host_fail("hedge b"));
	if(memcmp(a, b, 64) == 0)
		return(host_fail("hedge same"));
	if(memcmp(a, kat_sig, 64) == 0 || memcmp(b, kat_sig, 64) == 0)
		return(host_fail("hedge deterministic"));
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "sample", 6, a, 64) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "sample", 6, b, 64) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, a) != 64 || memcmp(a, kat_sig, 64) != 0)
		return(host_fail("hedge fallback"));
#ifdef MP_CRYPTO_SCA
	/* The hedge draw and the mask generator are different sources. No mask entropy fails the signature. */
	memset(a, 0xa5, 64);
	test_mask_entropy_fail = 1;
	rng_fail = 0;
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, a) != 0)
		return(host_fail("hedge entropy"));
	if(a[0] != 0xa5)
		return(host_fail("hedge entropy wrote"));
	test_mask_entropy_fail = 0;
#endif
	host_report("ecdsa hedge");
	return(0);
}
