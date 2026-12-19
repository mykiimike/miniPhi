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

/* Host vectors for ECDSA P-384. Not linked into the firmware.
 * The signature is RFC 6979, HMAC-SHA-384, message "sample". With
 * MP_CRYPTO_SCA the same deterministic signature is produced from shares. */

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
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P384
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_ECDSA_P384_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_P384_VERIFY_SIGNED
#define MP_CRYPTO_SELFTEST_ECDSA_P384
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/sha384.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_p384.h>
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
#include "../ecdsa_p384.c"
#include "../../../index.c"
#include "../../../../selftest/sign/ecdsa_p384.c"

static const uint8_t kat_priv[48] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
};
static const uint8_t kat_pub[96] = {
	0x3e, 0x80, 0xbb, 0x19, 0xd6, 0x50, 0x07, 0x88, 0xaa, 0xad, 0xfa, 0xb3, 0x97, 0x0a, 0xa5, 0xc3,
	0x9e, 0x75, 0xd7, 0x9b, 0xf8, 0xdc, 0x81, 0xe8, 0x23, 0xd4, 0x90, 0x83, 0x01, 0xa6, 0xff, 0xb0,
	0xee, 0x8f, 0xc6, 0xe4, 0xc7, 0x6c, 0xf0, 0x3d, 0x46, 0xa7, 0xa3, 0x79, 0x76, 0x98, 0x15, 0xc9,
	0x0d, 0x23, 0xc1, 0xbc, 0xdb, 0xcf, 0x4d, 0xd3, 0x7f, 0x43, 0x4f, 0x05, 0xae, 0x9c, 0x52, 0x4c,
	0x7f, 0x72, 0x19, 0xc3, 0xde, 0xaa, 0x77, 0x8e, 0xef, 0xe3, 0xe8, 0xe6, 0x20, 0xda, 0x82, 0x3c,
	0x26, 0x70, 0xcb, 0x02, 0x33, 0x21, 0xce, 0x85, 0x13, 0x22, 0xbb, 0xd1, 0xc4, 0x49, 0x32, 0xaa,
};
static const uint8_t kat_sig[96] = {
	0x8a, 0x59, 0x8b, 0xc9, 0x0c, 0x74, 0x07, 0x2f, 0x50, 0x78, 0xda, 0xa2, 0xdb, 0xd3, 0xef, 0xb9,
	0xad, 0xd6, 0xe3, 0xe3, 0xe3, 0x76, 0x36, 0x0d, 0xde, 0x25, 0xd2, 0xe7, 0x8c, 0x64, 0xae, 0xc9,
	0xda, 0xe5, 0x82, 0x1d, 0x42, 0xbe, 0xe6, 0x45, 0x3c, 0xe7, 0x41, 0xb1, 0x07, 0x07, 0x60, 0x9b,
	0xc9, 0x88, 0xbf, 0x3d, 0xbd, 0x01, 0xad, 0x09, 0x07, 0x17, 0x75, 0x00, 0x70, 0xca, 0xca, 0xf8,
	0x13, 0x00, 0x21, 0x72, 0x82, 0x59, 0x20, 0x93, 0x1a, 0xbf, 0xf9, 0x37, 0x4e, 0xcf, 0x8d, 0x7d,
	0x2d, 0xd6, 0x4d, 0xbd, 0x99, 0x61, 0x76, 0xa4, 0x19, 0xc6, 0xbe, 0x67, 0x97, 0xeb, 0x6e, 0x19,
};
/* 64 bytes of 0x11, reduced mod n. */
static const uint8_t d64[48] = {
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x14, 0xd7, 0x3f, 0x19, 0x78, 0x40, 0x96, 0x8a,
	0xb5, 0xdc, 0x21, 0x38, 0x61, 0x8d, 0xd2, 0xb3, 0x86, 0x07, 0xf2, 0x67, 0xf1, 0x90, 0x22, 0x6d,
	0x9f, 0x79, 0x34, 0x1c, 0xf3, 0xc7, 0x82, 0xa1, 0xcb, 0x87, 0x34, 0xe4, 0xfc, 0x95, 0xad, 0x6e,
};
/* P-384 prime, so this x is not a field element. */
static const uint8_t P[48] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe,
	0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff,
};

