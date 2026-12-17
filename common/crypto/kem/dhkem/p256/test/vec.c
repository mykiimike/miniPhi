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

/* Host vectors. Not linked into the firmware.
 * RFC 9180 appendix A.3, DHKEM(P-256, HKDF-SHA256), HKDF-SHA256, AES-128-GCM.
 * Key pairs are DeriveKeyPair(ikm). Encaps coins are ikmE. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_KDF_HKDF
#define SUPPORT_COMMON_CRYPTO_KEM
#define SUPPORT_COMMON_CRYPTO_KEM_P256
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hkdf.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/weierstrass.h>
#include <crypto/p256.h>
#include <crypto/kem.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <crypto/ct.h>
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
#include "../../../../kdf/hkdf/hkdf.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../../../dhkem.c"
#include "../p256.c"
#include "../../../index.c"

/* RFC 9180 appendix A.3.1 */
static const uint8_t _ikmR[32] = {
	0x66, 0x8b, 0x37, 0x17, 0x1f, 0x10, 0x72, 0xf3, 0xcf, 0x12, 0xea, 0x8a, 0x23, 0x6a, 0x45, 0xdf,
	0x23, 0xfc, 0x13, 0xb8, 0x2a, 0xf3, 0x60, 0x9a, 0xd1, 0xe3, 0x54, 0xf6, 0xef, 0x81, 0x75, 0x50,
};
static const uint8_t _skRm[32] = {
	0xf3, 0xce, 0x7f, 0xda, 0xe5, 0x7e, 0x1a, 0x31, 0x0d, 0x87, 0xf1, 0xeb, 0xbd, 0xe6, 0xf3, 0x28,
	0xbe, 0x0a, 0x99, 0xcd, 0xbc, 0xad, 0xf4, 0xd6, 0x58, 0x9c, 0xf2, 0x9d, 0xe4, 0xb8, 0xff, 0xd2,
};
static const uint8_t _pkRm[65] = {
	0x04, 0xfe, 0x8c, 0x19, 0xce, 0x09, 0x05, 0x19, 0x1e, 0xbc, 0x29, 0x8a, 0x92, 0x45, 0x79, 0x25,
	0x31, 0xf2, 0x6f, 0x0c, 0xec, 0xe2, 0x46, 0x06, 0x39, 0xe8, 0xbc, 0x39, 0xcb, 0x7f, 0x70, 0x6a,
	0x82, 0x6a, 0x77, 0x9b, 0x4c, 0xf9, 0x69, 0xb8, 0xa0, 0xe5, 0x39, 0xc7, 0xf6, 0x2f, 0xb3, 0xd3,
	0x0a, 0xd6, 0xaa, 0x8f, 0x80, 0xe3, 0x0f, 0x1d, 0x12, 0x8a, 0xaf, 0xd6, 0x8a, 0x2c, 0xe7, 0x2e,
	0xa0,
};
static const uint8_t _ikmE[32] = {
	0x42, 0x70, 0xe5, 0x4f, 0xfd, 0x08, 0xd7, 0x9d, 0x59, 0x28, 0x02, 0x0a, 0xf4, 0x68, 0x6d, 0x8f,
	0x6b, 0x7d, 0x35, 0xdb, 0xe4, 0x70, 0x26, 0x5f, 0x1f, 0x5a, 0xa2, 0x28, 0x16, 0xce, 0x86, 0x0e,
};
static const uint8_t _skEm[32] = {
	0x49, 0x95, 0x78, 0x8e, 0xf4, 0xb9, 0xd6, 0x13, 0x2b, 0x24, 0x9c, 0xe5, 0x9a, 0x77, 0x28, 0x14,
	0x93, 0xeb, 0x39, 0xaf, 0x37, 0x3d, 0x23, 0x6a, 0x1f, 0xe4, 0x15, 0xcb, 0x0c, 0x2d, 0x7b, 0xeb,
};
static const uint8_t _enc[65] = {
	0x04, 0xa9, 0x27, 0x19, 0xc6, 0x19, 0x5d, 0x50, 0x85, 0x10, 0x4f, 0x46, 0x9a, 0x8b, 0x98, 0x14,
	0xd5, 0x83, 0x8f, 0xf7, 0x2b, 0x60, 0x50, 0x1e, 0x2c, 0x44, 0x66, 0xe5, 0xe6, 0x7b, 0x32, 0x5a,
	0xc9, 0x85, 0x36, 0xd7, 0xb6, 0x1a, 0x1a, 0xf4, 0xb7, 0x8e, 0x5b, 0x7f, 0x95, 0x1c, 0x09, 0x00,
	0xbe, 0x86, 0x3c, 0x40, 0x3c, 0xe6, 0x5c, 0x9b, 0xfc, 0xb9, 0x38, 0x26, 0x57, 0x22, 0x2d, 0x18,
	0xc4,
};
static const uint8_t _ss[32] = {
	0xc0, 0xd2, 0x6a, 0xea, 0xb5, 0x36, 0x60, 0x9a, 0x57, 0x2b, 0x07, 0x69, 0x5d, 0x93, 0x3b, 0x58,
	0x9d, 0xcf, 0x36, 0x3f, 0xf9, 0xd9, 0x3c, 0x93, 0xad, 0xea, 0x53, 0x7a, 0xea, 0xbb, 0x8c, 0xb8,
};
static const uint8_t _n[32] = {
	0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xbc, 0xe6, 0xfa, 0xad, 0xa7, 0x17, 0x9e, 0x84, 0xf3, 0xb9, 0xca, 0xc2, 0xfc, 0x63, 0x25, 0x51,
};

