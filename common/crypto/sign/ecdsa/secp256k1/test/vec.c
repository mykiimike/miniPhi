/* Host vectors. Not linked into the firmware.
 * P1363 r||s, public key x||y. The message is hashed with SHA-256 inside verify.
 * RFC 6979, HMAC-SHA-256, qlen 256, pure when MP_CRYPTO_ECDSA_DETERMINISTIC is set. */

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
#define SUPPORT_COMMON_CRYPTO_SIGN
#define SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_SECP256K1
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define SUPPORT_COMMON_CRYPTO_SELFTEST
#define MP_CRYPTO_ECDSA_DETERMINISTIC 1
#define MP_CRYPTO_ECDSA_VERIFY_SIGNED
#define MP_CRYPTO_ECDSA_TEST_FAULT
#define MP_CRYPTO_SELFTEST_ECDSA_SECP256K1
#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/ecdsa_secp256k1.h>
#include <crypto/selftest.h>
#include <crypto/sign.h>
#include <hostcrypto.h>

extern void (*mp_crypto_ecdsa_secp256k1_test_fault)(uint8_t *sig);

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
#include "../ecdsa_secp256k1.c"
#include "../../../index.c"
#include "../../../../selftest/sign/ecdsa_secp256k1.c"

static const uint8_t kat_priv[32] = {
	0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16, 0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
	0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12, 0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21,
};
static const uint8_t kat_pub[64] = {
	0x2c, 0x8c, 0x31, 0xfc, 0x9f, 0x99, 0x0c, 0x6b, 0x55, 0xe3, 0x86, 0x5a, 0x18, 0x4a, 0x4c, 0xe5,
	0x0e, 0x09, 0x48, 0x1f, 0x2e, 0xae, 0xb3, 0xe6, 0x0e, 0xc1, 0xce, 0xa1, 0x3a, 0x6a, 0xe6, 0x45,
	0x64, 0xb9, 0x5e, 0x4f, 0xdb, 0x69, 0x48, 0xc0, 0x38, 0x6e, 0x18, 0x9b, 0x00, 0x6a, 0x29, 0xf6,
	0x86, 0x76, 0x9b, 0x01, 0x17, 0x04, 0x27, 0x5e, 0x44, 0x59, 0x82, 0x2d, 0xc3, 0x32, 0x80, 0x85,
};
static const uint8_t kat_sig[64] = {
	0x43, 0x23, 0x10, 0xe3, 0x2c, 0xb8, 0x0e, 0xb6, 0x50, 0x3a, 0x26, 0xce, 0x83, 0xcc, 0x16, 0x5c,
	0x78, 0x3b, 0x87, 0x08, 0x45, 0xfb, 0x8a, 0xad, 0x6d, 0x97, 0x08, 0x89, 0xfc, 0xd7, 0xa6, 0xc8,
	0x53, 0x01, 0x28, 0xb6, 0xb8, 0x1c, 0x54, 0x88, 0x74, 0xa6, 0x30, 0x5d, 0x93, 0xed, 0x07, 0x1c,
	0xa6, 0xe0, 0x50, 0x74, 0xd8, 0x58, 0x63, 0xd4, 0x05, 0x6c, 0xe8, 0x9b, 0x02, 0xbf, 0xab, 0x69,
};
static const uint8_t kat_sig_ns[64] = {
	0x43, 0x23, 0x10, 0xe3, 0x2c, 0xb8, 0x0e, 0xb6, 0x50, 0x3a, 0x26, 0xce, 0x83, 0xcc, 0x16, 0x5c,
	0x78, 0x3b, 0x87, 0x08, 0x45, 0xfb, 0x8a, 0xad, 0x6d, 0x97, 0x08, 0x89, 0xfc, 0xd7, 0xa6, 0xc8,
	0xac, 0xfe, 0xd7, 0x49, 0x47, 0xe3, 0xab, 0x77, 0x8b, 0x59, 0xcf, 0xa2, 0x6c, 0x12, 0xf8, 0xe2,
	0x13, 0xce, 0x8c, 0x71, 0xd6, 0xf0, 0x3c, 0x67, 0xba, 0x65, 0x75, 0xf1, 0xcd, 0x76, 0x95, 0xd8,
};
static const uint8_t test_sig[64] = {
	0xf2, 0xad, 0xce, 0xa7, 0x13, 0x90, 0x57, 0xbe, 0x64, 0x09, 0x85, 0x5e, 0xe9, 0x6d, 0x00, 0x8e,
	0x0e, 0x5b, 0x5f, 0x53, 0x23, 0x33, 0xec, 0x17, 0x44, 0x8e, 0x26, 0xa3, 0x6f, 0x47, 0xbc, 0xb2,
	0x57, 0x0c, 0x9d, 0x34, 0x27, 0x79, 0xb4, 0x0f, 0x51, 0x3c, 0x0d, 0x75, 0xcb, 0xf9, 0x3e, 0x3f,
	0x3d, 0xe7, 0xb0, 0x1f, 0x65, 0x93, 0xf1, 0x7b, 0xfc, 0x2e, 0xe8, 0x71, 0x51, 0x41, 0x4d, 0x64,
};
static const uint8_t test_sig_ns[64] = {
	0xf2, 0xad, 0xce, 0xa7, 0x13, 0x90, 0x57, 0xbe, 0x64, 0x09, 0x85, 0x5e, 0xe9, 0x6d, 0x00, 0x8e,
	0x0e, 0x5b, 0x5f, 0x53, 0x23, 0x33, 0xec, 0x17, 0x44, 0x8e, 0x26, 0xa3, 0x6f, 0x47, 0xbc, 0xb2,
	0xa8, 0xf3, 0x62, 0xcb, 0xd8, 0x86, 0x4b, 0xf0, 0xae, 0xc3, 0xf2, 0x8a, 0x34, 0x06, 0xc1, 0xbf,
	0x7c, 0xc7, 0x2c, 0xc7, 0x49, 0xb4, 0xae, 0xbf, 0xc3, 0xa3, 0x76, 0x1b, 0x7e, 0xf4, 0xf3, 0xdd,
};
static const uint8_t N[32] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe,
	0xba, 0xae, 0xdc, 0xe6, 0xaf, 0x48, 0xa0, 0x3b, 0xbf, 0xd2, 0x5e, 0x8c, 0xd0, 0x36, 0x41, 0x41,
};
static const uint8_t P[32] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xfc, 0x2f,
};

