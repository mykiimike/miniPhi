/* Host roundtrip. Not linked into the firmware. uov-III. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_UOV
#define MP_CRYPTO_UOV_SET III
#define MP_CRYPTO_UOV_DETERMINISTIC
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/uov.h>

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
	uint8_t msg[4] = { 1, 2, 3, 4 };
	unsigned int i;

	for(i = 0; i < 32; i++)
		seed[i] = (uint8_t)(i * 3u + 1u);
	if(MP_CRYPTO_UOV_Q != 256 || MP_CRYPTO_UOV_N != 184 || MP_CRYPTO_UOV_M != 72) {
		fprintf(stderr, "uov-III parameters\n");
		return(1);
	}
	if(mp_crypto_uov_keypair(seed, 32, priv, pub) != TRUE) {
		fprintf(stderr, "uov-III keypair failed\n");
		return(1);
	}
	if(mp_crypto_uov_sign(priv, msg, sizeof(msg), sig) != MP_CRYPTO_UOV_SIG) {
		fprintf(stderr, "uov-III sign failed\n");
		return(1);
	}
	if(mp_crypto_uov_verify(pub, msg, sizeof(msg), sig, MP_CRYPTO_UOV_SIG) != YES) {
		fprintf(stderr, "uov-III verify failed\n");
		return(1);
	}
	sig[3] ^= 0x5au;
	if(mp_crypto_uov_verify(pub, msg, sizeof(msg), sig, MP_CRYPTO_UOV_SIG) != NO) {
		fprintf(stderr, "uov-III flip accepted\n");
		return(1);
	}
	printf("uov-III roundtrip ok\n");
	return(0);
}