static const uint8_t N[48] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xc7, 0x63, 0x4d, 0x81, 0xf4, 0x37, 0x2d, 0xdf,
	0x58, 0x1a, 0x0d, 0xb2, 0x48, 0xb0, 0xa7, 0x7a, 0xec, 0xec, 0x19, 0x6a, 0xcc, 0xc5, 0x29, 0x73,
};

static void be_one(uint8_t out[48]) {
	memset(out, 0, 48);
	out[47] = 1;
}

static int generic_api(void) {
	const mp_crypto_sign_algo_t *a = mp_crypto_sign_find("ecdsa p-384");
	uint8_t priv[MP_CRYPTO_SIGN_PRIV_MAX], pub[MP_CRYPTO_SIGN_PUB_MAX];
	uint8_t sig[MP_CRYPTO_SIGN_SIG_MAX], invalid[MP_CRYPTO_ECDSA_P384_PRIV] = { 0 };
	uint8_t guard[MP_CRYPTO_SIGN_PRIV_MAX + MP_CRYPTO_SIGN_PUB_MAX + MP_CRYPTO_SIGN_SIG_MAX];

	_Static_assert(MP_CRYPTO_SIGN_PUB_MAX >= MP_CRYPTO_ECDSA_P384_PUB, "P-384 public buffer");
	_Static_assert(MP_CRYPTO_SIGN_SIG_MAX >= MP_CRYPTO_ECDSA_P384_SIG, "P-384 signature buffer");
	if(!a || a->pubSize != sizeof(kat_pub) || a->sigSize != sizeof(kat_sig) ||
		a->sign_fuse || mp_crypto_sign_verify(a->name, kat_pub, "sample", 6, kat_sig, sizeof(kat_sig)) != YES)
		return(host_fail("p384 generic metadata or verification"));
	if(mp_crypto_selftest_ecdsa_p384() != YES)
		return(host_fail("p384 firmware self-test"));
	memset(guard, 0xa5, sizeof(guard));
	memcpy(sig, guard, sizeof(sig));
	memcpy(priv, guard, sizeof(priv));
	if(mp_crypto_sign_to(a->name, invalid, priv, "sample", 6, sig) != 0 ||
		memcmp(sig, guard, sizeof(sig)) != 0 || memcmp(priv, guard, sizeof(priv)) != 0)
		return(host_fail("p384 generic refused key modified output"));
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_sign_keypair(a->name, kat_priv, sizeof(kat_priv), priv, pub) != TRUE ||
		memcmp(pub, kat_pub, sizeof(kat_pub)) != 0 ||
		mp_crypto_sign(a->name, priv, "sample", 6, sig) != sizeof(kat_sig) ||
		memcmp(sig, kat_sig, sizeof(kat_sig)) != 0)
		return(host_fail("p384 protected dispatcher"));
	test_mask_entropy_fail = 1;
	memcpy(sig, guard, sizeof(sig));
	if(mp_crypto_sign(a->name, priv, "sample", 6, sig) != 0 || memcmp(sig, guard, sizeof(sig)) != 0)
		return(host_fail("p384 protected entropy"));
	test_mask_entropy_fail = 0;
#else
	if(mp_crypto_sign_keypair(a->name, kat_priv, sizeof(kat_priv), priv, pub) != TRUE ||
		memcmp(pub, kat_pub, sizeof(kat_pub)) != 0 ||
		mp_crypto_sign(a->name, priv, "sample", 6, sig) != sizeof(kat_sig) ||
		memcmp(sig, kat_sig, sizeof(kat_sig)) != 0)
		return(host_fail("p384 generic keypair or sign"));
#endif
	return(0);
}

