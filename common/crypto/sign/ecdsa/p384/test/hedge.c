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

/* Hedged RFC 6979 for P-384. Not linked into the firmware.
 * MP_CRYPTO_ECDSA_P384_DETERMINISTIC is off. A failed draw is the pure
 * RFC 6979 known answer. With MP_CRYPTO_SCA the same signatures come from
 * shares, and a missing mask generator writes nothing. */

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
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384
#define MP_CRYPTO_ECDSA_P384_VERIFY_SIGNED
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/rng.h>
#include "../ecdsa_p384.h"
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
#include "../ecdsa_p384.c"

static const uint8_t kat_priv[48] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
};
/* First draw is bytes 1..48. */
static const uint8_t hedge_sig[96] = {
	0x9c, 0xa1, 0x1c, 0xcc, 0x3e, 0xb1, 0x9c, 0xc3, 0x15, 0x0e, 0xab, 0xc8, 0x45, 0xc0, 0x32, 0x05,
	0x20, 0xe8, 0x1e, 0x93, 0xc0, 0xae, 0xff, 0xb5, 0x08, 0x73, 0xfa, 0x5e, 0xb4, 0x35, 0xbd, 0xed,
	0x81, 0x14, 0x79, 0x0d, 0x79, 0x1e, 0xd7, 0xd2, 0x3e, 0x57, 0x47, 0x6c, 0xc8, 0xbf, 0x84, 0xfb,
	0x26, 0xef, 0x1c, 0x81, 0xa9, 0x65, 0x2d, 0x43, 0xc0, 0x36, 0x56, 0x6c, 0x25, 0xba, 0x16, 0xbd,
	0x42, 0x4d, 0xbd, 0x71, 0x43, 0x7f, 0xef, 0x58, 0x30, 0x60, 0xfb, 0x70, 0x23, 0x7c, 0x82, 0x08,
	0x01, 0x04, 0xdb, 0xd1, 0xee, 0xfb, 0x6d, 0xde, 0xe6, 0x60, 0x73, 0xef, 0xf0, 0xd6, 0x62, 0x42,
};
static const uint8_t kat_sig[96] = {
	0x8a, 0x59, 0x8b, 0xc9, 0x0c, 0x74, 0x07, 0x2f, 0x50, 0x78, 0xda, 0xa2, 0xdb, 0xd3, 0xef, 0xb9,
	0xad, 0xd6, 0xe3, 0xe3, 0xe3, 0x76, 0x36, 0x0d, 0xde, 0x25, 0xd2, 0xe7, 0x8c, 0x64, 0xae, 0xc9,
	0xda, 0xe5, 0x82, 0x1d, 0x42, 0xbe, 0xe6, 0x45, 0x3c, 0xe7, 0x41, 0xb1, 0x07, 0x07, 0x60, 0x9b,
	0xc9, 0x88, 0xbf, 0x3d, 0xbd, 0x01, 0xad, 0x09, 0x07, 0x17, 0x75, 0x00, 0x70, 0xca, 0xca, 0xf8,
	0x13, 0x00, 0x21, 0x72, 0x82, 0x59, 0x20, 0x93, 0x1a, 0xbf, 0xf9, 0x37, 0x4e, 0xcf, 0x8d, 0x7d,
	0x2d, 0xd6, 0x4d, 0xbd, 0x99, 0x61, 0x76, 0xa4, 0x19, 0xc6, 0xbe, 0x67, 0x97, 0xeb, 0x6e, 0x19,
};

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_P384_PRIV];
	uint8_t pub[96];
	uint8_t a[96], b[96];

#ifdef MP_CRYPTO_SCA
	if(mp_crypto_ecdsa_p384_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_p384_public(priv, pub) != TRUE)
		return(host_fail("public"));
	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_p384_sign(priv, "sample", 6, a) != 96 || memcmp(a, hedge_sig, 96) != 0)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, a, 96) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_p384_sign(priv, "sample", 6, b) != 96 || memcmp(a, b, 96) == 0)
		return(host_fail("hedge b"));
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, b, 96) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_p384_sign(priv, "sample", 6, a) != 96 || memcmp(a, kat_sig, 96) != 0)
		return(host_fail("fallback"));
	memset(a, 0xa5, 96);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_p384_sign(priv, "sample", 6, a) != 0 || a[0] != 0xa5)
		return(host_fail("entropy"));
	test_mask_entropy_fail = 0;
#else
	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_ecdsa_p384_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_p384_public(priv, pub) != TRUE)
		return(host_fail("public"));
	if(mp_crypto_ecdsa_p384_sign(priv, "sample", 6, a) != 96 || memcmp(a, hedge_sig, 96) != 0)
		return(host_fail("hedge a"));
	if(mp_crypto_ecdsa_p384_sign(priv, "sample", 6, b) != 96)
		return(host_fail("hedge b"));
	if(memcmp(a, b, 96) == 0)
		return(host_fail("hedge same"));
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, a, 96) != YES)
		return(host_fail("hedge a verify"));
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, b, 96) != YES)
		return(host_fail("hedge b verify"));
	rng_fail = 1;
	if(mp_crypto_ecdsa_p384_sign(priv, "sample", 6, a) != 96 || memcmp(a, kat_sig, 96) != 0)
		return(host_fail("fallback"));
#endif
	host_report("ecdsa p384 hedge");
	return(0);
}
