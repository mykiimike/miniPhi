/* Host vectors. Not linked into the firmware.
 * GB/T 32918.2 raw r||s. Default id "1234567812345678". */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SM3
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN
#define SUPPORT_COMMON_CRYPTO_SIGN_SM2
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#define MP_CRYPTO_SM2_TEST
#include <mp.h>
#include <crypto/sm3.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/sm2.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../ct/ct.c"
#include "../../../hash/sm3/sm3.c"
#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../../../ecc/weierstrass/weierstrass.c"
#include "../sm2.c"
#include "../../sign.h"
#include "../../index.c"

static const uint8_t kat_d[32] = {
	0xd0, 0x91, 0x56, 0x73, 0x30, 0x17, 0xbd, 0xad, 0x80, 0x9f, 0xd9, 0xbb, 0xd8, 0xc6, 0x93, 0xf6,
	0x02, 0x30, 0x59, 0x31, 0x69, 0xb6, 0xf9, 0x4a, 0xaf, 0x1c, 0x8e, 0xe1, 0x38, 0xcc, 0x99, 0xb5,
};
static const uint8_t kat_pub[64] = {
	0x39, 0x3a, 0x2a, 0xd9, 0xe2, 0x7e, 0x43, 0xac, 0xaa, 0xab, 0x85, 0xa1, 0x9d, 0x3b, 0x85, 0x59,
	0x1e, 0x14, 0x40, 0x61, 0x57, 0x17, 0x5a, 0xdd, 0xd3, 0x7b, 0xf7, 0x7f, 0xf0, 0xca, 0xf9, 0xed,
	0x37, 0xfc, 0xf3, 0xa8, 0xb4, 0xf5, 0x5c, 0x03, 0x85, 0x23, 0x26, 0x1f, 0xca, 0x66, 0x36, 0xaf,
	0xe6, 0xa7, 0xaf, 0xa2, 0xa1, 0x48, 0x2a, 0x60, 0x6f, 0x5c, 0xb3, 0xa1, 0x8b, 0x2e, 0x2a, 0x1e,
};
static const uint8_t kat_k[32] = {
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
};
static const uint8_t kat_za[32] = {
	0x32, 0x88, 0x54, 0x9f, 0x7c, 0xaf, 0x4a, 0x7f, 0x7e, 0x6d, 0x9e, 0x5b, 0x99, 0x1b, 0x8b, 0x49,
	0xd4, 0xe4, 0xbd, 0x2a, 0x5a, 0x6e, 0x1d, 0x70, 0x8f, 0xe1, 0x76, 0x73, 0xda, 0xd2, 0xec, 0xc0,
};
static const uint8_t kat_e[32] = {
	0x95, 0xb5, 0xa1, 0x96, 0xc5, 0x13, 0xf4, 0x1f, 0xa9, 0x42, 0xd6, 0x43, 0x15, 0x75, 0xbd, 0xae,
	0x22, 0xc8, 0xe7, 0x6a, 0x9c, 0xe7, 0x0f, 0x77, 0xc5, 0x0c, 0x73, 0x10, 0xd2, 0xb7, 0xf5, 0x38,
};
static const uint8_t kat_sig[64] = {
	0x1a, 0xdb, 0xb3, 0x8f, 0x09, 0xc2, 0xf8, 0x76, 0x33, 0x1f, 0xd2, 0x37, 0xd5, 0xb9, 0x34, 0xdf,
	0x83, 0x97, 0xe6, 0x32, 0xa5, 0xd8, 0xfb, 0x48, 0x73, 0xc7, 0x1b, 0x67, 0x44, 0x6d, 0x3d, 0x58,
	0xdb, 0x89, 0xd5, 0x70, 0xae, 0x8f, 0x85, 0xb9, 0x46, 0xe3, 0xff, 0x65, 0x53, 0x56, 0xb1, 0x95,
	0x6d, 0x37, 0x87, 0x6b, 0x1d, 0x3c, 0x3d, 0x7c, 0xc2, 0x80, 0xfe, 0x76, 0xf8, 0x46, 0xaa, 0x36,
};
static const uint8_t kat_sig_e0[64] = {
	0x85, 0x26, 0x11, 0xf7, 0x44, 0xaf, 0x04, 0x56, 0x89, 0xdc, 0xfb, 0xf4, 0xc0, 0x43, 0x77, 0x30,
	0xd2, 0xd2, 0xde, 0x33, 0x2a, 0xb7, 0xf0, 0xfc, 0x02, 0x76, 0x9c, 0x5f, 0xab, 0x8a, 0x89, 0x43,
	0x05, 0xcb, 0x8d, 0x65, 0x5b, 0x62, 0x00, 0xd0, 0xf3, 0x5f, 0x9d, 0xa5, 0x56, 0xef, 0xff, 0x95,
	0x59, 0xa4, 0xaf, 0x87, 0x67, 0xed, 0x8b, 0x50, 0x33, 0xb0, 0x58, 0xb0, 0xbb, 0x1b, 0x8c, 0xb6,
};
static const uint8_t id_default[16] = {
	'1', '2', '3', '4', '5', '6', '7', '8', '1', '2', '3', '4', '5', '6', '7', '8',
};