static void flip_sig(uint8_t *s) {
	s[0] ^= 1;
}

static int all_zero(const uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		if(p[i])
			return(0);
	return(1);
}

static int generic_api(void) {
	const mp_crypto_sign_algo_t *a = mp_crypto_sign_find("ECDSA_SECP256K1");
	uint8_t priv[MP_CRYPTO_SIGN_PRIV_MAX], pub[MP_CRYPTO_SIGN_PUB_MAX];
	uint8_t sig[MP_CRYPTO_SIGN_SIG_MAX], invalid[MP_CRYPTO_ECDSA_SECP256K1_PRIV] = { 0 };

	_Static_assert(MP_CRYPTO_SIGN_PUB_MAX >= MP_CRYPTO_ECDSA_SECP256K1_PUB, "secp256k1 public buffer");
	_Static_assert(MP_CRYPTO_SIGN_SIG_MAX >= MP_CRYPTO_ECDSA_SECP256K1_SIG, "secp256k1 signature buffer");
	if(!a || strcmp(a->label, "ECDSA secp256k1") != 0 || a->sign_to == NULL || a->sign_fuse != NULL)
		return(host_fail("secp generic metadata"));
	if(a->pubSize != 64 || a->sigSize != 64)
		return(host_fail("secp generic sizes"));
	if(mp_crypto_sign_verify(a->name, kat_pub, "sample", 6, kat_sig, 64) != YES)
		return(host_fail("secp generic verify"));
	if(mp_crypto_selftest_ecdsa_secp256k1() != YES)
		return(host_fail("secp selftest"));
	if(mp_crypto_sign_keypair(a->name, kat_priv, 32, priv, pub) != TRUE || memcmp(pub, kat_pub, 64) != 0)
		return(host_fail("secp generic keypair"));
	if(mp_crypto_sign(a->name, priv, "sample", 6, sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
		return(host_fail("secp generic sign"));
	memset(sig, 0xa5, 64);
	if(mp_crypto_sign_to(a->name, invalid, priv, "sample", 6, sig) != 0 || sig[0] != 0xa5)
		return(host_fail("secp generic refused"));
	return(0);
}

int main(void) {
	uint8_t seed[64];
	uint8_t priv[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
	uint8_t raw[32];
	uint8_t pub[64];
	uint8_t sig[64];
	uint8_t bad[64];
	uint8_t one[32];
	int rc;

	rc = generic_api();
	if(rc)
		return(rc);
	memset(one, 0, 32);
	one[31] = 1;
	memset(sig, 0, 64);
	if(mp_crypto_ecdsa_secp256k1_verify(kat_pub, "m", 1, sig, 64) == YES)
		return(host_fail("ecdsa r=0"));
	memcpy(sig, one, 32);
	if(mp_crypto_ecdsa_secp256k1_verify(kat_pub, "m", 1, sig, 64) == YES)
		return(host_fail("ecdsa s=0"));
	memcpy(sig, N, 32);
	memcpy(sig + 32, one, 32);
	if(mp_crypto_ecdsa_secp256k1_verify(kat_pub, "m", 1, sig, 64) == YES)
		return(host_fail("ecdsa r=n"));
	memcpy(sig, one, 32);
	memcpy(sig + 32, N, 32);
	if(mp_crypto_ecdsa_secp256k1_verify(kat_pub, "m", 1, sig, 64) == YES)
		return(host_fail("ecdsa s=n"));
	memcpy(pub, one, 32);
	memcpy(pub + 32, one, 32);
	memcpy(sig, one, 32);
	memcpy(sig + 32, one, 32);
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "m", 1, sig, 64) == YES)
		return(host_fail("ecdsa curve"));
	memcpy(pub, P, 32);
	memcpy(pub + 32, one, 32);
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "m", 1, sig, 64) == YES)
		return(host_fail("ecdsa x=p"));
	memset(seed, 0x11, sizeof(seed));
	if(mp_crypto_ecdsa_secp256k1_keypair(seed, 32, priv, pub) != TRUE || mp_crypto_ecdsa_secp256k1_sign(priv, "miniPhi", 7, sig) != 64)
		return(host_fail("ecdsa sign"));
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "miniPhi", 7, sig, 64) != YES)
		return(host_fail("ecdsa round"));
	sig[0] ^= 1;
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "miniPhi", 7, sig, 64) == YES)
		return(host_fail("ecdsa round flip"));
	if(mp_crypto_ecdsa_secp256k1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("ecdsa import"));
	if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(host_fail("ecdsa export"));
	mp_crypto_ecdsa_secp256k1_public(priv, pub);
	if(memcmp(pub, kat_pub, 64) != 0)
		return(host_fail("ecdsa public"));
	if(mp_crypto_ecdsa_secp256k1_keypair(kat_priv, 32, priv, pub) != TRUE || memcmp(pub, kat_pub, 64) != 0)
		return(host_fail("ecdsa keypair"));
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
		return(host_fail("ecdsa kat"));
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "sample", 6, sig, 64) != YES)
		return(host_fail("ecdsa kat verify"));
	if(mp_crypto_ecdsa_secp256k1_verify(kat_pub, "sample", 6, kat_sig_ns, 64) != YES)
		return(host_fail("ecdsa n-s"));
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "test", 4, sig) != 64 || memcmp(sig, test_sig, 64) != 0)
		return(host_fail("ecdsa test"));
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "test", 4, test_sig, 64) != YES)
		return(host_fail("ecdsa test verify"));
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "test", 4, test_sig_ns, 64) != YES)
		return(host_fail("ecdsa test n-s"));
	memcpy(bad, kat_sig, 64);
	bad[63] ^= 1;
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "sample", 6, bad, 64) == YES)
		return(host_fail("ecdsa flip"));
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, bad) != 64 || memcmp(bad, kat_sig, 64) != 0)
		return(host_fail("ecdsa kat repeat"));
	if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(host_fail("ecdsa export after sign"));
