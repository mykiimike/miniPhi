/* Host hedge test. Not linked into the firmware. FN-DSA-512, no deterministic flag. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_RNG
#define SUPPORT_COMMON_CRYPTO_SIGN_FNDSA
#define MP_CRYPTO_FNDSA_LEVEL 1
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/rng.h>
#include <crypto/fndsa.h>
#include <hostcrypto.h>

static int rng_ok;
static uint32_t rng_state = 0x12345678u;

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	uint8_t *p = out;
	unsigned int i;

	if(!rng_ok)
		return(FALSE);
	for(i = 0; i < size; i++) {
		rng_state = rng_state * 1664525u + 1013904223u;
		p[i] = (uint8_t)(rng_state >> 24);
	}
	return(TRUE);
}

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
	unsigned int n, i;

	host_fill(seed, sizeof(seed));
	if(mp_crypto_fndsa_keypair(seed, sizeof(seed), priv, pub) != TRUE)
		return(host_fail("keypair"));
	memset(sig, 0xA5, sizeof(sig));
	rng_ok = 0;
	if(mp_crypto_fndsa_sign(priv, msg, sizeof(msg), sig) != 0)
		return(host_fail("missing rng"));
	for(i = 0; i < sizeof(sig); i++) {
		if(sig[i] != 0xA5)
			return(host_fail("missing rng wrote"));
	}
	rng_ok = 1;
	n = mp_crypto_fndsa_sign(priv, msg, sizeof(msg), sig);
	if(n != MP_CRYPTO_FNDSA_SIG_SIZE)
		return(host_fail("hedged sign"));
	if(mp_crypto_fndsa_verify(pub, msg, sizeof(msg), sig, n) != YES)
		return(host_fail("hedged verify"));
	return(0);
}
