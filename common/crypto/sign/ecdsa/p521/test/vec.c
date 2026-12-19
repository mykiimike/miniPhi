/* miniPhi - RTOS, GPL-3.0-or-later */

/* Host vectors for ECDSA P-521. Not linked into the firmware.
 * The signature is RFC 6979, HMAC-SHA-512, message "sample". With
 * MP_CRYPTO_SCA the same deterministic signature is produced from shares. */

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
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_ECDSA_P521_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_P521_VERIFY_SIGNED
#define MP_CRYPTO_SELFTEST_ECDSA_P521
#include <mp.h>
#include <crypto/sha512.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ecdsa_p521.h>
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
#include "../ecdsa_p521.c"
#include "../../../index.c"
#include "../../../../selftest/sign/ecdsa_p521.c"

static const uint8_t kat_priv[66] = {
	0x00, 0x00, 0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c,
	0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93, 0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8,
	0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21, 0xc9, 0xaf,
	0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1,
	0xd6, 0x93, 0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a,
	0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
};
static const uint8_t kat_pub[132] = {
	0x00, 0x69, 0x2c, 0x84, 0x72, 0xba, 0xbf, 0x26, 0x1e, 0x3f, 0xd1, 0x1a,
	0xe6, 0x8c, 0x8b, 0x28, 0x6b, 0x88, 0xf8, 0x23, 0x85, 0x5d, 0xff, 0xe0,
	0xd6, 0x4c, 0x7a, 0x3a, 0x52, 0x82, 0x3d, 0x7e, 0x92, 0xe8, 0x1c, 0x76,
	0xcd, 0x02, 0xbb, 0xea, 0x5d, 0x9b, 0x69, 0x56, 0xb5, 0x9d, 0x32, 0x9d,
	0x72, 0xad, 0xa4, 0x2d, 0x2d, 0xda, 0x5f, 0x59, 0x57, 0x3e, 0xf3, 0x6a,
	0x62, 0xc7, 0x76, 0x0c, 0xee, 0x16, 0x00, 0x5f, 0x2a, 0x19, 0x0c, 0xb4,
	0x5a, 0x5e, 0x89, 0x9a, 0x55, 0x92, 0x59, 0xe3, 0x94, 0x47, 0xb2, 0xc8,
	0xab, 0xf3, 0x93, 0x85, 0xcc, 0x92, 0x23, 0xe0, 0xeb, 0x17, 0x3a, 0xc2,
	0x9d, 0x39, 0x86, 0x4f, 0xbd, 0xed, 0x60, 0x91, 0x97, 0x3c, 0xc1, 0x20,
	0x21, 0x6e, 0xfa, 0x4f, 0x2d, 0xba, 0xe6, 0x3a, 0xcc, 0x3e, 0x02, 0xd7,
	0x08, 0x59, 0x8a, 0x93, 0xe4, 0x64, 0xe3, 0xec, 0x4f, 0x1d, 0x89, 0x27,
};
static const uint8_t kat_sig[132] = {
	0x01, 0x93, 0xf9, 0x51, 0x87, 0x6f, 0x6d, 0x8f, 0x41, 0x85, 0xd8, 0x7d,
	0x5b, 0x73, 0xab, 0x46, 0x15, 0x9e, 0x4f, 0x16, 0x71, 0xde, 0xd0, 0x67,
	0x18, 0x42, 0x8a, 0xcf, 0x67, 0x0a, 0x73, 0xaf, 0xa7, 0x86, 0x53, 0xd0,
	0xbe, 0x1d, 0x89, 0x36, 0x27, 0x3d, 0xd7, 0xbe, 0x1e, 0x2b, 0x38, 0x17,
	0xe9, 0x6a, 0x3d, 0x09, 0x07, 0x95, 0xfe, 0x95, 0x9b, 0xb1, 0xc4, 0xec,
	0xa5, 0x2d, 0x4d, 0x84, 0xc0, 0xda, 0x00, 0xd5, 0xfa, 0x74, 0xae, 0xc9,
	0xa1, 0xe8, 0xdc, 0xb1, 0x5d, 0xe9, 0x42, 0x31, 0x47, 0x64, 0xc8, 0x0e,
	0x71, 0x3b, 0x8d, 0x87, 0x51, 0x05, 0xdc, 0x09, 0xd1, 0x67, 0xa3, 0xbd,
	0xaf, 0xaa, 0x20, 0x73, 0x5c, 0x2f, 0x2d, 0xc5, 0xb0, 0xda, 0x74, 0xb8,
	0xc6, 0x84, 0x1a, 0x54, 0xee, 0x2c, 0x05, 0xce, 0xd2, 0x29, 0x81, 0xc8,
	0x45, 0xac, 0x71, 0x70, 0x0f, 0xec, 0x6f, 0x56, 0x81, 0xc9, 0x3d, 0x15,
};
/* 66, 80 and 132 bytes of 0x11, reduced mod n. */
static const uint8_t d66[66] = {
	0x01, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x3e, 0x84, 0xdc,
	0xd4, 0xf3, 0x17, 0x94, 0x5d, 0xb5, 0x12, 0xb1, 0x06, 0xc9, 0x58, 0xc3,
	0xe2, 0x8f, 0x33, 0x62, 0xc3, 0x4c, 0xc4, 0x2e, 0xd3, 0x9b, 0x35, 0x93,
	0x58, 0x1c, 0x87, 0x4d, 0xf0, 0xc9,
};
static const uint8_t d80[66] = {
	0x01, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x41, 0x8c, 0x95, 0x15, 0x35,
	0x5c, 0x47, 0xc9, 0x37, 0x79, 0x33, 0x28, 0x3c, 0x08, 0x33, 0x2d, 0x12,
	0x8f, 0x03, 0xce, 0xbf, 0x75, 0xae, 0x69, 0x00, 0x27, 0xa0, 0xcf, 0x88,
	0xd6, 0x8d, 0xdb, 0x47, 0x5a, 0x84, 0x8d, 0xa8, 0xae, 0xc3, 0x97, 0x2a,
	0x83, 0xcc, 0x09, 0x2f, 0x24, 0x49,
};
static const uint8_t d132[66] = {
	0x00, 0x64, 0xef, 0x2b, 0xd7, 0xb4, 0xf5, 0x06, 0x03, 0xee, 0xd6, 0x26,
	0xae, 0x6a, 0x7a, 0x80, 0xef, 0x30, 0x15, 0xf1, 0xef, 0xd1, 0x6c, 0x85,
	0x18, 0x5b, 0xd8, 0x0f, 0x4b, 0x2e, 0xb8, 0x87, 0xb8, 0x9c, 0xed, 0x7f,
	0xdf, 0x91, 0x89, 0xe2, 0x4a, 0xd2, 0xd6, 0x43, 0x2d, 0xe1, 0xa7, 0xf9,
	0xe4, 0x73, 0x1c, 0x28, 0x61, 0x1d, 0x49, 0xfd, 0x85, 0x45, 0xa5, 0x10,
	0xc8, 0xaf, 0x4c, 0x58, 0xa6, 0xa7,
};
/* Field prime, so this x is not a field element. */
static const uint8_t P[66] = {
	0x01, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
};
static const uint8_t N[66] = {
	0x01, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfa, 0x51, 0x86,
	0x87, 0x83, 0xbf, 0x2f, 0x96, 0x6b, 0x7f, 0xcc, 0x01, 0x48, 0xf7, 0x09,
	0xa5, 0xd0, 0x3b, 0xb5, 0xc9, 0xb8, 0x89, 0x9c, 0x47, 0xae, 0xbb, 0x6f,
	0xb7, 0x1e, 0x91, 0x38, 0x64, 0x09,
};

