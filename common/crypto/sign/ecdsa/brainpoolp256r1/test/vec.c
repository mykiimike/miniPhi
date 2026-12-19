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

/* Host vectors for ECDSA brainpoolP256r1. Not linked into the firmware.
 * Domain parameters are RFC 5639. The signature is Botan
 * src/tests/data/pubkey/ecdsa_rfc6979.vec, Group = brainpool256r1,
 * X as the private key, Msg = "sample", Hash = SHA-256.
 * RFC 6979 itself has no Brainpool examples. The public key, the curve
 * equation and an independent verification were checked before this
 * file was written. With MP_CRYPTO_SCA the same deterministic signature
 * is produced from shares. Both s and n-s verify. */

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
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SIGN
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_BRAINPOOLP256R1_VERIFY_SIGNED
#define MP_CRYPTO_SELFTEST_ECDSA_BRAINPOOLP256R1
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_brainpoolp256r1.h>
#include <crypto/selftest.h>
#include <crypto/sign.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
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
#include "../../../index.c"
#include "../../../../selftest/sign/ecdsa_brainpoolp256r1.c"

static const uint8_t kat_priv[32] = {
	0x1f, 0xb4, 0x51, 0xfc, 0xa3, 0xcb, 0xcb, 0x5a, 0x2c, 0xf6, 0x16, 0xc6, 0xca, 0x2e, 0x49, 0x21,
	0xc2, 0x17, 0x49, 0x37, 0x81, 0x86, 0xf4, 0x1a, 0xeb, 0x6c, 0x53, 0xa8, 0x7a, 0xc7, 0x10, 0x7a
};
static const uint8_t kat_pub[64] = {
	0x0d, 0xbc, 0xf5, 0xa5, 0xa3, 0xb5, 0x7a, 0x43, 0x4a, 0x94, 0xb1, 0x4e, 0xab, 0x30, 0x16, 0x4d,
	0x20, 0x02, 0x32, 0xdb, 0xe7, 0x1d, 0x68, 0x84, 0x1a, 0x6b, 0x36, 0x59, 0x6d, 0x0c, 0x48, 0x0d,
	0x22, 0x66, 0x32, 0xb9, 0xa4, 0xce, 0x64, 0x3c, 0xca, 0xfb, 0x07, 0xb7, 0x89, 0x0f, 0x49, 0xc5,
	0xd3, 0xcc, 0x6b, 0x53, 0xa8, 0xa5, 0x11, 0x68, 0x2b, 0xc3, 0xc6, 0xb6, 0xa4, 0x16, 0x1a, 0xfb
};
static const uint8_t kat_sig[64] = {
	0x8a, 0x0d, 0xd0, 0x8a, 0x98, 0x5f, 0xf3, 0x65, 0x4c, 0x57, 0x40, 0x6b, 0x4d, 0x70, 0x3d, 0xb6,
	0x23, 0x0d, 0xcc, 0x51, 0xb4, 0x9f, 0x9e, 0x33, 0xc4, 0x2b, 0xb3, 0xbf, 0x9c, 0xb9, 0x4d, 0x40,
	0x88, 0x08, 0x1f, 0x34, 0x84, 0xd1, 0x3c, 0xe4, 0x9d, 0xc4, 0x58, 0x77, 0x22, 0x09, 0x50, 0x3f,
	0x28, 0xbc, 0x74, 0xdc, 0xef, 0xd4, 0x46, 0x76, 0x51, 0x91, 0x3e, 0xd8, 0xb4, 0xfb, 0x15, 0x7b
};
static const uint8_t kat_nsig[64] = {
	0x8a, 0x0d, 0xd0, 0x8a, 0x98, 0x5f, 0xf3, 0x65, 0x4c, 0x57, 0x40, 0x6b, 0x4d, 0x70, 0x3d, 0xb6,
	0x23, 0x0d, 0xcc, 0x51, 0xb4, 0x9f, 0x9e, 0x33, 0xc4, 0x2b, 0xb3, 0xbf, 0x9c, 0xb9, 0x4d, 0x40,
	0x21, 0xf3, 0x38, 0xa7, 0x1d, 0x1d, 0x6c, 0xd7, 0xa0, 0xa1, 0xb2, 0x19, 0x7b, 0x7a, 0x3d, 0x32,
	0x63, 0x7d, 0x05, 0xc6, 0xc5, 0x8d, 0x60, 0x81, 0x3e, 0x8c, 0xcf, 0xa9, 0xe2, 0x4d, 0x41, 0x2c
};
/* 40 bytes of 0x11, reduced mod n. */
static const uint8_t dmid[32] = {
	0x84, 0xf3, 0x7a, 0x80, 0x07, 0x57, 0xcd, 0x6b, 0x4e, 0xc4, 0x58, 0x10, 0x05, 0x0a, 0x4f, 0x42,
	0x8f, 0xb5, 0x6b, 0xa4, 0x1d, 0x44, 0x14, 0xc2, 0x54, 0xfc, 0x2a, 0x3a, 0x93, 0x14, 0x50, 0x66
};
/* 64 bytes of 0x11, reduced mod n. */
static const uint8_t dwide[32] = {
	0x50, 0x11, 0x6c, 0x50, 0xbe, 0xfa, 0x45, 0x09, 0x16, 0x6b, 0x4b, 0xb9, 0x50, 0xbd, 0x7b, 0x62,
	0xeb, 0x43, 0x29, 0xb9, 0xde, 0x53, 0x3b, 0x06, 0xc9, 0xc7, 0x26, 0x4b, 0xc1, 0x78, 0x5b, 0x6a
};
/* Field prime: this x is not a field element. */
static const uint8_t P[32] = {
	0xa9, 0xfb, 0x57, 0xdb, 0xa1, 0xee, 0xa9, 0xbc, 0x3e, 0x66, 0x0a, 0x90, 0x9d, 0x83, 0x8d, 0x72,
	0x6e, 0x3b, 0xf6, 0x23, 0xd5, 0x26, 0x20, 0x28, 0x20, 0x13, 0x48, 0x1d, 0x1f, 0x6e, 0x53, 0x77
};
static const uint8_t N[32] = {
	0xa9, 0xfb, 0x57, 0xdb, 0xa1, 0xee, 0xa9, 0xbc, 0x3e, 0x66, 0x0a, 0x90, 0x9d, 0x83, 0x8d, 0x71,
	0x8c, 0x39, 0x7a, 0xa3, 0xb5, 0x61, 0xa6, 0xf7, 0x90, 0x1e, 0x0e, 0x82, 0x97, 0x48, 0x56, 0xa7
};