#ifdef MP_CRYPTO_SCA
	{
		uint8_t snap[MP_CRYPTO_ECDSA_SECP256K1_PRIV];

		memcpy(snap, priv, sizeof(priv));
		if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
			return(host_fail("ecdsa shares sign"));
		if(memcmp(snap, priv, sizeof(priv)) == 0)
			return(host_fail("ecdsa shares unchanged"));
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
			return(host_fail("ecdsa shares export"));
	}
#endif
	memset(raw, 0, 32);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_ecdsa_secp256k1_priv_import(raw, priv) != FALSE)
		return(host_fail("ecdsa d=0"));
	memset(priv, 0, sizeof(priv));
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("ecdsa d=0 sign"));
#else
	if(mp_crypto_ecdsa_secp256k1_priv_import(raw, priv) != TRUE)
		return(host_fail("ecdsa d=0 import"));
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("ecdsa d=0"));
#endif
	memcpy(raw, N, 32);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_ecdsa_secp256k1_priv_import(raw, priv) != FALSE)
		return(host_fail("ecdsa d=n"));
#else
	if(mp_crypto_ecdsa_secp256k1_priv_import(raw, priv) != TRUE || mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("ecdsa d=n"));
#endif
	memset(raw, 0xff, 32);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_ecdsa_secp256k1_priv_import(raw, priv) != FALSE)
		return(host_fail("ecdsa d>n"));