static void be_one(uint8_t out[66]) {
	memset(out, 0, 66);
	out[65] = 1;
}

static int generic_api(void) {
	const mp_crypto_sign_algo_t *a = mp_crypto_sign_find("ecdsa p-521");
	uint8_t priv[MP_CRYPTO_SIGN_PRIV_MAX], pub[MP_CRYPTO_SIGN_PUB_MAX];
	uint8_t sig[MP_CRYPTO_SIGN_SIG_MAX], invalid[MP_CRYPTO_ECDSA_P521_PRIV] = { 0 };
	uint8_t guard[MP_CRYPTO_SIGN_PRIV_MAX + MP_CRYPTO_SIGN_PUB_MAX + MP_CRYPTO_SIGN_SIG_MAX];

	_Static_assert(MP_CRYPTO_SIGN_PUB_MAX >= MP_CRYPTO_ECDSA_P521_PUB, "P-521 public buffer");
	_Static_assert(MP_CRYPTO_SIGN_SIG_MAX >= MP_CRYPTO_ECDSA_P521_SIG, "P-521 signature buffer");
	if(!a || a->pubSize != sizeof(kat_pub) || a->sigSize != sizeof(kat_sig) ||
		a->sign_fuse || mp_crypto_sign_verify(a->name, kat_pub, "sample", 6, kat_sig, sizeof(kat_sig)) != YES)
		return(host_fail("p521 generic metadata or verification"));
	if(mp_crypto_selftest_ecdsa_p521() != YES)
		return(host_fail("p521 firmware self-test"));
	memset(guard, 0xa5, sizeof(guard));
	memcpy(sig, guard, sizeof(sig));
	memcpy(priv, guard, sizeof(priv));
	if(mp_crypto_sign_to(a->name, invalid, priv, "sample", 6, sig) != 0 ||
		memcmp(sig, guard, sizeof(sig)) != 0 || memcmp(priv, guard, sizeof(priv)) != 0)
		return(host_fail("p521 generic refused key modified output"));
	if(mp_crypto_sign_keypair(a->name, kat_priv, sizeof(kat_priv), priv, pub) != TRUE)
		return(host_fail("p521 generic keypair"));
	if(memcmp(pub, kat_pub, sizeof(kat_pub)) != 0)
		return(host_fail("p521 generic public"));
	if(mp_crypto_sign(a->name, priv, "sample", 6, sig) != sizeof(kat_sig) ||
		memcmp(sig, kat_sig, sizeof(kat_sig)) != 0)
		return(host_fail("p521 generic sign"));
#ifdef MP_CRYPTO_SCA
	test_mask_entropy_fail = 1;
	memcpy(sig, guard, sizeof(sig));
	if(mp_crypto_sign(a->name, priv, "sample", 6, sig) != 0 || memcmp(sig, guard, sizeof(sig)) != 0)
		return(host_fail("p521 protected entropy"));
	test_mask_entropy_fail = 0;
#endif
	return(0);
}

