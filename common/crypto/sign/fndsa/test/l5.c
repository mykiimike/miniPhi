/* Host vectors. Not linked into the firmware. FN-DSA-1024, deterministic. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_SIGN_FNDSA
#define MP_CRYPTO_FNDSA_LEVEL 5
#define MP_CRYPTO_FNDSA_DETERMINISTIC
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/fndsa.h>
#include <hostcrypto.h>
#include "kat5.h"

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
	static uint8_t pub[MP_CRYPTO_FNDSA_PK_SIZE];
	static uint8_t sig[MP_CRYPTO_FNDSA_SIG_SIZE];
	static const uint8_t msg[] = { 'f', 'n', 'd', 's', 'a' };
	unsigned int n;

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
	if(n != MP_CRYPTO_FNDSA_SIG_SIZE || !host_mem(sig, kat_sig, sizeof(sig)))
		return(host_fail("signature"));
	if(mp_crypto_fndsa_verify(pub, msg, sizeof(msg), sig, n) != YES)
		return(host_fail("verify"));
	sig[20] ^= 1;
	if(mp_crypto_fndsa_verify(pub, msg, sizeof(msg), sig, n) != NO)
		return(host_fail("flip"));
	return(0);
}
