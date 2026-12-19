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

/* Host vectors for ECDSA brainpoolP384r1. Not linked into the firmware.
 * Domain parameters are RFC 5639. The signature is Botan
 * src/tests/data/pubkey/ecdsa_rfc6979.vec, Group = brainpool384r1,
 * X as the private key, Msg = "sample", Hash = SHA-384.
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
#define SUPPORT_COMMON_CRYPTO_HASH_SHA384
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_BRAINPOOLP384R1_VERIFY_SIGNED
#define MP_CRYPTO_SELFTEST_ECDSA_BRAINPOOLP384R1
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_brainpoolp384r1.h>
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
#include "../../../../hash/sha384/sha384.c"
#include "../../../../hash/index.c"
#include "../../../../mac/hmac/hmac.c"
#include "../../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../../bn/bn.c"
#undef _wide
#include "../../../../ecc/weierstrass/weierstrass.c"
#include "../ecdsa_brainpoolp384r1.c"
#include "../../../index.c"
#include "../../../../selftest/sign/ecdsa_brainpoolp384r1.c"

static const uint8_t kat_priv[48] = {
	0x6b, 0x9d, 0x3d, 0xad, 0x2e, 0x1b, 0x8c, 0x1c, 0x05, 0xb1, 0x98, 0x75, 0xb6, 0x65, 0x9f, 0x4d,
	0xe2, 0x3c, 0x3b, 0x66, 0x7b, 0xf2, 0x97, 0xba, 0x9a, 0xa4, 0x77, 0x40, 0x78, 0x71, 0x37, 0xd8,
	0x96, 0xd5, 0x72, 0x4e, 0x4c, 0x70, 0xa8, 0x25, 0xf8, 0x72, 0xc9, 0xea, 0x60, 0xd2, 0xed, 0xf5
};
static const uint8_t kat_pub[96] = {
	0x1b, 0xaa, 0xec, 0x5f, 0x74, 0x84, 0x6e, 0x06, 0x5d, 0xd9, 0xfa, 0x99, 0x78, 0x46, 0x2f, 0x28,
	0x9c, 0x79, 0xae, 0x9d, 0x86, 0xfe, 0x0d, 0x9a, 0xda, 0xed, 0x44, 0x7e, 0x1e, 0x6d, 0xc9, 0xf5,
	0xb7, 0x16, 0x22, 0xa2, 0xac, 0x83, 0x60, 0x7b, 0xeb, 0xde, 0x86, 0xda, 0xb0, 0x7e, 0x39, 0x03,
	0x25, 0x0d, 0x27, 0x8b, 0x9c, 0xc8, 0x15, 0x15, 0x3c, 0x28, 0xad, 0x6c, 0x15, 0x5e, 0xca, 0x5d,
	0xb4, 0x2d, 0x61, 0x20, 0x33, 0x96, 0xa2, 0x85, 0x2f, 0x9f, 0xc6, 0x06, 0x2e, 0xe7, 0xac, 0x21,
	0x2b, 0x65, 0xa2, 0xc9, 0xaf, 0x6b, 0x19, 0x25, 0x5f, 0x80, 0xe2, 0xa0, 0xb3, 0x19, 0xd9, 0x03
};
static const uint8_t kat_sig[96] = {
	0x30, 0x71, 0x46, 0x65, 0x5f, 0x40, 0x7e, 0x66, 0x05, 0x7d, 0xfa, 0x6c, 0x89, 0xc4, 0x23, 0xe2,
	0x0f, 0x04, 0xcb, 0xbc, 0xe9, 0xf5, 0x3b, 0xb6, 0xd6, 0x40, 0x9e, 0xfb, 0x66, 0x92, 0x76, 0x61,
	0x64, 0xae, 0x06, 0x0c, 0x07, 0x13, 0x33, 0xa3, 0xa4, 0x3b, 0xc1, 0xa2, 0x97, 0x53, 0x24, 0xea,
	0x6f, 0xb4, 0x3a, 0x1c, 0xb6, 0x65, 0x05, 0xd5, 0xe8, 0x82, 0xcc, 0x20, 0x49, 0xe3, 0xf8, 0x34,
	0x08, 0xdc, 0xe5, 0x37, 0x3c, 0xb8, 0x0c, 0x8d, 0x1d, 0xaa, 0x68, 0x61, 0x53, 0x91, 0x9c, 0x86,
	0x2a, 0xe1, 0xbf, 0x19, 0xc4, 0x64, 0xc1, 0xf9, 0x49, 0xb6, 0x78, 0x37, 0x08, 0xa1, 0x1b, 0xe3
};
static const uint8_t kat_nsig[96] = {
	0x30, 0x71, 0x46, 0x65, 0x5f, 0x40, 0x7e, 0x66, 0x05, 0x7d, 0xfa, 0x6c, 0x89, 0xc4, 0x23, 0xe2,
	0x0f, 0x04, 0xcb, 0xbc, 0xe9, 0xf5, 0x3b, 0xb6, 0xd6, 0x40, 0x9e, 0xfb, 0x66, 0x92, 0x76, 0x61,
	0x64, 0xae, 0x06, 0x0c, 0x07, 0x13, 0x33, 0xa3, 0xa4, 0x3b, 0xc1, 0xa2, 0x97, 0x53, 0x24, 0xea,
	0x1d, 0x04, 0xe4, 0x65, 0xec, 0xd3, 0x67, 0x52, 0x26, 0xda, 0xa3, 0x5e, 0x07, 0x02, 0x49, 0xab,
	0x0c, 0x52, 0x8b, 0xd2, 0xb0, 0x9c, 0x4a, 0x26, 0x01, 0x6c, 0x06, 0x0b, 0x58, 0x72, 0x89, 0x21,
	0xa4, 0x58, 0xf7, 0x95, 0xa7, 0x1b, 0x01, 0x16, 0xf1, 0xd1, 0xb9, 0xcb, 0xe0, 0x63, 0x49, 0x82
};
/* 64 bytes of 0x11, reduced mod n. */
static const uint8_t dmid[48] = {
	0x37, 0x07, 0xa8, 0x98, 0x81, 0x28, 0x33, 0xe7, 0x72, 0xca, 0x9b, 0x88, 0x32, 0x9c, 0xa0, 0x39,
	0xee, 0xe7, 0x09, 0x02, 0x3a, 0x59, 0x6c, 0x47, 0x60, 0xa2, 0x1b, 0xbe, 0xac, 0xde, 0x1c, 0x5b,
	0x59, 0x40, 0xa2, 0x14, 0x02, 0x09, 0x92, 0x9c, 0x0d, 0x84, 0x72, 0x28, 0x7b, 0x6a, 0x16, 0xf1
};
/* 96 bytes of 0x11, reduced mod n. */
static const uint8_t dwide[48] = {
	0x2f, 0xc4, 0xad, 0xa4, 0xc5, 0x6d, 0x61, 0xb3, 0xec, 0x8e, 0xa3, 0xf3, 0x43, 0xd6, 0xc7, 0x03,
	0xa6, 0x7b, 0x2d, 0x77, 0x43, 0x90, 0xdd, 0x7f, 0xeb, 0x11, 0x3e, 0x4a, 0x54, 0x8a, 0x13, 0x85,
	0x6a, 0xe2, 0xec, 0xc5, 0x26, 0xfa, 0x48, 0x2e, 0xec, 0x21, 0x96, 0x3f, 0x07, 0x2b, 0x8a, 0x1a
};
/* Field prime: this x is not a field element. */
static const uint8_t P[48] = {
	0x8c, 0xb9, 0x1e, 0x82, 0xa3, 0x38, 0x6d, 0x28, 0x0f, 0x5d, 0x6f, 0x7e, 0x50, 0xe6, 0x41, 0xdf,
	0x15, 0x2f, 0x71, 0x09, 0xed, 0x54, 0x56, 0xb4, 0x12, 0xb1, 0xda, 0x19, 0x7f, 0xb7, 0x11, 0x23,
	0xac, 0xd3, 0xa7, 0x29, 0x90, 0x1d, 0x1a, 0x71, 0x87, 0x47, 0x00, 0x13, 0x31, 0x07, 0xec, 0x53
};
static const uint8_t N[48] = {
	0x8c, 0xb9, 0x1e, 0x82, 0xa3, 0x38, 0x6d, 0x28, 0x0f, 0x5d, 0x6f, 0x7e, 0x50, 0xe6, 0x41, 0xdf,
	0x15, 0x2f, 0x71, 0x09, 0xed, 0x54, 0x56, 0xb3, 0x1f, 0x16, 0x6e, 0x6c, 0xac, 0x04, 0x25, 0xa7,
	0xcf, 0x3a, 0xb6, 0xaf, 0x6b, 0x7f, 0xc3, 0x10, 0x3b, 0x88, 0x32, 0x02, 0xe9, 0x04, 0x65, 0x65
};

