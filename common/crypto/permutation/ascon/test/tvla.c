/* Host leakage of Ascon-p[8] on Boolean shares. Not linked into the firmware.
 * fixed is an all-zero state (Hamming weight 0). The random class draws a
 * fresh state from rand, not from the mask generator. Masks are new each run.
 * The two controls are one opened word (must fail) and one share (must pass). */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA 1
#endif

#define SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include "../asconp.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../asconp.c"

static void split(mp_crypto_mask_rng_t *rng, uint64_t sh[2], uint64_t v) {
	uint64_t r = ((uint64_t)mp_crypto_mask_word(rng) << 32) | mp_crypto_mask_word(rng);

	sh[1] = r;
	sh[0] = v ^ r;
}

static void op_open(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint64_t sh[2];
	uint64_t v;

	(void)ctx;
	v = fixed ? 0 : (((uint64_t)(uint32_t)rand() << 32) | (uint32_t)rand());
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	split(&rng, sh, v);
	mp_crypto_mask_tvla_probe((uint32_t)(sh[0] ^ sh[1]));
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(sh, sizeof(sh));
}

static void op_share(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint64_t sh[2];
	uint64_t v;

	(void)ctx;
	v = fixed ? 0 : (((uint64_t)(uint32_t)rand() << 32) | (uint32_t)rand());
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	split(&rng, sh, v);
	mp_crypto_mask_tvla_probe((uint32_t)sh[0]);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(sh, sizeof(sh));
}

static void op_p8(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint64_t sh[5][2];
	unsigned int i;

	(void)ctx;
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	for(i = 0; i < 5u; i++) {
		uint64_t v = 0;

		if(!fixed)
			v = ((uint64_t)(uint32_t)rand() << 32) | (uint32_t)rand();
		split(&rng, sh[i], v);
	}
	mp_crypto_ascon_permute_shares(&rng, sh, 8);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(sh, sizeof(sh));
}

static int run(const char *name, tvla_op_t op, int expect, unsigned int traces) {
	int got = tvla_check(name, op, NULL, traces);

	if(got == expect)
		return(0);
	fprintf(stderr, "tvla %s got %d expected %d\n", name, got, expect);
	return(1);
}

int main(void) {
	int rc;

	srand(1);
	rc = run("asconp-open", op_open, 1, 1500);
	rc |= run("asconp-share", op_share, 0, 1500);
	rc |= run("asconp-p8", op_p8, 0, 200);
	return(rc);
}
