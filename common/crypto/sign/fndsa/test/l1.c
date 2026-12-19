/* Host vectors. Not linked into the firmware. FN-DSA-512, deterministic. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_SIGN_FNDSA
#define MP_CRYPTO_FNDSA_LEVEL 1
#define MP_CRYPTO_FNDSA_DETERMINISTIC
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/fndsa.h>
#include <hostcrypto.h>
#include "kat1.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../../../bn/bn.c"
#include "../codec.c"
#include "../common.c"
#include "../fft.c"
#include "../fpr.c"
#include "../keygen.c"
#include "../rng.c"
#include "../sign.c"
#include "../vrfy.c"
#include "../fndsa.c"

int main(void) {
	static uint8_t seed[MP_CRYPTO_FNDSA_SEED];
	static uint8_t priv[MP_CRYPTO_FNDSA_PRIV];
	static uint8_t priv2[MP_CRYPTO_FNDSA_PRIV];
	static uint8_t pub[MP_CRYPTO_FNDSA_PK_SIZE];
	static uint8_t sig[MP_CRYPTO_FNDSA_SIG_SIZE];
	static uint8_t sig2[MP_CRYPTO_FNDSA_SIG_SIZE];
	static const uint8_t msg[] = { 'f', 'n', 'd', 's', 'a' };
	unsigned int n;

	if(sizeof(kat_pk) != MP_CRYPTO_FNDSA_PK_SIZE || sizeof(kat_sig) != MP_CRYPTO_FNDSA_SIG_SIZE)
		return(host_fail("kat size"));
	host_fill(seed, sizeof(seed));
	if(mp_crypto_fndsa_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(host_fail("keypair"));
	if(!host_mem(pub, kat_pk, sizeof(pub)))
		return(host_fail("public key"));
#ifndef MP_CRYPTO_SCA
	if(!host_mem(priv, kat_sk, sizeof(priv)))
		return(host_fail("secret key"));
#endif
	n = mp_crypto_fndsa_sign(priv, msg, sizeof(msg), sig);
	if(n != MP_CRYPTO_FNDSA_SIG_SIZE)
		return(host_fail("sign"));
	if(!host_mem(sig, kat_sig, sizeof(sig)))
		return(host_fail("signature"));
	if(mp_crypto_fndsa_verify(pub, msg, sizeof(msg), sig, n) != YES)
		return(host_fail("verify"));
	if(mp_crypto_fndsa_verify(kat_pk, msg, sizeof(msg), kat_sig, sizeof(kat_sig)) != YES)
		return(host_fail("official verify"));
	sig[10] ^= 1;
	if(mp_crypto_fndsa_verify(pub, msg, sizeof(msg), sig, n) != NO)
		return(host_fail("flip"));
	sig[10] ^= 1;
	memcpy(priv2, priv, sizeof(priv2));
	n = mp_crypto_fndsa_sign_to(priv, priv2, msg, sizeof(msg), sig2);
	if(n != MP_CRYPTO_FNDSA_SIG_SIZE || !host_mem(sig2, kat_sig, sizeof(sig2)))
		return(host_fail("sign_to"));
	if(mp_crypto_fndsa_sign_to(priv, priv, msg, sizeof(msg), sig2) != 0)
		return(host_fail("overlap"));
#ifdef MP_CRYPTO_SCA
	{
		static uint8_t before[MP_CRYPTO_FNDSA_PRIV];

		memcpy(before, priv, sizeof(before));
		test_mask_entropy_fail = 1;
		memset(sig2, 0xA5, sizeof(sig2));
		if(mp_crypto_fndsa_sign(priv, msg, sizeof(msg), sig2) != 0)
			return(host_fail("entropy sign"));
		if(sig2[0] != 0xA5 || memcmp(priv, before, sizeof(before)) != 0)
			return(host_fail("entropy wrote"));
		memset(priv2, 0xA5, sizeof(priv2));
		if(mp_crypto_fndsa_keypair(seed, sizeof(seed), priv2, pub) != FALSE)
			return(host_fail("entropy keypair"));
		if(priv2[0] != 0xA5)
			return(host_fail("entropy key wrote"));
		test_mask_entropy_fail = 0;
	}
#endif
	return(0);
}
