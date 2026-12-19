/* Host leakage test. Not linked into the firmware.
 * mayo-leak probes an opened secret nibble and must detect it.
 * mayo-share probes one share of that nibble and must not.
 * mayo-mul probes one share of a masked GF(16) product and must not.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA 1
#endif

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_MAYO
#define MP_CRYPTO_MAYO_SET 1
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/mayo.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../ct/ct.c"
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../mayo.c"

static uint8_t tvla_secret(int fixed) {
	if(fixed)
		return(0);
	return((uint8_t)(rand() & 15));
}

static void _leak(int fixed, void *ctx) {
	uint8_t s = tvla_secret(fixed);

	(void)ctx;
	MP_CRYPTO_MASK_PROBE(s);
}

static void _share(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint8_t s = tvla_secret(fixed);
	uint8_t s1;

	(void)ctx;
	if(mp_crypto_mask_start(&rng) == TRUE) {
		s1 = (uint8_t)mp_crypto_mask_word(&rng);
		s ^= s1;
		MP_CRYPTO_MASK_PROBE(s);
		mp_crypto_mask_stop(&rng);
	}
	mp_crypto_wipe(&s, 1);
	mp_crypto_wipe(&s1, 1);
}

static void _mul(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint8_t s = tvla_secret(fixed);
	uint8_t b = (uint8_t)(rand() & 15);

	(void)ctx;
	if(mp_crypto_mask_start(&rng) == TRUE) {
		mayo_tvla_mul(&rng, s, b);
		mp_crypto_mask_stop(&rng);
	}
	mp_crypto_wipe(&s, 1);
}

int main(void) {
	srand(1);
	if(tvla_check("mayo-leak", _leak, NULL, 80) != 1) {
		fprintf(stderr, "mayo-leak did not detect the opened nibble\n");
		return(1);
	}
	if(tvla_check("mayo-share", _share, NULL, 80) != 0) {
		fprintf(stderr, "mayo-share detected one share\n");
		return(1);
	}
	if(tvla_check("mayo-mul", _mul, NULL, 80) != 0) {
		fprintf(stderr, "mayo-mul detected a share\n");
		return(1);
	}
	return(0);
}
