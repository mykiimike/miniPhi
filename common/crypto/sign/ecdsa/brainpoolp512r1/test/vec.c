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

/* Host vectors for ECDSA brainpoolP512r1. Not linked into the firmware.
 * Domain parameters are RFC 5639. The signature is Botan
 * src/tests/data/pubkey/ecdsa_rfc6979.vec, Group = brainpool512r1,
 * X as the private key, Msg = "sample", Hash = SHA-512.
 * RFC 6979 itself has no Brainpool examples. The public key, the curve
 * equation and an independent verification were checked before this
 * file was written. With MP_CRYPTO_SCA the same deterministic signature
 * is produced from shares. Both s and n-s verify. */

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
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_ECDSA_BRAINPOOLP512R1_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_BRAINPOOLP512R1_VERIFY_SIGNED
#define MP_CRYPTO_SELFTEST_ECDSA_BRAINPOOLP512R1
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_brainpoolp512r1.h>
#include <crypto/selftest.h>
#include <crypto/sign.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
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
#include "../../../index.c"
#include "../../../../selftest/sign/ecdsa_brainpoolp512r1.c"

static const uint8_t kat_priv[64] = {
	0x25, 0x90, 0x0c, 0xa9, 0xde, 0x51, 0x61, 0x47, 0xbb, 0x6b, 0x2c, 0x8f, 0x73, 0x8d, 0x24, 0x56,
	0x1b, 0x4e, 0xcd, 0xfc, 0x4d, 0xc6, 0x1c, 0x7d, 0xb0, 0x7e, 0x19, 0xc2, 0x0e, 0x42, 0xc2, 0x37,
	0x19, 0x9d, 0x97, 0xf1, 0x58, 0xb6, 0x08, 0x42, 0xa9, 0x69, 0x05, 0xa6, 0x89, 0x28, 0x93, 0x80,
	0xce, 0x56, 0xfc, 0xbd, 0x3a, 0x58, 0xc3, 0x66, 0xe3, 0x5e, 0x50, 0x93, 0x3e, 0x7d, 0xec, 0x45
};
static const uint8_t kat_pub[128] = {
	0x60, 0x05, 0xb4, 0x0f, 0x1a, 0x92, 0x25, 0x36, 0x73, 0xbc, 0x92, 0x23, 0x6b, 0x74, 0x24, 0x76,
	0xe8, 0xd5, 0x86, 0xad, 0x64, 0xf0, 0xbe, 0xe7, 0xcb, 0xab, 0x67, 0xf2, 0x1a, 0xe3, 0x50, 0x80,
	0x79, 0x95, 0xdd, 0x08, 0xa2, 0xea, 0xad, 0xa5, 0xb8, 0x64, 0xdb, 0xaa, 0x37, 0x92, 0x83, 0x08,
	0xc1, 0x95, 0x41, 0xbf, 0xd5, 0xa0, 0x14, 0x7a, 0x52, 0xc4, 0xb7, 0x5d, 0x9e, 0x70, 0xf3, 0xd7,
	0x95, 0x16, 0xec, 0x59, 0x81, 0x7b, 0x02, 0xcb, 0x9b, 0x58, 0x34, 0x28, 0x45, 0x85, 0xc8, 0x6b,
	0xb5, 0x30, 0x5d, 0x42, 0xfc, 0xcd, 0xcd, 0x95, 0xa5, 0xd2, 0x66, 0x64, 0x4f, 0xe4, 0x11, 0x97,
	0x04, 0x72, 0x64, 0xa0, 0x3b, 0xbf, 0x75, 0x79, 0xf1, 0xb0, 0x3e, 0xe7, 0x28, 0x95, 0x68, 0xa8,
	0x96, 0x26, 0xc8, 0xab, 0xc9, 0x48, 0xda, 0xb8, 0x39, 0x58, 0x4c, 0x97, 0x33, 0xc9, 0x91, 0xaa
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
static const uint8_t kat_nsig[128] = {
	0x5e, 0xbf, 0x8a, 0xcf, 0x5d, 0xd1, 0xf9, 0x78, 0xc5, 0x1d, 0x27, 0xbe, 0x83, 0x7b, 0x20, 0x9d,
	0xa5, 0xf2, 0xb5, 0xe4, 0x76, 0xa4, 0xfd, 0x20, 0x2d, 0x69, 0xf7, 0x49, 0x58, 0x51, 0x04, 0x6f,
	0x61, 0xd2, 0xb0, 0xd7, 0x29, 0xa1, 0x96, 0x94, 0x73, 0xf3, 0x32, 0xa9, 0x6b, 0x89, 0x4b, 0x30,
	0xe0, 0x8b, 0x32, 0xb9, 0x43, 0x8b, 0x85, 0xa3, 0xef, 0x3f, 0x4f, 0x81, 0x76, 0xb3, 0xfb, 0xc6,
	0x17, 0x5e, 0xb6, 0x9d, 0xc3, 0xa1, 0x42, 0x46, 0xa6, 0xca, 0x4e, 0x68, 0xc1, 0x7a, 0xa9, 0xa1,
	0xda, 0x7e, 0xb6, 0x5b, 0xce, 0x08, 0x9d, 0x20, 0x43, 0xff, 0x41, 0xeb, 0xcf, 0x87, 0x42, 0x9a,
	0x95, 0xd1, 0x92, 0x8b, 0xc4, 0x9d, 0x5c, 0xea, 0x88, 0x71, 0xea, 0x78, 0x70, 0x43, 0xa5, 0x90,
	0xe4, 0x22, 0x6b, 0xb5, 0xbf, 0x4e, 0xf6, 0x0e, 0xed, 0xd6, 0x05, 0xcd, 0x82, 0x37, 0x78, 0x68
};
/* 72 bytes of 0x11, reduced mod n. */
static const uint8_t dmid[64] = {
	0x2e, 0x89, 0x29, 0x4d, 0x2f, 0x6f, 0xa2, 0xf4, 0x1b, 0xe3, 0x25, 0x3e, 0xb2, 0x4a, 0xbc, 0x03,
	0xe4, 0x81, 0x2c, 0x13, 0x28, 0xad, 0xe2, 0x07, 0xe4, 0x70, 0xd2, 0xb5, 0xa9, 0x47, 0xa9, 0xe8,
	0xba, 0xd7, 0x0d, 0xf0, 0x2f, 0x89, 0x2f, 0x2f, 0xc8, 0x10, 0xe7, 0xa3, 0x01, 0xdc, 0x73, 0xb6,
	0x42, 0x66, 0xb7, 0x7e, 0xdb, 0xac, 0xae, 0x30, 0x26, 0xcf, 0x6d, 0xa3, 0x61, 0xea, 0xa0, 0x67
};
/* 128 bytes of 0x11, reduced mod n. */
static const uint8_t dwide[64] = {
	0x66, 0x4c, 0xe2, 0x8b, 0xd2, 0x30, 0x25, 0x11, 0xc5, 0xa2, 0x8d, 0xea, 0x83, 0xb5, 0x00, 0xf8,
	0xda, 0x62, 0x2d, 0x26, 0x63, 0x06, 0xc0, 0xd2, 0x91, 0xce, 0x50, 0x2a, 0x3f, 0xcd, 0xf4, 0x5c,
	0x27, 0x86, 0xbc, 0xfc, 0xe7, 0xc0, 0xbf, 0x83, 0x5a, 0x54, 0xe3, 0x81, 0xe1, 0x23, 0xb9, 0xea,
	0x21, 0x78, 0xe3, 0x6c, 0xdb, 0x34, 0xbd, 0x1e, 0xa2, 0x0e, 0xf0, 0xd0, 0x3f, 0x21, 0x12, 0xc8
};
/* Field prime: this x is not a field element. */
static const uint8_t P[64] = {
	0xaa, 0xdd, 0x9d, 0xb8, 0xdb, 0xe9, 0xc4, 0x8b, 0x3f, 0xd4, 0xe6, 0xae, 0x33, 0xc9, 0xfc, 0x07,
	0xcb, 0x30, 0x8d, 0xb3, 0xb3, 0xc9, 0xd2, 0x0e, 0xd6, 0x63, 0x9c, 0xca, 0x70, 0x33, 0x08, 0x71,
	0x7d, 0x4d, 0x9b, 0x00, 0x9b, 0xc6, 0x68, 0x42, 0xae, 0xcd, 0xa1, 0x2a, 0xe6, 0xa3, 0x80, 0xe6,
	0x28, 0x81, 0xff, 0x2f, 0x2d, 0x82, 0xc6, 0x85, 0x28, 0xaa, 0x60, 0x56, 0x58, 0x3a, 0x48, 0xf3
};
static const uint8_t N[64] = {
	0xaa, 0xdd, 0x9d, 0xb8, 0xdb, 0xe9, 0xc4, 0x8b, 0x3f, 0xd4, 0xe6, 0xae, 0x33, 0xc9, 0xfc, 0x07,
	0xcb, 0x30, 0x8d, 0xb3, 0xb3, 0xc9, 0xd2, 0x0e, 0xd6, 0x63, 0x9c, 0xca, 0x70, 0x33, 0x08, 0x70,
	0x55, 0x3e, 0x5c, 0x41, 0x4c, 0xa9, 0x26, 0x19, 0x41, 0x86, 0x61, 0x19, 0x7f, 0xac, 0x10, 0x47,
	0x1d, 0xb1, 0xd3, 0x81, 0x08, 0x5d, 0xda, 0xdd, 0xb5, 0x87, 0x96, 0x82, 0x9c, 0xa9, 0x00, 0x69
};

static void be_one(uint8_t out[64]) {
	memset(out, 0, 64);
	out[63] = 1;
}

static int generic_api(void) {
	const mp_crypto_sign_algo_t *a = mp_crypto_sign_find("ECDSA_BRAINPOOLP512R1");
	uint8_t priv[MP_CRYPTO_SIGN_PRIV_MAX], pub[MP_CRYPTO_SIGN_PUB_MAX];
	uint8_t sig[MP_CRYPTO_SIGN_SIG_MAX], invalid[MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV] = { 0 };
	uint8_t guard[MP_CRYPTO_SIGN_PRIV_MAX + MP_CRYPTO_SIGN_PUB_MAX + MP_CRYPTO_SIGN_SIG_MAX];

	_Static_assert(MP_CRYPTO_SIGN_PUB_MAX >= MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PUB, "brainpoolP512r1 public buffer");
	_Static_assert(MP_CRYPTO_SIGN_SIG_MAX >= MP_CRYPTO_ECDSA_BRAINPOOLP512R1_SIG, "brainpoolP512r1 signature buffer");
	if(!a || a->pubSize != sizeof(kat_pub) || a->sigSize != sizeof(kat_sig) ||
		a->sign_fuse || mp_crypto_sign_verify(a->name, kat_pub, "sample", 6, kat_sig, sizeof(kat_sig)) != YES)
		return(host_fail("brainpoolP512r1 generic metadata or verification"));
	if(mp_crypto_selftest_ecdsa_brainpoolp512r1() != YES)
		return(host_fail("brainpoolP512r1 firmware self-test"));
	memset(guard, 0xa5, sizeof(guard));
	memcpy(sig, guard, sizeof(sig));
	memcpy(priv, guard, sizeof(priv));
	if(mp_crypto_sign_to(a->name, invalid, priv, "sample", 6, sig) != 0 ||
		memcmp(sig, guard, sizeof(sig)) != 0 || memcmp(priv, guard, sizeof(priv)) != 0)
		return(host_fail("brainpoolP512r1 generic refused key modified output"));
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_sign_keypair(a->name, kat_priv, sizeof(kat_priv), priv, pub) != TRUE ||
		memcmp(pub, kat_pub, sizeof(kat_pub)) != 0 ||
		mp_crypto_sign(a->name, priv, "sample", 6, sig) != sizeof(kat_sig) ||
		memcmp(sig, kat_sig, sizeof(kat_sig)) != 0)
		return(host_fail("brainpoolP512r1 protected dispatcher"));
	test_mask_entropy_fail = 1;
	memcpy(sig, guard, sizeof(sig));
	if(mp_crypto_sign(a->name, priv, "sample", 6, sig) != 0 || memcmp(sig, guard, sizeof(sig)) != 0)
		return(host_fail("brainpoolP512r1 protected entropy"));
	test_mask_entropy_fail = 0;
#else
	if(mp_crypto_sign_keypair(a->name, kat_priv, sizeof(kat_priv), priv, pub) != TRUE ||
		memcmp(pub, kat_pub, sizeof(kat_pub)) != 0 ||
		mp_crypto_sign(a->name, priv, "sample", 6, sig) != sizeof(kat_sig) ||
		memcmp(sig, kat_sig, sizeof(kat_sig)) != 0)
		return(host_fail("brainpoolP512r1 generic keypair or sign"));
#endif
	return(0);
}

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV], pub[128], sig[128], raw[64], one[64];
	uint8_t priv2[MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV];
	uint8_t seed[128];
	uint8_t aliased[MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PRIV + MP_CRYPTO_ECDSA_BRAINPOOLP512R1_PUB];
	unsigned int i;

	memset(seed, 0x11, sizeof(seed));
	memset(aliased, 0xa5, sizeof(aliased));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, sizeof(seed), aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_brainpoolp512r1_public(aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_brainpoolp512r1_priv_export(aliased, aliased + 1) != FALSE)
		return(host_fail("overlapping key outputs"));
	for(i = 0; i < sizeof(aliased); i++)
		if(aliased[i] != 0xa5)
			return(host_fail("overlapping key outputs wrote"));

	if(generic_api())
		return(1);

	memset(sig, 0, 128);
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(kat_pub, "sample", 6, sig, 128) == YES)
		return(host_fail("r = 0"));
	be_one(one);
	memcpy(sig, one, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(kat_pub, "sample", 6, sig, 128) == YES)
		return(host_fail("s = 0"));
	memcpy(sig, N, 64);
	memcpy(sig + 64, one, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(kat_pub, "sample", 6, sig, 128) == YES)
		return(host_fail("r = n"));
	memcpy(sig, one, 64);
	memcpy(sig + 64, N, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(kat_pub, "sample", 6, sig, 128) == YES)
		return(host_fail("s = n"));
	memcpy(pub, P, 64);
	memcpy(pub + 64, one, 64);
	memcpy(sig, one, 64);
	memcpy(sig + 64, one, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, sig, 128) == YES)
		return(host_fail("x = p"));
	memcpy(pub, N, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, sig, 128) == YES)
		return(host_fail("off curve"));
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "m", 1, sig, 127) == YES)
		return(host_fail("short sig"));
