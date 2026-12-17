/* Host leakage. Not linked into the firmware.
 * Twofish-128, secret = key. The fixed key is 16 bytes of 0xFF (Hamming
 * weight 128, and 32 in the first word) against a random mean of 64 / 16.
 * Controls: an opened word must be detected, one share must not.
 * The operations are one g evaluation and one full block, 64 traces. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_TWOFISH
#define MP_CRYPTO_TWOFISH_BITS 128
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include "../twofish.h"
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../twofish.c"

#ifndef MP_CRYPTO_MASK_TVLA
#error twofish tvla needs MP_CRYPTO_MASK_TVLA
#endif
#ifndef MP_CRYPTO_SCA
#error twofish tvla needs MP_CRYPTO_SCA
#endif

#define TWOFISH_TVLA_N 64u

static const uint8_t fixed_key[16] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};

static void fill_key(int fixed, uint8_t key[16]) {
	unsigned int i;

	if(fixed)
		memcpy(key, fixed_key, 16);
	else {
		for(i = 0; i < 16u; i++)
			key[i] = (uint8_t)rand();
	}
}

static void fill_block(uint8_t block[16]) {
	unsigned int i;

	for(i = 0; i < 16u; i++)
		block[i] = (uint8_t)rand();
}

static uint32_t le_word(const uint8_t *p) {
	return((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void op_open(int fixed, void *ctx) {
	uint8_t key[16];

	(void)ctx;
	fill_key(fixed, key);
	MP_CRYPTO_MASK_PROBE(le_word(key));
}

static void op_share(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint32_t s[2];
	uint8_t key[16];

	(void)ctx;
	fill_key(fixed, key);
	if(mp_crypto_mask_start(&rng) != TRUE) {
		fprintf(stderr, "tvla share: no entropy\n");
		exit(1);
	}
	s[0] = le_word(key);
	s[1] = 0;
	mp_crypto_mask_refresh(&rng, s);
	MP_CRYPTO_MASK_PROBE(s[0]);
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(key, sizeof(key));
}

static void op_g(int fixed, void *ctx) {
	mp_crypto_twofish_t tf;
	mp_crypto_mask_rng_t rng;
	uint8_t key[16], pt[16];
	uint32_t x[2], z[2];

	(void)ctx;
	fill_key(fixed, key);
	fill_block(pt);
	if(mp_crypto_twofish_init(&tf, key, 16) != TRUE) {
		fprintf(stderr, "tvla g init failed\n");
		exit(1);
	}
	if(mp_crypto_mask_start(&rng) != TRUE) {
		fprintf(stderr, "tvla g: no entropy\n");
		exit(1);
	}
	x[0] = le_word(pt);
	x[1] = 0;
	mp_crypto_mask_refresh(&rng, x);
	_tf_g(&rng, &tf, x, z);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_mask_stop(&rng);
	mp_crypto_twofish_free(&tf);
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(pt, sizeof(pt));
}

static void op_block(int fixed, void *ctx) {
	mp_crypto_twofish_t tf;
	uint8_t key[16], pt[16], ct[16];

	(void)ctx;
	fill_key(fixed, key);
	fill_block(pt);
	if(mp_crypto_twofish_init(&tf, key, 16) != TRUE) {
		fprintf(stderr, "tvla block init failed\n");
		exit(1);
	}
	if(mp_crypto_twofish_update_block(&tf, pt, 16, ct) != 16) {
		fprintf(stderr, "tvla block failed\n");
		exit(1);
	}
	mp_crypto_twofish_free(&tf);
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(pt, sizeof(pt));
	mp_crypto_wipe(ct, sizeof(ct));
}

static int run(const char *name, tvla_op_t opfn, unsigned int traces, int expect) {
	int got = tvla_check(name, opfn, NULL, traces);

	if(got == expect)
		return(0);
	fprintf(stderr, "tvla %s returned %d, expected %d\n", name, got, expect);
	return(1);
}

int main(void) {
	srand(1);
	if(run("twofish-control-unmasked", op_open, TWOFISH_TVLA_N, 1))
		return(1);
	if(run("twofish-control-share", op_share, TWOFISH_TVLA_N, 0))
		return(1);
	if(run("twofish-g", op_g, TWOFISH_TVLA_N, 0))
		return(1);
	if(run("twofish-block", op_block, TWOFISH_TVLA_N, 0))
		return(1);
	return(0);
}