/* 96 bytes of 0x11, reduced mod n. This length needs two wide conversions. */
static const uint8_t d96[48] = {
	0x45, 0x19, 0xed, 0xbb, 0xcf, 0xae, 0x84, 0x35, 0x6a, 0xa5, 0x5b, 0x6e, 0x8b, 0x35, 0xc2, 0xb4,
	0xa7, 0xbc, 0x9e, 0x79, 0x04, 0xfa, 0x57, 0x40, 0x52, 0xc9, 0x4c, 0xaf, 0x1e, 0xc5, 0xa8, 0x95,
	0xb1, 0x0b, 0x0c, 0x4f, 0xef, 0x0e, 0xc0, 0x22, 0x75, 0x64, 0x66, 0x74, 0x38, 0x51, 0xa5, 0x4c,
};

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_P384_PRIV], pub[96], sig[96], raw[48], one[48];
	uint8_t priv2[MP_CRYPTO_ECDSA_P384_PRIV];
	uint8_t seed[96];
	uint8_t aliased[MP_CRYPTO_ECDSA_P384_PRIV + MP_CRYPTO_ECDSA_P384_PUB];
	unsigned int i;

	memset(seed, 0x11, sizeof(seed));
	memset(aliased, 0xa5, sizeof(aliased));
	if(mp_crypto_ecdsa_p384_keypair(seed, sizeof(seed), aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_p384_public(aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_p384_priv_export(aliased, aliased + 1) != FALSE)
		return(host_fail("overlapping key outputs"));
	for(i = 0; i < sizeof(aliased); i++)
		if(aliased[i] != 0xa5)
			return(host_fail("overlapping key outputs wrote"));

	if(generic_api())
		return(1);

	memset(sig, 0, 96);
	if(mp_crypto_ecdsa_p384_verify(kat_pub, "sample", 6, sig, 96) == YES)
		return(host_fail("r = 0"));
	be_one(one);
	memcpy(sig, one, 48);
	if(mp_crypto_ecdsa_p384_verify(kat_pub, "sample", 6, sig, 96) == YES)
		return(host_fail("s = 0"));
	memcpy(sig, N, 48);
	memcpy(sig + 48, one, 48);
	if(mp_crypto_ecdsa_p384_verify(kat_pub, "sample", 6, sig, 96) == YES)
		return(host_fail("r = n"));
	memcpy(sig, one, 48);
	memcpy(sig + 48, N, 48);
	if(mp_crypto_ecdsa_p384_verify(kat_pub, "sample", 6, sig, 96) == YES)
		return(host_fail("s = n"));
	memcpy(pub, P, 48);
	memcpy(pub + 48, one, 48);
	memcpy(sig, one, 48);
	memcpy(sig + 48, one, 48);
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, sig, 96) == YES)
		return(host_fail("x = p"));
	memcpy(pub, N, 48);
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, sig, 96) == YES)
		return(host_fail("off curve"));
	if(mp_crypto_ecdsa_p384_verify(pub, "m", 1, sig, 95) == YES)
		return(host_fail("short sig"));
