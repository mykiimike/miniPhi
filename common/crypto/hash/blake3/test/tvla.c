/* Host leakage test for masked BLAKE3. Not linked into the firmware.
 * Fixed key bytes are 0xff (Hamming weight 32 per word, away from the
 * random mean of 16). The message is public and fresh in both classes.
 * blake3-open probes the key word itself and must fail the t-test.
 * blake3-share probes one share only and must pass.
 * The keyed runs are one block and one chunk-boundary parent. The parent
 * trace is about a quarter million samples, so it uses more traces than
 * the one-block run: 16 traces is not enough for that length. They are
 * host Hamming-weight/distance samples, not a physical measurement and
 * not a full-weight trace of every tree size.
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

#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE3
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include "../blake3.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../blake3.c"

static uint32_t _rnd32(void) {
	return(((uint32_t)rand() << 1) ^ (uint32_t)rand());
}

static void _rnd(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)_rnd32();
}

static void _open(int fixed, void *ctx) {
	const uint8_t *fixedKey = ctx;
	uint32_t word;

	if(fixed)
		word = ((uint32_t)fixedKey[0] << 24) | ((uint32_t)fixedKey[1] << 16) | ((uint32_t)fixedKey[2] << 8) | fixedKey[3];
	else
		word = _rnd32();
	mp_crypto_mask_tvla_probe(word);
}

static void _share(int fixed, void *ctx) {
	const uint8_t *fixedKey = ctx;
	mp_crypto_mask_rng_t rng;
	uint32_t s[2];
	uint32_t word;

	if(fixed)
		word = ((uint32_t)fixedKey[0] << 24) | ((uint32_t)fixedKey[1] << 16) | ((uint32_t)fixedKey[2] << 8) | fixedKey[3];
	else
		word = _rnd32();
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	s[0] = mp_crypto_mask_word(&rng);
	s[1] = word ^ s[0];
	mp_crypto_mask_refresh(&rng, s);
	mp_crypto_mask_tvla_probe(s[0]);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(&word, sizeof(word));
}

static void _keyed(int fixed, void *ctx) {
	const uint8_t *fixedKey = ctx;
	uint8_t key[32];
	uint8_t msg[16];
	uint8_t dig[32];
	mp_crypto_blake3_t c;

	if(fixed)
		memcpy(key, fixedKey, 32);
	else
		_rnd(key, 32);
	_rnd(msg, 16);
	if(mp_crypto_blake3_init_key(&c, key, 32) == TRUE) {
		if(mp_crypto_blake3_update(&c, msg, 16) == TRUE)
			mp_crypto_blake3_final(&c, dig, 32);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(dig, sizeof(dig));
}

static void _tree(int fixed, void *ctx) {
	const uint8_t *fixedKey = ctx;
	uint8_t key[32];
	uint8_t msg[1088];
	uint8_t dig[32];
	mp_crypto_blake3_t c;

	if(fixed)
		memcpy(key, fixedKey, 32);
	else
		_rnd(key, 32);
	_rnd(msg, sizeof(msg));
	if(mp_crypto_blake3_init_key(&c, key, 32) == TRUE) {
		if(mp_crypto_blake3_update(&c, msg, sizeof(msg)) == TRUE)
			mp_crypto_blake3_final(&c, dig, 32);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(msg, sizeof(msg));
	mp_crypto_wipe(dig, sizeof(dig));
}

int main(void) {
	uint8_t key[32];
	int open, share, keyed, tree;

	srand(1);
	memset(key, 0xff, sizeof(key));
	open = tvla_check("blake3-open", _open, key, 40);
	share = tvla_check("blake3-share", _share, key, 40);
	keyed = tvla_check("blake3-key", _keyed, key, 24);
	tree = tvla_check("blake3-tree", _tree, key, 48);
	if(open != 1 || share != 0 || keyed != 0 || tree != 0)
		return(1);
	return(0);
}