static int seeds(uint8_t *priv, uint8_t *pub, uint8_t *raw) {
	uint8_t seed[140];

	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_p521_keypair(seed, 65, priv, pub) != FALSE)
		return(host_fail("short seed"));
	if(mp_crypto_ecdsa_p521_keypair(kat_priv, 66, priv, pub) != TRUE)
		return(host_fail("seed 66"));
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 66) != 0)
		return(host_fail("d66 identity"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_p521_keypair(seed, 66, priv, pub) != TRUE)
		return(host_fail("seed 0x11"));
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, d66, 66) != 0)
		return(host_fail("d66"));
	seed[66] = 0x22;
	if(mp_crypto_ecdsa_p521_keypair(seed, 73, priv, pub) != TRUE)
		return(host_fail("seed 73"));
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, d66, 66) != 0)
		return(host_fail("window"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_p521_keypair(seed, 80, priv, pub) != TRUE)
		return(host_fail("seed 80"));
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, d80, 66) != 0)
		return(host_fail("d80"));
	if(mp_crypto_ecdsa_p521_keypair(seed, 132, priv, pub) != TRUE)
		return(host_fail("seed 132"));
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, d132, 66) != 0)
		return(host_fail("d132"));
	if(mp_crypto_ecdsa_p521_keypair(seed, 140, priv, pub) != TRUE)
		return(host_fail("seed 140"));
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, d132, 66) != 0)
		return(host_fail("cap"));
	{
		uint8_t keep[MP_CRYPTO_ECDSA_P521_PRIV];

		memcpy(keep, priv, sizeof(keep));
		memset(seed, 0, 66);
		if(mp_crypto_ecdsa_p521_keypair(seed, 66, priv, pub) != FALSE || memcmp(priv, keep, sizeof(keep)) != 0)
			return(host_fail("zero seed"));
		if(mp_crypto_ecdsa_p521_keypair(N, 66, priv, pub) != FALSE || memcmp(priv, keep, sizeof(keep)) != 0)
			return(host_fail("seed n"));
	}
	return(0);
}