static void be_one(uint8_t out[32]) {
	memset(out, 0, 32);
	out[31] = 1;
}

static int generic_api(void) {
	const mp_crypto_sign_algo_t *a = mp_crypto_sign_find("ECDSA_BRAINPOOLP256R1");
	uint8_t priv[MP_CRYPTO_SIGN_PRIV_MAX], pub[MP_CRYPTO_SIGN_PUB_MAX];
	uint8_t sig[MP_CRYPTO_SIGN_SIG_MAX], invalid[MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV] = { 0 };
	uint8_t guard[MP_CRYPTO_SIGN_PRIV_MAX + MP_CRYPTO_SIGN_PUB_MAX + MP_CRYPTO_SIGN_SIG_MAX];

	_Static_assert(MP_CRYPTO_SIGN_PUB_MAX >= MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PUB, "brainpoolP256r1 public buffer");
	_Static_assert(MP_CRYPTO_SIGN_SIG_MAX >= MP_CRYPTO_ECDSA_BRAINPOOLP256R1_SIG, "brainpoolP256r1 signature buffer");
	if(!a || a->pubSize != sizeof(kat_pub) || a->sigSize != sizeof(kat_sig) ||
		a->sign_fuse || mp_crypto_sign_verify(a->name, kat_pub, "sample", 6, kat_sig, sizeof(kat_sig)) != YES)
		return(host_fail("brainpoolP256r1 generic metadata or verification"));
	if(mp_crypto_selftest_ecdsa_brainpoolp256r1() != YES)
		return(host_fail("brainpoolP256r1 firmware self-test"));
	memset(guard, 0xa5, sizeof(guard));
	memcpy(sig, guard, sizeof(sig));
	memcpy(priv, guard, sizeof(priv));
	if(mp_crypto_sign_to(a->name, invalid, priv, "sample", 6, sig) != 0 ||
		memcmp(sig, guard, sizeof(sig)) != 0 || memcmp(priv, guard, sizeof(priv)) != 0)
		return(host_fail("brainpoolP256r1 generic refused key modified output"));
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_sign_keypair(a->name, kat_priv, sizeof(kat_priv), priv, pub) != TRUE ||
		memcmp(pub, kat_pub, sizeof(kat_pub)) != 0 ||
		mp_crypto_sign(a->name, priv, "sample", 6, sig) != sizeof(kat_sig) ||
		memcmp(sig, kat_sig, sizeof(kat_sig)) != 0)
		return(host_fail("brainpoolP256r1 protected dispatcher"));
	test_mask_entropy_fail = 1;
	memcpy(sig, guard, sizeof(sig));
	if(mp_crypto_sign(a->name, priv, "sample", 6, sig) != 0 || memcmp(sig, guard, sizeof(sig)) != 0)
		return(host_fail("brainpoolP256r1 protected entropy"));
	test_mask_entropy_fail = 0;
