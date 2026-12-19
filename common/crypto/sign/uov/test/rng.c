/* Host check that a failed salt draw writes nothing. uov-Ip, salt from the RNG. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_UOV
#define MP_CRYPTO_UOV_SET Ip
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/uov.h>

static int rng_fail;

mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	uint8_t *p = out;
	unsigned int i;

	if(rng_fail)
		return(FALSE);
	for(i = 0; i < size; i++)
		p[i] = (uint8_t)(0x3cu + i);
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
#include "../uov.c"

int main(void) {
	uint8_t seed[32];
	uint8_t priv[MP_CRYPTO_UOV_PRIV];
	uint8_t pub[MP_CRYPTO_UOV_PK];
	uint8_t sig[MP_CRYPTO_UOV_SIG];
	uint8_t msg[4] = { 9, 8, 7, 6 };
	unsigned int i;

	for(i = 0; i < 32; i++)
		seed[i] = (uint8_t)(0x11u + i);
	if(mp_crypto_uov_keypair(seed, 32, priv, pub) != TRUE) {
		fprintf(stderr, "rng keypair failed\n");
		return(1);
	}
	memset(sig, 0xa5, sizeof(sig));
	rng_fail = 1;
	if(mp_crypto_uov_sign(priv, msg, sizeof(msg), sig) != 0) {
		fprintf(stderr, "failed draw still signed\n");
		return(1);
	}
	if(sig[0] != 0xa5 || sig[MP_CRYPTO_UOV_SIG - 1u] != 0xa5) {
		fprintf(stderr, "failed draw wrote a signature\n");
		return(1);
	}
	rng_fail = 0;
	if(mp_crypto_uov_sign(priv, msg, sizeof(msg), sig) != MP_CRYPTO_UOV_SIG) {
		fprintf(stderr, "rng sign failed\n");
		return(1);
	}
	if(mp_crypto_uov_verify(pub, msg, sizeof(msg), sig, MP_CRYPTO_UOV_SIG) != YES) {
		fprintf(stderr, "rng verify failed\n");
		return(1);
	}
	printf("uov rng ok\n");
	return(0);
}