static int _untouched(const uint8_t *p, unsigned int n, uint8_t v) {
	unsigned int i;

	for(i = 0; i < n; i++)
		if(p[i] != v)
			return(0);
	return(1);
}

int main(void) {
	uint8_t priv[32], pub[65], coins[32], ss[32], ct[65], back[32];
	uint8_t bad[65], zero[32], nsk[32];
	const mp_crypto_kem_algo_t *algo;

	if(mp_crypto_p256_keypair(_ikmR, 32, priv, 32, pub, 65) != TRUE)
		return(host_fail("p256 keypair"));
	if(memcmp(priv, _skRm, 32) != 0)
		return(host_fail("p256 skRm"));
	if(memcmp(pub, _pkRm, 65) != 0)
		return(host_fail("p256 pkRm"));
	if(mp_crypto_p256_keypair(_ikmE, 32, priv, 32, pub, 65) != TRUE)
		return(host_fail("p256 eph keypair"));
	if(memcmp(priv, _skEm, 32) != 0)
		return(host_fail("p256 skEm"));
	if(memcmp(pub, _enc, 65) != 0)
		return(host_fail("p256 pkEm"));
	host_valid_n += 2;

	if(mp_crypto_p256_keypair(_ikmR, 32, priv, 32, pub, 65) != TRUE)
		return(host_fail("p256 recip"));
	memcpy(coins, _ikmE, 32);
	if(mp_crypto_p256_encaps(pub, 65, coins, 32, ss, 32, ct, 65) != 65)
		return(host_fail("p256 encaps"));
	if(memcmp(ct, _enc, 65) != 0)
		return(host_fail("p256 enc"));
	if(memcmp(ss, _ss, 32) != 0)
		return(host_fail("p256 shared_secret"));
	if(mp_crypto_p256_decaps(priv, 32, ct, 65, back, 32) != YES)
		return(host_fail("p256 decaps"));
	if(memcmp(back, _ss, 32) != 0)
		return(host_fail("p256 decaps secret"));
	host_valid_n += 1;

	algo = mp_crypto_kem_find("P256");
	if(!algo || algo->pubSize != 65 || algo->ctSize != 65 || algo->ssSize != 32)
		return(host_fail("p256 find"));
	if(mp_crypto_kem_keypair("P256", _ikmR, 32, priv, 32, pub, 65) != TRUE)
		return(host_fail("p256 kem keypair"));
	if(mp_crypto_kem_encaps("P256", pub, 65, _ikmE, 32, ss, 32, ct, 65) != 65)
		return(host_fail("p256 kem encaps"));
	if(memcmp(ss, _ss, 32) != 0 || memcmp(ct, _enc, 65) != 0)
		return(host_fail("p256 kem secret"));
	if(mp_crypto_kem_decaps("P256", priv, 32, ct, 65, back, 32) != YES || memcmp(back, _ss, 32) != 0)
		return(host_fail("p256 kem decaps"));
	host_valid_n += 1;

	memset(priv, 0xa5, 32);
	memset(pub, 0xa5, 65);
	if(mp_crypto_p256_keypair(_ikmR, 31, priv, 32, pub, 65) != FALSE)
		return(host_fail("p256 short seed"));
	if(!_untouched(priv, 32, 0xa5) || !_untouched(pub, 65, 0xa5))
		return(host_fail("p256 short seed wrote"));

	memset(ss, 0xa5, 32);
	memset(ct, 0xa5, 65);
	if(mp_crypto_p256_encaps(_pkRm, 64, _ikmE, 32, ss, 32, ct, 65) != 0)
		return(host_fail("p256 short pub"));
	if(!_untouched(ss, 32, 0xa5) || !_untouched(ct, 65, 0xa5))
		return(host_fail("p256 short pub wrote"));

	memcpy(bad, _pkRm, 65);
	bad[0] = 0x02;
	memset(ss, 0xa5, 32);
	memset(ct, 0xa5, 65);
	if(mp_crypto_p256_encaps(bad, 65, _ikmE, 32, ss, 32, ct, 65) != 0)
		return(host_fail("p256 compressed"));
	if(!_untouched(ss, 32, 0xa5) || !_untouched(ct, 65, 0xa5))
		return(host_fail("p256 compressed wrote"));

	memcpy(bad, _pkRm, 65);
	bad[64] ^= 1;
	memset(ss, 0xa5, 32);
	memset(ct, 0xa5, 65);
	if(mp_crypto_p256_encaps(bad, 65, _ikmE, 32, ss, 32, ct, 65) != 0)
		return(host_fail("p256 off curve"));
	if(!_untouched(ss, 32, 0xa5) || !_untouched(ct, 65, 0xa5))
		return(host_fail("p256 off curve wrote"));

	memset(bad, 0, 65);
	bad[0] = 0x04;
	memset(ss, 0xa5, 32);
	memset(ct, 0xa5, 65);
	if(mp_crypto_p256_encaps(bad, 65, _ikmE, 32, ss, 32, ct, 65) != 0)
		return(host_fail("p256 identity"));
	if(!_untouched(ss, 32, 0xa5) || !_untouched(ct, 65, 0xa5))
		return(host_fail("p256 identity wrote"));

	memset(zero, 0, 32);
	memset(ss, 0xa5, 32);
	if(mp_crypto_p256_decaps(zero, 32, _enc, 65, ss, 32) != NO)
		return(host_fail("p256 scalar 0"));
	if(!_untouched(ss, 32, 0xa5))
		return(host_fail("p256 scalar 0 wrote"));

	memcpy(nsk, _n, 32);
	memset(ss, 0xa5, 32);
	if(mp_crypto_p256_decaps(nsk, 32, _enc, 65, ss, 32) != NO)
		return(host_fail("p256 scalar n"));
	if(!_untouched(ss, 32, 0xa5))
		return(host_fail("p256 scalar n wrote"));

	memcpy(priv, _skRm, 32);
	memset(ss, 0xa5, 32);
	if(mp_crypto_p256_decaps(priv, 32, _enc, 64, ss, 32) != NO)
		return(host_fail("p256 short ct"));
	if(!_untouched(ss, 32, 0xa5))
		return(host_fail("p256 short ct wrote"));

	memcpy(bad, _enc, 65);
	bad[0] = 0x03;
	memset(ss, 0xa5, 32);
	if(mp_crypto_p256_decaps(priv, 32, bad, 65, ss, 32) != NO)
		return(host_fail("p256 ct compressed"));
	if(!_untouched(ss, 32, 0xa5))
		return(host_fail("p256 ct compressed wrote"));

	if(mp_crypto_p256_decaps_fuse(NULL, NULL, 0, _enc, 65, ss, 32) != NO)
		return(host_fail("p256 fuse"));
	host_invalid_n += 10;

#ifdef MP_CRYPTO_SCA
	{
		memset(priv, 0xa5, 32);
		memset(pub, 0xa5, 65);
		memset(ss, 0xa5, 32);
		memset(ct, 0xa5, 65);
		test_mask_entropy_fail = 1;
		if(mp_crypto_p256_keypair(_ikmR, 32, priv, 32, pub, 65) != FALSE)
			return(host_fail("p256 entropy key"));
		if(priv[0] != 0xa5 || pub[0] != 0xa5)
			return(host_fail("p256 entropy key wrote"));
		if(mp_crypto_p256_encaps(_pkRm, 65, _ikmE, 32, ss, 32, ct, 65) != 0)
			return(host_fail("p256 entropy enc"));
		if(ss[0] != 0xa5 || ct[0] != 0xa5)
			return(host_fail("p256 entropy enc wrote"));
		memcpy(priv, _skRm, 32);
		if(mp_crypto_p256_decaps(priv, 32, _enc, 65, ss, 32) != NO)
			return(host_fail("p256 entropy dec"));
		if(ss[0] != 0xa5)
			return(host_fail("p256 entropy dec wrote"));
		test_mask_entropy_fail = 0;
	}
#endif
	host_report("p256");
	return(0);
}