#else
	if(mp_crypto_sign_keypair(a->name, kat_priv, sizeof(kat_priv), priv, pub) != TRUE ||
		memcmp(pub, kat_pub, sizeof(kat_pub)) != 0 ||
		mp_crypto_sign(a->name, priv, "sample", 6, sig) != sizeof(kat_sig) ||
		memcmp(sig, kat_sig, sizeof(kat_sig)) != 0)
		return(host_fail("brainpoolP256r1 generic keypair or sign"));
#endif
	return(0);
}

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV], pub[64], sig[64], raw[32], one[32];
	uint8_t priv2[MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV];
	uint8_t seed[64];
	uint8_t aliased[MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PRIV + MP_CRYPTO_ECDSA_BRAINPOOLP256R1_PUB];
	unsigned int i;

	memset(seed, 0x11, sizeof(seed));
	memset(aliased, 0xa5, sizeof(aliased));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, sizeof(seed), aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_brainpoolp256r1_public(aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_brainpoolp256r1_priv_export(aliased, aliased + 1) != FALSE)
		return(host_fail("overlapping key outputs"));
	for(i = 0; i < sizeof(aliased); i++)
		if(aliased[i] != 0xa5)
			return(host_fail("overlapping key outputs wrote"));

	if(generic_api())
		return(1);

	memset(sig, 0, 64);
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(kat_pub, "sample", 6, sig, 64) == YES)
		return(host_fail("r = 0"));
	be_one(one);
	memcpy(sig, one, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(kat_pub, "sample", 6, sig, 64) == YES)
		return(host_fail("s = 0"));
	memcpy(sig, N, 32);
	memcpy(sig + 32, one, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(kat_pub, "sample", 6, sig, 64) == YES)
		return(host_fail("r = n"));
	memcpy(sig, one, 32);
	memcpy(sig + 32, N, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(kat_pub, "sample", 6, sig, 64) == YES)
		return(host_fail("s = n"));
	memcpy(pub, P, 32);
	memcpy(pub + 32, one, 32);
	memcpy(sig, one, 32);
	memcpy(sig + 32, one, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, sig, 64) == YES)
		return(host_fail("x = p"));
	memcpy(pub, N, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, sig, 64) == YES)
		return(host_fail("off curve"));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "m", 1, sig, 63) == YES)
		return(host_fail("short sig"));