static void be_one(uint8_t out[48]) {
	memset(out, 0, 48);
	out[47] = 1;
}

static int generic_api(void) {
	const mp_crypto_sign_algo_t *a = mp_crypto_sign_find("ECDSA_BRAINPOOLP384R1");
	uint8_t priv[MP_CRYPTO_SIGN_PRIV_MAX], pub[MP_CRYPTO_SIGN_PUB_MAX];
	uint8_t sig[MP_CRYPTO_SIGN_SIG_MAX], invalid[MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV] = { 0 };
	uint8_t guard[MP_CRYPTO_SIGN_PRIV_MAX + MP_CRYPTO_SIGN_PUB_MAX + MP_CRYPTO_SIGN_SIG_MAX];

	_Static_assert(MP_CRYPTO_SIGN_PUB_MAX >= MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PUB, "brainpoolP384r1 public buffer");
	_Static_assert(MP_CRYPTO_SIGN_SIG_MAX >= MP_CRYPTO_ECDSA_BRAINPOOLP384R1_SIG, "brainpoolP384r1 signature buffer");
	if(!a || a->pubSize != sizeof(kat_pub) || a->sigSize != sizeof(kat_sig) ||
		a->sign_fuse || mp_crypto_sign_verify(a->name, kat_pub, "sample", 6, kat_sig, sizeof(kat_sig)) != YES)
		return(host_fail("brainpoolP384r1 generic metadata or verification"));
	if(mp_crypto_selftest_ecdsa_brainpoolp384r1() != YES)
		return(host_fail("brainpoolP384r1 firmware self-test"));
	memset(guard, 0xa5, sizeof(guard));
	memcpy(sig, guard, sizeof(sig));
	memcpy(priv, guard, sizeof(priv));
	if(mp_crypto_sign_to(a->name, invalid, priv, "sample", 6, sig) != 0 ||
		memcmp(sig, guard, sizeof(sig)) != 0 || memcmp(priv, guard, sizeof(priv)) != 0)
		return(host_fail("brainpoolP384r1 generic refused key modified output"));
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_sign_keypair(a->name, kat_priv, sizeof(kat_priv), priv, pub) != TRUE ||
		memcmp(pub, kat_pub, sizeof(kat_pub)) != 0 ||
		mp_crypto_sign(a->name, priv, "sample", 6, sig) != sizeof(kat_sig) ||
		memcmp(sig, kat_sig, sizeof(kat_sig)) != 0)
		return(host_fail("brainpoolP384r1 protected dispatcher"));
	test_mask_entropy_fail = 1;
	memcpy(sig, guard, sizeof(sig));
	if(mp_crypto_sign(a->name, priv, "sample", 6, sig) != 0 || memcmp(sig, guard, sizeof(sig)) != 0)
		return(host_fail("brainpoolP384r1 protected entropy"));
	test_mask_entropy_fail = 0;