#else
	if(mp_crypto_ecdsa_secp256k1_priv_import(raw, priv) != TRUE || mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("ecdsa d>n"));
#endif
	memcpy(raw, N, 32);
	raw[31] = (uint8_t)(raw[31] - 1);
	if(mp_crypto_ecdsa_secp256k1_priv_import(raw, priv) != TRUE)
		return(host_fail("ecdsa d=n-1 import"));
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 64)
		return(host_fail("ecdsa d=n-1"));
	mp_crypto_ecdsa_secp256k1_public(priv, pub);
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "sample", 6, sig, 64) != YES)
		return(host_fail("ecdsa d=n-1 verify"));
	memset(raw, 0, 32);
	raw[31] = 1;
	if(mp_crypto_ecdsa_secp256k1_priv_import(raw, priv) != TRUE)
		return(host_fail("ecdsa d=1 import"));
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 64)
		return(host_fail("ecdsa d=1"));
	mp_crypto_ecdsa_secp256k1_public(priv, pub);
	if(mp_crypto_ecdsa_secp256k1_verify(pub, "sample", 6, sig, 64) != YES)
		return(host_fail("ecdsa d=1 verify"));
	memset(seed, 0, 32);
	if(mp_crypto_ecdsa_secp256k1_keypair(seed, 32, priv, pub) != FALSE)
		return(host_fail("ecdsa seed 0"));
	memcpy(seed, N, 32);
	if(mp_crypto_ecdsa_secp256k1_keypair(seed, 32, priv, pub) != FALSE)
		return(host_fail("ecdsa seed n"));
	memset(sig, 0xa5, 64);
	if(mp_crypto_ecdsa_secp256k1_priv_import(kat_priv, priv) != TRUE)
		return(host_fail("ecdsa fault import"));
	mp_crypto_ecdsa_secp256k1_test_fault = flip_sig;
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("ecdsa fault"));
	mp_crypto_ecdsa_secp256k1_test_fault = NULL;
	if(!all_zero(sig, 64))
		return(host_fail("ecdsa fault wipe"));
#ifdef MP_CRYPTO_SCA
	memset(sig, 0xa5, 64);
	test_mask_entropy_fail = 1;
	if(mp_crypto_ecdsa_secp256k1_sign(priv, "sample", 6, sig) != 0)
		return(host_fail("ecdsa entropy"));
	if(sig[0] != 0xa5)
		return(host_fail("ecdsa entropy wrote"));
	test_mask_entropy_fail = 0;
	if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
		return(host_fail("ecdsa entropy priv"));