#ifdef MP_CRYPTO_SCA
	memset(priv, 0xa5, sizeof(priv));
	memset(pub, 0xa5, sizeof(pub));
	memset(sig, 0xa5, sizeof(sig));
	memset(seed, 0x11, 64);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 64, priv, pub) != FALSE)
		return(host_fail("entropy keypair"));
	if(priv[0] != 0xa5 || pub[0] != 0xa5)
		return(host_fail("entropy keypair wrote"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(kat_priv, priv) != FALSE)
		return(host_fail("entropy import"));
	if(priv[0] != 0xa5)
		return(host_fail("entropy import wrote"));
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("entropy sign"));
	if(sig[0] != 0xa5)
		return(host_fail("entropy sign wrote"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 64) != 0)
		return(host_fail("export"));
	if(mp_crypto_ecdsa_brainpoolp512r1_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 128) != 0)
		return(host_fail("public"));
	memcpy(priv2, priv, sizeof(priv));
	memset(raw, 0, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(raw, priv) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import again"));
	memcpy(priv2, priv, sizeof(priv));
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(priv, "sample", 6, sig) != 128 || memcmp(sig, kat_sig, 128) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, sig, 128) != YES)
		return(host_fail("verify"));
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, kat_nsig, 128) != YES)
		return(host_fail("n-s"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, sig, 128) == YES)
		return(host_fail("bad sig"));
	if(mp_crypto_ecdsa_brainpoolp512r1_sign_to(priv, priv, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(mp_crypto_ecdsa_brainpoolp512r1_sign_to(priv2, priv, "sample", 6, sig) != 128 || memcmp(sig, kat_sig, 128) != 0)
		return(host_fail("sign_to"));
	if(memcmp(priv2, priv, sizeof(priv)) == 0)
		return(host_fail("sign_to same slot"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 64) != 0)
		return(host_fail("sign_to key"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 64) != 0)
		return(host_fail("sign_to left source"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 63, priv, pub) != FALSE)
		return(host_fail("short seed"));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 64, priv, pub) != TRUE)
		return(host_fail("seed 64"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, seed, 64) != 0)
		return(host_fail("d64"));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 72, priv, pub) != TRUE)
		return(host_fail("seed 72"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, dmid, 64) != 0)
		return(host_fail("d72"));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 128, priv, pub) != TRUE)
		return(host_fail("seed 128"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, dwide, 64) != 0)
		return(host_fail("d128"));
	memcpy(priv2, priv, sizeof(priv));
	memset(seed, 0, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 64, priv, pub) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("zero seed"));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(N, 64, priv, pub) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("seed n"));