#else
	if(mp_crypto_sign_keypair(a->name, kat_priv, sizeof(kat_priv), priv, pub) != TRUE ||
		memcmp(pub, kat_pub, sizeof(kat_pub)) != 0 ||
		mp_crypto_sign(a->name, priv, "sample", 6, sig) != sizeof(kat_sig) ||
		memcmp(sig, kat_sig, sizeof(kat_sig)) != 0)
		return(host_fail("brainpoolP384r1 generic keypair or sign"));
#endif
	return(0);
}

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV], pub[96], sig[96], raw[48], one[48];
	uint8_t priv2[MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV];
	uint8_t seed[96];
	uint8_t aliased[MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PRIV + MP_CRYPTO_ECDSA_BRAINPOOLP384R1_PUB];
	unsigned int i;

	memset(seed, 0x11, sizeof(seed));
	memset(aliased, 0xa5, sizeof(aliased));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, sizeof(seed), aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_brainpoolp384r1_public(aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_brainpoolp384r1_priv_export(aliased, aliased + 1) != FALSE)
		return(host_fail("overlapping key outputs"));
	for(i = 0; i < sizeof(aliased); i++)
		if(aliased[i] != 0xa5)
			return(host_fail("overlapping key outputs wrote"));

	if(generic_api())
		return(1);

	memset(sig, 0, 96);
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(kat_pub, "sample", 6, sig, 96) == YES)
		return(host_fail("r = 0"));
	be_one(one);
	memcpy(sig, one, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(kat_pub, "sample", 6, sig, 96) == YES)
		return(host_fail("s = 0"));
	memcpy(sig, N, 48);
	memcpy(sig + 48, one, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(kat_pub, "sample", 6, sig, 96) == YES)
		return(host_fail("r = n"));
	memcpy(sig, one, 48);
	memcpy(sig + 48, N, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(kat_pub, "sample", 6, sig, 96) == YES)
		return(host_fail("s = n"));
	memcpy(pub, P, 48);
	memcpy(pub + 48, one, 48);
	memcpy(sig, one, 48);
	memcpy(sig + 48, one, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, sig, 96) == YES)
		return(host_fail("x = p"));
	memcpy(pub, N, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, sig, 96) == YES)
		return(host_fail("off curve"));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "m", 1, sig, 95) == YES)
		return(host_fail("short sig"));
