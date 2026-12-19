/* RNG nonce. Not linked into the firmware.
 * Two draws produce two signatures. A failed draw writes nothing.
 * sign_k does not use the RNG. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SM3
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_RNG
#define SUPPORT_COMMON_CRYPTO_SIGN_SM2
#define SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS
#include <mp.h>
#include <crypto/sm3.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/rng.h>
#include <crypto/sm2.h>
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

#include "../../../ct/ct.c"
#include "../../../hash/sm3/sm3.c"
#include "../../../lock/lock.c"
#define _wide _bn_wide
#include "../../../bn/bn.c"
#undef _wide
#include "../../../ecc/weierstrass/weierstrass.c"
#include "../sm2.c"

static const uint8_t kat_d[32] = {
	0xd0, 0x91, 0x56, 0x73, 0x30, 0x17, 0xbd, 0xad, 0x80, 0x9f, 0xd9, 0xbb, 0xd8, 0xc6, 0x93, 0xf6,
	0x02, 0x30, 0x59, 0x31, 0x69, 0xb6, 0xf9, 0x4a, 0xaf, 0x1c, 0x8e, 0xe1, 0x38, 0xcc, 0x99, 0xb5,
};
static const uint8_t kat_k[32] = {
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
	0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
};

int main(void) {
	uint8_t priv[MP_CRYPTO_SM2_PRIV], priv2[MP_CRYPTO_SM2_PRIV];
	uint8_t pub[64], a[64], b[64];

	if(mp_crypto_sm2_keypair(kat_d, sizeof(kat_d), priv, pub) != TRUE)
		return(host_fail("keypair"));
	rng_fail = 0;
	rng_fill = 1;
	if(mp_crypto_sm2_sign(priv, "sample", 6, a) != 64)
		return(host_fail("sign a"));
	if(mp_crypto_sm2_verify(pub, "sample", 6, a, 64) != YES)
		return(host_fail("verify a"));
	if(mp_crypto_sm2_sign(priv, "sample", 6, b) != 64 || memcmp(a, b, 64) == 0)
		return(host_fail("sign b"));
	if(mp_crypto_sm2_verify(pub, "sample", 6, b, 64) != YES)
		return(host_fail("verify b"));
	rng_fail = 1;
	memset(a, 0xa5, sizeof(a));
	if(mp_crypto_sm2_sign(priv, "sample", 6, a) != 0 || a[0] != 0xa5)
		return(host_fail("rng fail"));
	if(mp_crypto_sm2_sign_to(priv, priv2, "sample", 6, a) != 0 || a[0] != 0xa5)
		return(host_fail("sign_to rng"));
	if(mp_crypto_sm2_sign_k(priv, NULL, 0, "sample", 6, kat_k, sizeof(kat_k), a) != 64)
		return(host_fail("sign_k during rng fail"));
	if(mp_crypto_sm2_verify(pub, "sample", 6, a, 64) != YES)
		return(host_fail("sign_k verify"));
#ifdef MP_CRYPTO_SCA
	memset(a, 0xa5, sizeof(a));
	test_mask_entropy_fail = 1;
	if(mp_crypto_sm2_sign_k(priv, NULL, 0, "sample", 6, kat_k, sizeof(kat_k), a) != 0 || a[0] != 0xa5)
		return(host_fail("entropy"));
	if(mp_crypto_sm2_keypair(kat_d, sizeof(kat_d), priv2, pub) != FALSE)
		return(host_fail("keypair entropy"));
	test_mask_entropy_fail = 0;
#endif
	host_report("sm2 hedge");
	return(0);
}