static int same(const char *what, const uint8_t *got, const uint8_t *exp, unsigned int n) {
	unsigned int i;

	if(memcmp(got, exp, n) == 0)
		return(1);
	fprintf(stderr, "%s\n", what);
	for(i = 0; i < n; i++)
		fprintf(stderr, "%02x", got[i]);
	fprintf(stderr, "\n");
	return(0);
}

int main(void) {
	uint8_t priv[MP_CRYPTO_SM2_PRIV], priv2[MP_CRYPTO_SM2_PRIV], saved[MP_CRYPTO_SM2_PRIV];
	uint8_t pub[64], sig[64], sig2[64], za[32], e[32], z[32];
	uint8_t empty = 0;
	const mp_crypto_sign_algo_t *algo;

	memset(z, 0, sizeof(z));
	memset(sig, 0xa5, sizeof(sig));
	if(mp_crypto_sm2_keypair(kat_d, sizeof(kat_d), priv, pub) != TRUE)
		return(host_fail("keypair"));
	if(!same("pub", pub, kat_pub, 64))
		return(host_fail("pub bytes"));
	if(!sm2_test_hash(pub, NULL, 0, "sample", 6, za, e))
		return(host_fail("hash"));
	if(!same("ZA", za, kat_za, 32) || !same("e", e, kat_e, 32))
		return(host_fail("za e"));
	if(sm2_test_hash(pub, id_default, 16, "sample", 6, za, e) != 1 || memcmp(za, kat_za, 32) != 0)
		return(host_fail("explicit id"));
	memcpy(saved, priv, sizeof(priv));
	if(mp_crypto_sm2_sign_k(priv, NULL, 0, "sample", 6, kat_k, sizeof(kat_k), sig) != 64)
		return(host_fail("sign_k"));
	if(!same("sig", sig, kat_sig, 64))
		return(host_fail("sig bytes"));
	if(mp_crypto_sm2_verify(pub, "sample", 6, sig, 64) != YES)
		return(host_fail("verify"));
	if(mp_crypto_sm2_verify_id(pub, id_default, 16, "sample", 6, sig, 64) != YES)
		return(host_fail("verify explicit"));
	sig[0] ^= 1;
	if(mp_crypto_sm2_verify(pub, "sample", 6, sig, 64) != NO)
		return(host_fail("flip"));
	sig[0] ^= 1;
	if(mp_crypto_sm2_verify(pub, "Sample", 6, sig, 64) != NO)
		return(host_fail("wrong msg"));
	if(mp_crypto_sm2_verify(pub, "sample", 6, sig, 63) != NO)
		return(host_fail("short sig"));
	if(mp_crypto_sm2_sign_k(priv, id_default, 16, "sample", 6, kat_k, sizeof(kat_k), sig2) != 64 || memcmp(sig2, kat_sig, 64) != 0)
		return(host_fail("null id"));
	memset(sig2, 0xa5, sizeof(sig2));
	if(mp_crypto_sm2_sign_k(priv, &empty, 0, "sample", 6, kat_k, sizeof(kat_k), sig2) != 64)
		return(host_fail("empty id sign"));
	if(memcmp(sig2, kat_sig, 64) == 0)
		return(host_fail("empty id same"));
	if(mp_crypto_sm2_verify_id(pub, &empty, 0, "sample", 6, sig2, 64) != YES)
		return(host_fail("empty id verify"));
	if(mp_crypto_sm2_verify(pub, "sample", 6, sig2, 64) != NO)
		return(host_fail("empty id default"));
	memset(sig2, 0xa5, sizeof(sig2));
	if(sm2_test_sign_e(priv, z, kat_k, sizeof(kat_k), sig2) != 64 || !same("e0", sig2, kat_sig_e0, 64))
		return(host_fail("digest sign"));
	if(sm2_test_verify_e(pub, z, sig2, 64) != YES)
		return(host_fail("digest verify"));
	sig2[63] ^= 1;
	if(sm2_test_verify_e(pub, z, sig2, 64) != NO)
		return(host_fail("digest flip"));
	memset(sig2, 0xa5, sizeof(sig2));
	if(mp_crypto_sm2_sign_k(priv, NULL, 0, "sample", 6, z, sizeof(z), sig2) != 0 || sig2[0] != 0xa5)
		return(host_fail("k zero"));
	memset(sig2, 0xa5, sizeof(sig2));
	if(mp_crypto_sm2_sign(priv, "sample", 6, sig2) != 0 || sig2[0] != 0xa5)
		return(host_fail("no rng"));
	memcpy(priv, saved, sizeof(saved));
	memset(sig2, 0xa5, sizeof(sig2));
	if(mp_crypto_sm2_sign_to(priv, priv2, "sample", 6, sig2) != 0 || sig2[0] != 0xa5 || memcmp(priv, saved, sizeof(saved)) != 0)
		return(host_fail("sign_to no rng"));
	algo = mp_crypto_sign_find("SM2");
	if(!algo || algo->sign_fuse != NULL || strcmp(algo->name, "SM2") != 0)
		return(host_fail("dispatch row"));
	if(mp_crypto_sign_keypair("sm2", kat_d, sizeof(kat_d), priv2, pub) != TRUE || memcmp(pub, kat_pub, 64) != 0)
		return(host_fail("dispatch keypair"));
	if(mp_crypto_sign_verify("SM2", pub, "sample", 6, kat_sig, 64) != YES)
		return(host_fail("dispatch verify"));
	host_report("sm2");
	return(0);
}