#ifdef MP_CRYPTO_SCA
	memset(priv, 0xa5, sizeof(priv));
	memset(pub, 0xa5, sizeof(pub));
	memset(sig, 0xa5, sizeof(sig));
	memset(seed, 0x11, 48);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_p384_keypair(seed, 48, priv, pub) != FALSE)
		return(host_fail("entropy keypair"));
	if(priv[0] != 0xa5 || pub[0] != 0xa5)
		return(host_fail("entropy keypair wrote"));
	if(mp_crypto_ecdsa_p384_priv_import(kat_priv, priv) != FALSE)
		return(host_fail("entropy import"));
	if(priv[0] != 0xa5)
		return(host_fail("entropy import wrote"));
	if(mp_crypto_ecdsa_p384_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("entropy sign"));
	if(sig[0] != 0xa5)
		return(host_fail("entropy sign wrote"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_ecdsa_p384_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("export"));
	if(mp_crypto_ecdsa_p384_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 96) != 0)
		return(host_fail("public"));
	memcpy(priv2, priv, sizeof(priv));
	memset(raw, 0, 48);
	if(mp_crypto_ecdsa_p384_priv_import(raw, priv) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_p384_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_p384_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import again"));
	memcpy(priv2, priv, sizeof(priv));
	if(mp_crypto_ecdsa_p384_sign(priv, "sample", 6, sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, sig, 96) != YES)
		return(host_fail("verify"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, sig, 96) == YES)
		return(host_fail("bad sig"));
	if(mp_crypto_ecdsa_p384_sign_to(priv, priv, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(mp_crypto_ecdsa_p384_sign_to(priv2, priv, "sample", 6, sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(host_fail("sign_to"));
	if(memcmp(priv2, priv, sizeof(priv)) == 0)
		return(host_fail("sign_to same slot"));
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("sign_to key"));
	if(mp_crypto_ecdsa_p384_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("sign_to left source"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_p384_keypair(seed, 47, priv, pub) != FALSE)
		return(host_fail("short seed"));
	if(mp_crypto_ecdsa_p384_keypair(seed, 48, priv, pub) != TRUE)
		return(host_fail("seed 48"));
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, seed, 48) != 0)
		return(host_fail("d48"));
	if(mp_crypto_ecdsa_p384_keypair(seed, 64, priv, pub) != TRUE)
		return(host_fail("seed 64"));
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, d64, 48) != 0)
		return(host_fail("d64"));
	if(mp_crypto_ecdsa_p384_keypair(seed, 96, priv, pub) != TRUE)
		return(host_fail("seed 96"));
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, d96, 48) != 0)
		return(host_fail("d96"));
	memcpy(priv2, priv, sizeof(priv));
	memset(seed, 0, 48);
	if(mp_crypto_ecdsa_p384_keypair(seed, 48, priv, pub) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("zero seed"));
	if(mp_crypto_ecdsa_p384_keypair(N, 48, priv, pub) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("seed n"));
#else
	if(mp_crypto_ecdsa_p384_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("export"));
	memset(raw, 0, 48);
	if(mp_crypto_ecdsa_p384_priv_import(raw, priv) != FALSE)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_p384_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_p384_public(kat_priv, pub) != TRUE || memcmp(pub, kat_pub, 96) != 0)
		return(host_fail("public"));
	if(mp_crypto_ecdsa_p384_sign(kat_priv, "sample", 6, sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, sig, 96) != YES)
		return(host_fail("verify"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_p384_verify(pub, "sample", 6, sig, 96) == YES)
		return(host_fail("bad sig"));
	memcpy(priv2, kat_priv, 48);
	if(mp_crypto_ecdsa_p384_sign_to(priv2, priv2, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(memcmp(priv2, kat_priv, 48) != 0)
		return(host_fail("overlap wrote"));
	if(mp_crypto_ecdsa_p384_sign_to(kat_priv, priv2, "sample", 6, sig) != 96 || memcmp(sig, kat_sig, 96) != 0)
		return(host_fail("sign_to"));
	if(memcmp(kat_priv, priv, 48) != 0)
		return(host_fail("sign_to wrote priv"));
	if(mp_crypto_ecdsa_p384_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 48) != 0)
		return(host_fail("sign_to key"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_p384_keypair(seed, 47, priv, pub) != FALSE)
		return(host_fail("short seed"));
	if(mp_crypto_ecdsa_p384_keypair(seed, 48, priv, pub) != TRUE)
		return(host_fail("seed 48"));
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, seed, 48) != 0)
		return(host_fail("d48"));
	if(mp_crypto_ecdsa_p384_keypair(seed, 64, priv, pub) != TRUE)
		return(host_fail("seed 64"));
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, d64, 48) != 0)
		return(host_fail("d64"));
	if(mp_crypto_ecdsa_p384_keypair(seed, 96, priv, pub) != TRUE)
		return(host_fail("seed 96"));
	if(mp_crypto_ecdsa_p384_priv_export(priv, raw) != TRUE || memcmp(raw, d96, 48) != 0)
		return(host_fail("d96"));
	memset(seed, 0, 48);
	if(mp_crypto_ecdsa_p384_keypair(seed, 48, priv, pub) != FALSE)
		return(host_fail("zero seed"));
	if(mp_crypto_ecdsa_p384_keypair(N, 48, priv, pub) != FALSE)
		return(host_fail("seed n"));
#endif
	host_report("ecdsa p384");
	return(0);
}
