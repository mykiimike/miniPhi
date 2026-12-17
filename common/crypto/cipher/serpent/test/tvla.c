/* Host leakage. Not linked into the firmware.
 * Serpent-128 encryption, secret = key, fixed versus random, random plaintext.
 * The fixed key has Hamming weight 8, away from the 128-bit mean of 64.
 * control-unmasked probes the opened key word and must fail.
 * control-share probes one refreshed share and must pass.
 * The cipher probes one share of the state. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_SERPENT
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_SERPENT_BITS 128
#include <mp.h>
#include "../serpent.h"
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../serpent.c"

#ifndef MP_CRYPTO_MASK_TVLA
#error serpent tvla needs MP_CRYPTO_MASK_TVLA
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
	return((uint32_t)key[0] | ((uint32_t)key[1] << 8) | ((uint32_t)key[2] << 16) | ((uint32_t)key[3] << 24));
}

static void op_unmasked(int fixed, void *ctx) {
	uint8_t key[16];

	(void)ctx;
	fill_key(fixed, key);
	MP_CRYPTO_MASK_PROBE(key_word(key));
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
	MP_CRYPTO_MASK_PROBE(x[0]);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_mask_stop(&rng);
}

static void op(int fixed, void *ctx) {
	mp_crypto_serpent_t serpent;
	uint8_t key[16], pt[16], ct[16];
	unsigned int i;

	(void)ctx;
	fill_key(fixed, key);
	for(i = 0; i < 16u; i++)
		pt[i] = (uint8_t)rand();
	if(mp_crypto_serpent_init(&serpent, key, 16) != TRUE) {
		fprintf(stderr, "tvla init failed\n");
		exit(1);
	}
	if(mp_crypto_serpent_update_block(&serpent, pt, 16, ct) != 16) {
		fprintf(stderr, "tvla block failed\n");
		exit(1);
	}
	mp_crypto_serpent_free(&serpent);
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
	if(run("serpent-control-unmasked", op_unmasked, 200, 1))
		return(1);
	if(run("serpent-control-share", op_share, 200, 0))
		return(1);
	if(run("serpent", op, 64, 0))
		return(1);
	return(0);
}