#else
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 64) != 0)
		return(host_fail("export"));
	memset(raw, 0, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(raw, priv) != FALSE)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_brainpoolp512r1_public(kat_priv, pub) != TRUE || memcmp(pub, kat_pub, 128) != 0)
		return(host_fail("public"));
	if(mp_crypto_ecdsa_brainpoolp512r1_sign(kat_priv, "sample", 6, sig) != 128 || memcmp(sig, kat_sig, 128) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, sig, 128) != YES)
		return(host_fail("verify"));
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, kat_nsig, 128) != YES)
		return(host_fail("n-s"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_brainpoolp512r1_verify(pub, "sample", 6, sig, 128) == YES)
		return(host_fail("bad sig"));
	memcpy(priv2, kat_priv, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_sign_to(priv2, priv2, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(memcmp(priv2, kat_priv, 64) != 0)
		return(host_fail("overlap wrote"));
	if(mp_crypto_ecdsa_brainpoolp512r1_sign_to(kat_priv, priv2, "sample", 6, sig) != 128 || memcmp(sig, kat_sig, 128) != 0)
		return(host_fail("sign_to"));
	if(memcmp(kat_priv, priv, 64) != 0)
		return(host_fail("sign_to wrote priv"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 64) != 0)
		return(host_fail("sign_to key"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 63, priv, pub) != FALSE)
		return(host_fail("short seed"));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 64, priv, pub) != TRUE)
		return(host_fail("seed 64"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, seed, 64) != 0)
		return(host_fail("d64"));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 72, priv, pub) != TRUE)
		return(host_fail("seed 72"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, dmid, 64) != 0)
		return(host_fail("d72"));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 128, priv, pub) != TRUE)
		return(host_fail("seed 128"));
	if(mp_crypto_ecdsa_brainpoolp512r1_priv_export(priv, raw) != TRUE || memcmp(raw, dwide, 64) != 0)
		return(host_fail("d128"));
	memset(seed, 0, 64);
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(seed, 64, priv, pub) != FALSE)
		return(host_fail("zero seed"));
	if(mp_crypto_ecdsa_brainpoolp512r1_keypair(N, 64, priv, pub) != FALSE)
		return(host_fail("seed n"));
#endif
	host_report("ecdsa brainpoolp512r1");
	return(0);
}