int main(void) {
	uint8_t priv[MP_CRYPTO_ECDSA_P521_PRIV], pub[132], sig[132], raw[66], one[66];
	uint8_t priv2[MP_CRYPTO_ECDSA_P521_PRIV];
	uint8_t seed[132];
	uint8_t aliased[MP_CRYPTO_ECDSA_P521_PRIV + MP_CRYPTO_ECDSA_P521_PUB];
	unsigned int i;

	memset(seed, 0x11, sizeof(seed));
	memset(aliased, 0xa5, sizeof(aliased));
	if(mp_crypto_ecdsa_p521_keypair(seed, sizeof(seed), aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_p521_public(aliased, aliased + 1) != FALSE ||
		mp_crypto_ecdsa_p521_priv_export(aliased, aliased + 1) != FALSE)
		return(host_fail("overlapping key outputs"));
	for(i = 0; i < sizeof(aliased); i++)
		if(aliased[i] != 0xa5)
			return(host_fail("overlapping key outputs wrote"));
	if(generic_api())
		return(1);
	memset(sig, 0, 132);
	if(mp_crypto_ecdsa_p521_verify(kat_pub, "sample", 6, sig, 132) == YES)
		return(host_fail("r = 0"));
	be_one(one);
	memcpy(sig, one, 66);
	if(mp_crypto_ecdsa_p521_verify(kat_pub, "sample", 6, sig, 132) == YES)
		return(host_fail("s = 0"));
	memcpy(sig, N, 66);
	memcpy(sig + 66, one, 66);
	if(mp_crypto_ecdsa_p521_verify(kat_pub, "sample", 6, sig, 132) == YES)
		return(host_fail("r = n"));
	memcpy(sig, one, 66);
	memcpy(sig + 66, N, 66);
	if(mp_crypto_ecdsa_p521_verify(kat_pub, "sample", 6, sig, 132) == YES)
		return(host_fail("s = n"));
	memcpy(pub, P, 66);
	memcpy(pub + 66, one, 66);
	memcpy(sig, one, 66);
	memcpy(sig + 66, one, 66);
	if(mp_crypto_ecdsa_p521_verify(pub, "sample", 6, sig, 132) == YES)
		return(host_fail("x = p"));
	memcpy(pub, N, 66);
	if(mp_crypto_ecdsa_p521_verify(pub, "sample", 6, sig, 132) == YES)
		return(host_fail("off curve"));
	if(mp_crypto_ecdsa_p521_verify(pub, "m", 1, sig, 131) == YES)
		return(host_fail("short sig"));
#ifdef MP_CRYPTO_SCA
	memset(priv, 0xa5, sizeof(priv));
	memset(pub, 0xa5, sizeof(pub));
	memset(sig, 0xa5, sizeof(sig));
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_p521_keypair(kat_priv, 66, priv, pub) != FALSE || priv[0] != 0xa5 || pub[0] != 0xa5)
		return(host_fail("entropy keypair"));
	if(mp_crypto_ecdsa_p521_priv_import(kat_priv, priv) != FALSE || priv[0] != 0xa5)
		return(host_fail("entropy import"));
	if(mp_crypto_ecdsa_p521_sign(priv, "sample", 6, sig) != 0 || sig[0] != 0xa5)
		return(host_fail("entropy sign"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_ecdsa_p521_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 66) != 0)
		return(host_fail("export"));
	if(mp_crypto_ecdsa_p521_public(priv, pub) != TRUE || memcmp(pub, kat_pub, 132) != 0)
		return(host_fail("public"));
	memcpy(priv2, priv, sizeof(priv));
	memset(raw, 0, 66);
	if(mp_crypto_ecdsa_p521_priv_import(raw, priv) != FALSE || memcmp(priv, priv2, sizeof(priv)) != 0)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_p521_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_p521_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import again"));
	memcpy(priv2, priv, sizeof(priv));
	if(mp_crypto_ecdsa_p521_sign(priv, "sample", 6, sig) != 132 || memcmp(sig, kat_sig, 132) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_p521_verify(pub, "sample", 6, sig, 132) != YES)
		return(host_fail("verify"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_p521_verify(pub, "sample", 6, sig, 132) == YES)
		return(host_fail("bad sig"));
	if(mp_crypto_ecdsa_p521_sign_to(priv, priv, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(mp_crypto_ecdsa_p521_sign_to(priv2, priv, "sample", 6, sig) != 132 || memcmp(sig, kat_sig, 132) != 0)
		return(host_fail("sign_to"));
	if(memcmp(priv2, priv, sizeof(priv)) == 0)
		return(host_fail("sign_to same slot"));
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 66) != 0)
		return(host_fail("sign_to key"));
	if(mp_crypto_ecdsa_p521_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 66) != 0)
		return(host_fail("sign_to left source"));
	if(seeds(priv, pub, raw))
		return(1);
#else
	if(mp_crypto_ecdsa_p521_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("import"));
	if(mp_crypto_ecdsa_p521_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 66) != 0)
		return(host_fail("export"));
	memset(raw, 0, 66);
	if(mp_crypto_ecdsa_p521_priv_import(raw, priv) != FALSE)
		return(host_fail("import 0"));
	if(mp_crypto_ecdsa_p521_priv_import(N, priv) != FALSE)
		return(host_fail("import n"));
	if(mp_crypto_ecdsa_p521_public(kat_priv, pub) != TRUE || memcmp(pub, kat_pub, 132) != 0)
		return(host_fail("public"));
	if(mp_crypto_ecdsa_p521_sign(kat_priv, "sample", 6, sig) != 132 || memcmp(sig, kat_sig, 132) != 0)
		return(host_fail("sign"));
	if(mp_crypto_ecdsa_p521_verify(pub, "sample", 6, sig, 132) != YES)
		return(host_fail("verify"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_p521_verify(pub, "sample", 6, sig, 132) == YES)
		return(host_fail("bad sig"));
	memcpy(priv2, kat_priv, 66);
	if(mp_crypto_ecdsa_p521_sign_to(priv2, priv2, "sample", 6, sig) != 0)
		return(host_fail("overlap"));
	if(memcmp(priv2, kat_priv, 66) != 0)
		return(host_fail("overlap wrote"));
	if(mp_crypto_ecdsa_p521_sign_to(kat_priv, priv2, "sample", 6, sig) != 132 || memcmp(sig, kat_sig, 132) != 0)
		return(host_fail("sign_to"));
	if(mp_crypto_ecdsa_p521_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 66) != 0)
		return(host_fail("sign_to key"));
	if(seeds(priv, pub, raw))
		return(1);
#endif
	host_report("ecdsa p521");
	return(0);
}