#endif
	{
		static const uint8_t seed48[48] = {
			0xa6, 0xb1, 0x80, 0x93, 0xe2, 0xfd, 0xcc, 0xdf,
			0x2e, 0x39, 0x08, 0x1b, 0x6a, 0x45, 0x54, 0xa7,
			0xb6, 0x81, 0x90, 0xe3, 0xf2, 0xcd, 0xdc, 0x2f,
			0x3e, 0x09, 0x18, 0x6b, 0x7a, 0x55, 0xa4, 0xb7,
			0x86, 0x91, 0xe0, 0xf3, 0xc2, 0xdd, 0x2c, 0x3f,
			0x0e, 0x19, 0x68, 0x7b, 0x4a, 0xa5, 0xb4, 0x87,
		};
		static const uint8_t d48[32] = {
			0x8a, 0x55, 0xbe, 0x24, 0x21, 0x3d, 0x89, 0x7b,
			0x0d, 0x2e, 0xa1, 0x41, 0x89, 0x63, 0x6f, 0xdb,
			0xf8, 0xd8, 0x69, 0xdf, 0x55, 0xb0, 0x7c, 0x75,
			0x7d, 0x9e, 0xa8, 0x41, 0x59, 0x1c, 0x8d, 0xdf,
		};
		static const uint8_t d40[32] = {
			0x2e, 0x39, 0x08, 0x1b, 0x6a, 0x45, 0x54, 0xa8,
			0x8a, 0x55, 0xbe, 0x24, 0x21, 0x3d, 0x89, 0x7a,
			0xd2, 0x71, 0x93, 0x94, 0xcc, 0x8c, 0x52, 0xa6,
			0x16, 0x46, 0xaa, 0xd2, 0x48, 0x5d, 0x88, 0xa0,
		};
		uint8_t longseed[48];

		if(mp_crypto_ecdsa_secp256k1_keypair(seed48, 31, priv, pub) != FALSE)
			return(host_fail("ecdsa seed 31"));
		if(mp_crypto_ecdsa_secp256k1_keypair(seed48, 32, priv, pub) != TRUE)
			return(host_fail("ecdsa seed 32"));
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, seed48, 32) != 0)
			return(host_fail("ecdsa seed 32 scalar"));
		memcpy(longseed, seed48, 32);
		memset(longseed + 32, 0xab, 7);
		if(mp_crypto_ecdsa_secp256k1_keypair(longseed, 39, priv, pub) != TRUE)
			return(host_fail("ecdsa seed 39"));
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, seed48, 32) != 0)
			return(host_fail("ecdsa seed 39 scalar"));
		if(mp_crypto_ecdsa_secp256k1_keypair(seed48, 40, priv, pub) != TRUE)
			return(host_fail("ecdsa seed 40"));
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, d40, 32) != 0)
			return(host_fail("ecdsa seed 40 scalar"));
		if(mp_crypto_ecdsa_secp256k1_keypair(seed48, 48, priv, pub) != TRUE)
			return(host_fail("ecdsa seed 48"));
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, d48, 32) != 0)
			return(host_fail("ecdsa seed 48 scalar"));
		if(mp_crypto_ecdsa_secp256k1_sign(priv, "miniPhi", 7, sig) != 64)
			return(host_fail("ecdsa seed 48 sign"));
		if(mp_crypto_ecdsa_secp256k1_verify(pub, "miniPhi", 7, sig, 64) != YES)
			return(host_fail("ecdsa seed 48 verify"));
	}
	{
		static const uint8_t seed64[64] = {
			0x5a, 0x6b, 0x7c, 0x8d, 0x9e, 0xaf, 0xc0, 0xd1, 0xe2, 0xf3, 0x04, 0x15, 0x26, 0x37, 0x48, 0x59,
			0x6a, 0x7b, 0x8c, 0x9d, 0xae, 0xbf, 0xd0, 0xe1, 0xf2, 0x03, 0x14, 0x25, 0x36, 0x47, 0x58, 0x69,
			0x7a, 0x8b, 0x9c, 0xad, 0xbe, 0xcf, 0xe0, 0xf1, 0x02, 0x13, 0x24, 0x35, 0x46, 0x57, 0x68, 0x79,
			0x8a, 0x9b, 0xac, 0xbd, 0xce, 0xdf, 0xf0, 0x01, 0x12, 0x23, 0x34, 0x45, 0x56, 0x67, 0x78, 0x89,
		};
		static const uint8_t d64[32] = {
			0x6d, 0xc6, 0x00, 0x08, 0x73, 0xcb, 0x37, 0x29, 0x4d, 0xcf, 0x12, 0xd8, 0x1b, 0x96, 0xe6, 0x8d,
			0x43, 0x3b, 0x92, 0xa0, 0x9e, 0xf7, 0x8b, 0x8c, 0xbb, 0x29, 0xfb, 0x18, 0xe3, 0xee, 0x26, 0xef,
		};
		static const uint8_t seed100[100] = {
			0xc3, 0xd0, 0xdd, 0xea, 0xf7, 0x04, 0x11, 0x1e, 0x2b, 0x38, 0x45, 0x52, 0x5f, 0x6c, 0x79, 0x86,
			0x93, 0xa0, 0xad, 0xba, 0xc7, 0xd4, 0xe1, 0xee, 0xfb, 0x08, 0x15, 0x22, 0x2f, 0x3c, 0x49, 0x56,
			0x63, 0x70, 0x7d, 0x8a, 0x97, 0xa4, 0xb1, 0xbe, 0xcb, 0xd8, 0xe5, 0xf2, 0xff, 0x0c, 0x19, 0x26,
			0x33, 0x40, 0x4d, 0x5a, 0x67, 0x74, 0x81, 0x8e, 0x9b, 0xa8, 0xb5, 0xc2, 0xcf, 0xdc, 0xe9, 0xf6,
			0x03, 0x10, 0x1d, 0x2a, 0x37, 0x44, 0x51, 0x5e, 0x6b, 0x78, 0x85, 0x92, 0x9f, 0xac, 0xb9, 0xc6,
			0xd3, 0xe0, 0xed, 0xfa, 0x07, 0x14, 0x21, 0x2e, 0x3b, 0x48, 0x55, 0x62, 0x6f, 0x7c, 0x89, 0x96,
			0xa3, 0xb0, 0xbd, 0xca,
		};
		static const uint8_t d100[32] = {
			0xe8, 0x72, 0x05, 0x4b, 0xb2, 0x4c, 0x21, 0xb6, 0x91, 0x6f, 0xcd, 0xc8, 0xc3, 0xfc, 0x05, 0x30,
			0x1e, 0x27, 0x60, 0x46, 0xf1, 0x08, 0x74, 0xf7, 0x43, 0x0a, 0x71, 0xac, 0xec, 0x33, 0xdc, 0x9f,
		};
		uint8_t priv2[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
		uint8_t sig2[64];

		if(mp_crypto_ecdsa_secp256k1_keypair(seed64, 64, priv, pub) != TRUE)
			return(host_fail("ecdsa seed 64"));
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, d64, 32) != 0)
			return(host_fail("ecdsa seed 64 scalar"));
		if(mp_crypto_ecdsa_secp256k1_priv_import(raw, priv2) != TRUE)
			return(host_fail("ecdsa seed 64 import"));
		if(mp_crypto_ecdsa_secp256k1_sign(priv, "miniPhi", 7, sig) != 64)
			return(host_fail("ecdsa seed 64 sign"));
		if(mp_crypto_ecdsa_secp256k1_sign(priv2, "miniPhi", 7, sig2) != 64 || memcmp(sig, sig2, 64) != 0)
			return(host_fail("ecdsa seed 64 encoding"));
		if(mp_crypto_ecdsa_secp256k1_verify(pub, "miniPhi", 7, sig, 64) != YES)
			return(host_fail("ecdsa seed 64 verify"));
		if(mp_crypto_ecdsa_secp256k1_keypair(seed100, 100, priv, pub) != TRUE)
			return(host_fail("ecdsa seed 100"));
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, d100, 32) != 0)
			return(host_fail("ecdsa seed 100 scalar"));
	}
	{
		uint8_t snap[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
		uint8_t priv2[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
		uint8_t slide[MP_CRYPTO_ECDSA_SECP256K1_PRIV + 8];

		if(mp_crypto_ecdsa_secp256k1_priv_import(kat_priv, priv) != TRUE)
			return(host_fail("ecdsa sign_to import"));
		memcpy(snap, priv, sizeof(priv));
		memset(priv2, 0x5a, sizeof(priv2));
		memset(sig, 0xa5, 64);
		if(mp_crypto_ecdsa_secp256k1_sign_to(priv, priv, "sample", 6, sig) != 0)
			return(host_fail("ecdsa sign_to same"));
		if(sig[0] != 0xa5 || memcmp(priv, snap, sizeof(priv)) != 0)
			return(host_fail("ecdsa sign_to same wrote"));
		memcpy(slide, priv, sizeof(priv));
		if(mp_crypto_ecdsa_secp256k1_sign_to(slide, slide + 1, "sample", 6, sig) != 0)
			return(host_fail("ecdsa sign_to overlap"));
		if(mp_crypto_ecdsa_secp256k1_sign_to(priv, priv2, "sample", 6, priv2) != 0)
			return(host_fail("ecdsa sign_to sig overlap"));
		if(memcmp(priv, snap, sizeof(priv)) != 0 || priv2[0] != 0x5a)
			return(host_fail("ecdsa sign_to overlap wrote"));
		if(mp_crypto_ecdsa_secp256k1_sign_to(priv, priv2, "sample", 6, sig) != 64 || memcmp(sig, kat_sig, 64) != 0)
			return(host_fail("ecdsa sign_to"));
		if(memcmp(priv, snap, sizeof(priv)) != 0)
			return(host_fail("ecdsa sign_to priv"));
		if(mp_crypto_ecdsa_secp256k1_sign(priv2, "sample", 6, bad) != 64 || memcmp(bad, kat_sig, 64) != 0)
			return(host_fail("ecdsa sign_to second"));
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
			return(host_fail("ecdsa sign_to export"));
	}
#ifdef MP_CRYPTO_SCA
	{
		uint8_t snap[MP_CRYPTO_ECDSA_SECP256K1_PRIV];
		uint8_t priv2[MP_CRYPTO_ECDSA_SECP256K1_PRIV];

		if(mp_crypto_ecdsa_secp256k1_priv_import(kat_priv, priv) != TRUE)
			return(host_fail("ecdsa entropy import"));
		memcpy(snap, priv, sizeof(priv));
		memset(priv2, 0x3c, sizeof(priv2));
		memset(sig, 0xa5, 64);
		memset(pub, 0xa5, 64);
		test_mask_entropy_fail = 1;
		if(mp_crypto_ecdsa_secp256k1_sign_to(priv, priv2, "sample", 6, sig) != 0)
			return(host_fail("ecdsa sign_to entropy"));
		if(sig[0] != 0xa5 || memcmp(priv, snap, sizeof(priv)) != 0 || priv2[0] != 0x3c)
			return(host_fail("ecdsa sign_to entropy wrote"));
		if(mp_crypto_ecdsa_secp256k1_keypair(kat_priv, 32, priv2, pub) != FALSE)
			return(host_fail("ecdsa keygen entropy"));
		if(priv2[0] != 0x3c || pub[0] != 0xa5)
			return(host_fail("ecdsa keygen entropy wrote"));
		if(mp_crypto_ecdsa_secp256k1_priv_import(kat_priv, priv2) != FALSE)
			return(host_fail("ecdsa import entropy"));
		if(priv2[0] != 0x3c)
			return(host_fail("ecdsa import entropy wrote"));
		test_mask_entropy_fail = 0;
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
			return(host_fail("ecdsa entropy priv"));
		if(mp_crypto_ecdsa_secp256k1_keypair(kat_priv, 32, priv2, pub) != TRUE)
			return(host_fail("ecdsa keygen after entropy"));
		if(mp_crypto_ecdsa_secp256k1_priv_export(priv2, raw) != TRUE || memcmp(raw, kat_priv, 32) != 0)
			return(host_fail("ecdsa keygen after entropy export"));
	}
#endif
	host_report("ecdsa secp256k1");
	return(0);
}
