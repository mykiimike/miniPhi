/* Host leakage test for masked SM3. Not linked into the firmware.
 * The secret is 4 message bytes, fixed (Hamming weight 0) or random.
 * A 4-byte public prefix is random in both classes. The digest stays in
 * two shares. Probes inside the compression are one share.
 * sm3-leak probes the opened secret word and must detect it.
 * sm3-share probes one share of that word and must not.
 * This is a host Hamming-weight and distance test of one block, not a
 * physical trace and not a higher-order test.
 */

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

#define SUPPORT_COMMON_CRYPTO_HASH_SM3
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include "../sm3.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../sm3.c"

static uint32_t _rnd32(void) {
	return(((uint32_t)rand() << 1) ^ (uint32_t)rand());
}

static void _rnd(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)_rnd32();
}

static uint32_t _word(const uint8_t *p) {
	return(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void _secret(int fixed, uint8_t sec[4]) {
	if(fixed)
		memset(sec, 0, 4);
	else
		_rnd(sec, 4);
}

static void _op(int fixed, void *ctx) {
	const uint8_t *fixedSec = ctx;
	uint8_t sec[4], pub[4];
	uint8_t d0[32], d1[32];
	mp_crypto_sm3_t c;

	if(fixed)
		memcpy(sec, fixedSec, 4);
	else
		_rnd(sec, 4);
	_rnd(pub, 4);
	if(mp_crypto_sm3_init_secret(&c) == TRUE) {
		if(mp_crypto_sm3_update(&c, pub, 4) == TRUE && mp_crypto_sm3_update_secret(&c, sec, 4) == TRUE)
			mp_crypto_sm3_final_shares(&c, d0, d1);
	}
	mp_crypto_wipe(sec, sizeof(sec));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
}

static void _leak(int fixed, void *ctx) {
	uint8_t sec[4];

	(void)ctx;
	_secret(fixed, sec);
	MP_CRYPTO_MASK_PROBE(_word(sec));
	mp_crypto_wipe(sec, sizeof(sec));
}

static void _share(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint8_t sec[4];
	uint32_t w[2];

	(void)ctx;
	_secret(fixed, sec);
	if(mp_crypto_mask_start(&rng) == TRUE) {
		w[1] = mp_crypto_mask_word(&rng);
		w[0] = _word(sec) ^ w[1];
		mp_crypto_mask_refresh(&rng, w);
		MP_CRYPTO_MASK_PROBE(w[0]);
		mp_crypto_mask_stop(&rng);
	}
	mp_crypto_wipe(sec, sizeof(sec));
	mp_crypto_wipe(w, sizeof(w));
}

int main(void) {
	uint8_t sec[4];

	srand(1);
	memset(sec, 0, sizeof(sec));
	if(tvla_check("sm3-leak", _leak, sec, 80) != 1) {
		fprintf(stderr, "sm3-leak did not detect the opened word\n");
		return(1);
	}
	if(tvla_check("sm3-share", _share, sec, 80) != 0) {
		fprintf(stderr, "sm3-share detected one share\n");
		return(1);
	}
	if(tvla_check("sm3-secret", _op, sec, 80) != 0) {
		fprintf(stderr, "sm3-secret detected a share\n");
		return(1);
	}
	return(0);
}
