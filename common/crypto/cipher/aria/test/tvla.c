/* Host leakage. Not linked into the firmware.
 * ARIA-128 encryption, secret = key, fixed versus random, random plaintext.
 * The fixed key has Hamming weight 8, away from the 128-bit mean of 64.
 * control-unmasked probes the opened key word and must fail.
 * control-share probes one refreshed share and must pass. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_ARIA
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_ARIA_BITS 128
#include <mp.h>
#include "../aria.h"
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../aria.c"

#ifndef MP_CRYPTO_MASK_TVLA
#error aria tvla needs MP_CRYPTO_MASK_TVLA
#endif

static const uint8_t fixed_key[16] = {
	0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static void fill_key(int fixed, uint8_t key[16]) {
	unsigned int i;

	if(fixed) {
		memcpy(key, fixed_key, 16);
		return;
	}
	for(i = 0; i < 16u; i++)
		key[i] = (uint8_t)rand();
}

static uint32_t key_word(const uint8_t key[16]) {
	return(((uint32_t)key[0] << 24) | ((uint32_t)key[1] << 16) | ((uint32_t)key[2] << 8) | (uint32_t)key[3]);
}

static void op_unmasked(int fixed, void *ctx) {
	uint8_t key[16];

	(void)ctx;
	fill_key(fixed, key);
	mp_crypto_mask_tvla_probe(key_word(key));
}

static void op_share(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint32_t x[2];
	uint8_t key[16];

	(void)ctx;
	fill_key(fixed, key);
	if(mp_crypto_mask_start(&rng) != TRUE) {
		fprintf(stderr, "tvla share: no entropy\n");
		exit(1);
	}
	x[0] = key_word(key);
	x[1] = 0;
	mp_crypto_mask_refresh(&rng, x);
	mp_crypto_mask_tvla_probe(x[0]);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_mask_stop(&rng);
}

static void op(int fixed, void *ctx) {
	mp_crypto_aria_t aria;
	uint8_t key[16], pt[16], ct[16];
	unsigned int i;

	(void)ctx;
	fill_key(fixed, key);
	for(i = 0; i < 16u; i++)
		pt[i] = (uint8_t)rand();
	if(mp_crypto_aria_init(&aria, key, 16) != TRUE) {
		fprintf(stderr, "tvla init failed\n");
		exit(1);
	}
	if(mp_crypto_aria_update_block(&aria, pt, 16, ct) != 16) {
		fprintf(stderr, "tvla block failed\n");
		exit(1);
	}
	mp_crypto_aria_free(&aria);
	mp_crypto_wipe(key, sizeof(key));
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
	if(run("aria-control-unmasked", op_unmasked, 128, 1))
		return(1);
	if(run("aria-control-share", op_share, 128, 0))
		return(1);
	if(run("aria", op, 64, 0))
		return(1);
	return(0);
}