#ifdef MP_CRYPTO_SCA
	memset(priv, 0xa5, sizeof(priv));
	memset(pub, 0xa5, sizeof(pub));
	memset(sig, 0xa5, sizeof(sig));
	memset(seed, 0x11, 48);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 48, priv, pub) != FALSE)
		return(host_fail("entropy keypair"));
	if(priv[0] != 0xa5 || pub[0] != 0xa5)
		return(host_fail("entropy keypair wrote"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(kat_priv, priv) != FALSE)
		return(host_fail("entropy import"));
	if(priv[0] != 0xa5)
		return(host_fail("entropy import wrote"));
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("entropy sign"));
	if(sig[0] != 0xa5)
		return(host_fail("entropy sign wrote"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("export"));
	if(mp_crypto_ecdsa_brainpoolp384r1_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 96) != 0)
		return(host_fail("public"));
	memcpy(priv2, priv, sizeof(priv));
	memset(raw, 0, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(raw, priv) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import again"));
	memcpy(priv2, priv, sizeof(priv));
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(priv, "sample", 6, sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, sig, 96) != YES)
		return(host_fail("verify"));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, kat_nsig, 96) != YES)
		return(host_fail("n-s"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, sig, 96) == YES)
		return(host_fail("bad sig"));
	if(mp_crypto_ecdsa_brainpoolp384r1_sign_to(priv, priv, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(mp_crypto_ecdsa_brainpoolp384r1_sign_to(priv2, priv, "sample", 6, sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(host_fail("sign_to"));
	if(memcmp(priv2, priv, sizeof(priv)) == 0)
		return(host_fail("sign_to same slot"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("sign_to key"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("sign_to left source"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 47, priv, pub) != FALSE)
		return(host_fail("short seed"));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 48, priv, pub) != TRUE)
		return(host_fail("seed 48"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, seed, 48) != 0)
		return(host_fail("d48"));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 64, priv, pub) != TRUE)
		return(host_fail("seed 64"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, dmid, 48) != 0)
		return(host_fail("d64"));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 96, priv, pub) != TRUE)
		return(host_fail("seed 96"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, dwide, 48) != 0)
		return(host_fail("d96"));
	memcpy(priv2, priv, sizeof(priv));
	memset(seed, 0, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 48, priv, pub) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("zero seed"));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(N, 48, priv, pub) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("seed n"));
#else
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("export"));
	memset(raw, 0, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(raw, priv) != FALSE)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_brainpoolp384r1_public(kat_priv, pub) != TRUE || memcmp(pub, kat_pub, 96) != 0)
		return(host_fail("public"));
	if(mp_crypto_ecdsa_brainpoolp384r1_sign(kat_priv, "sample", 6, sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, sig, 96) != YES)
		return(host_fail("verify"));
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, kat_nsig, 96) != YES)
		return(host_fail("n-s"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_brainpoolp384r1_verify(pub, "sample", 6, sig, 96) == YES)
		return(host_fail("bad sig"));
	memcpy(priv2, kat_priv, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_sign_to(priv2, priv2, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(memcmp(priv2, kat_priv, 48) != 0)
		return(host_fail("overlap wrote"));
	if(mp_crypto_ecdsa_brainpoolp384r1_sign_to(kat_priv, priv2, "sample", 6, sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(host_fail("sign_to"));
	if(memcmp(kat_priv, priv, 48) != 0)
		return(host_fail("sign_to wrote priv"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("sign_to key"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 47, priv, pub) != FALSE)
		return(host_fail("short seed"));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 48, priv, pub) != TRUE)
		return(host_fail("seed 48"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, seed, 48) != 0)
		return(host_fail("d48"));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 64, priv, pub) != TRUE)
		return(host_fail("seed 64"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, dmid, 48) != 0)
		return(host_fail("d64"));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 96, priv, pub) != TRUE)
		return(host_fail("seed 96"));
	if(mp_crypto_ecdsa_brainpoolp384r1_priv_export(priv, raw) != TRUE || memcmp(raw, dwide, 48) != 0)
		return(host_fail("d96"));
	memset(seed, 0, 48);
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(seed, 48, priv, pub) != FALSE)
		return(host_fail("zero seed"));
	if(mp_crypto_ecdsa_brainpoolp384r1_keypair(N, 48, priv, pub) != FALSE)
		return(host_fail("seed n"));
#endif
	host_report("ecdsa brainpoolp384r1");
	return(0);
}