#ifdef MP_CRYPTO_SCA
	memset(priv, 0xa5, sizeof(priv));
	memset(pub, 0xa5, sizeof(pub));
	memset(sig, 0xa5, sizeof(sig));
	memset(seed, 0x11, 32);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 32, priv, pub) != FALSE)
		return(host_fail("entropy keypair"));
	if(priv[0] != 0xa5 || pub[0] != 0xa5)
		return(host_fail("entropy keypair wrote"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(kat_priv, priv) != FALSE)
		return(host_fail("entropy import"));
	if(priv[0] != 0xa5)
		return(host_fail("entropy import wrote"));
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("entropy sign"));
	if(sig[0] != 0xa5)
		return(host_fail("entropy sign wrote"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(host_fail("export"));
	if(mp_crypto_ecdsa_brainpoolp256r1_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 64) != 0)
		return(host_fail("public"));
	memcpy(priv2, priv, sizeof(priv));
	memset(raw, 0, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(raw, priv) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import again"));
	memcpy(priv2, priv, sizeof(priv));
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(priv, "sample", 6, sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, sig, 64) != YES)
		return(host_fail("verify"));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, kat_nsig, 64) != YES)
		return(host_fail("n-s"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, sig, 64) == YES)
		return(host_fail("bad sig"));
	if(mp_crypto_ecdsa_brainpoolp256r1_sign_to(priv, priv, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(mp_crypto_ecdsa_brainpoolp256r1_sign_to(priv2, priv, "sample", 6, sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
		return(host_fail("sign_to"));
	if(memcmp(priv2, priv, sizeof(priv)) == 0)
		return(host_fail("sign_to same slot"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(host_fail("sign_to key"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(host_fail("sign_to left source"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 31, priv, pub) != FALSE)
		return(host_fail("short seed"));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 32, priv, pub) != TRUE)
		return(host_fail("seed 32"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, seed, 32) != 0)
		return(host_fail("d32"));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 40, priv, pub) != TRUE)
		return(host_fail("seed 40"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, dmid, 32) != 0)
		return(host_fail("d40"));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 64, priv, pub) != TRUE)
		return(host_fail("seed 64"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, dwide, 32) != 0)
		return(host_fail("d64"));
	memcpy(priv2, priv, sizeof(priv));
	memset(seed, 0, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 32, priv, pub) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("zero seed"));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(N, 32, priv, pub) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("seed n"));
#else
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(host_fail("export"));
	memset(raw, 0, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(raw, priv) != FALSE)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_brainpoolp256r1_public(kat_priv, pub) != TRUE || memcmp(pub, kat_pub, 64) != 0)
		return(host_fail("public"));
	if(mp_crypto_ecdsa_brainpoolp256r1_sign(kat_priv, "sample", 6, sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, sig, 64) != YES)
		return(host_fail("verify"));
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, kat_nsig, 64) != YES)
		return(host_fail("n-s"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_brainpoolp256r1_verify(pub, "sample", 6, sig, 64) == YES)
		return(host_fail("bad sig"));
	memcpy(priv2, kat_priv, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_sign_to(priv2, priv2, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(memcmp(priv2, kat_priv, 32) != 0)
		return(host_fail("overlap wrote"));
	if(mp_crypto_ecdsa_brainpoolp256r1_sign_to(kat_priv, priv2, "sample", 6, sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
		return(host_fail("sign_to"));
	if(memcmp(kat_priv, priv, 32) != 0)
		return(host_fail("sign_to wrote priv"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(host_fail("sign_to key"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 31, priv, pub) != FALSE)
		return(host_fail("short seed"));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 32, priv, pub) != TRUE)
		return(host_fail("seed 32"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, seed, 32) != 0)
		return(host_fail("d32"));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 40, priv, pub) != TRUE)
		return(host_fail("seed 40"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, dmid, 32) != 0)
		return(host_fail("d40"));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 64, priv, pub) != TRUE)
		return(host_fail("seed 64"));
	if(mp_crypto_ecdsa_brainpoolp256r1_priv_export(priv, raw) != TRUE || memcmp(raw, dwide, 32) != 0)
		return(host_fail("d64"));
	memset(seed, 0, 32);
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(seed, 32, priv, pub) != FALSE)
		return(host_fail("zero seed"));
	if(mp_crypto_ecdsa_brainpoolp256r1_keypair(N, 32, priv, pub) != FALSE)
		return(host_fail("seed n"));
#endif
	host_report("ecdsa brainpoolp256r1");
	return(0);
}
