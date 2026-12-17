/* Host leakage. Not linked into the firmware.
 * Camellia-128, secret = key. Fixed key has Hamming weight 8, against a
 * random mean of 64. Controls: an opened word must be detected, one share
 * must not. Encryption and decryption use the masked schedule and the block. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_CIPHER_CAMELLIA
#define SUPPORT_COMMON_CRYPTO_CT
#define MP_CRYPTO_CAMELLIA_BITS 128
#include <mp.h>
#include "../camellia.h"
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../camellia.c"

#ifndef MP_CRYPTO_MASK_TVLA
#error camellia tvla needs MP_CRYPTO_MASK_TVLA
#endif

static const uint8_t fixed_key[16] = {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff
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

static void op_open(int fixed, void *ctx) {
	uint8_t key[16];

	(void)ctx;
	fill_key(fixed, key);
	MP_CRYPTO_MASK_PROBE((uint32_t)key[0] | ((uint32_t)key[1] << 8) | ((uint32_t)key[2] << 16) | ((uint32_t)key[3] << 24));
}

static void op_share(int fixed, void *ctx) {
	uint32_t s[2];
	uint32_t v = fixed ? 0u : (uint32_t)rand();

	(void)ctx;
	s[1] = (uint32_t)rand();
	s[0] = v ^ s[1];
	MP_CRYPTO_MASK_PROBE(s[0]);
	mp_crypto_wipe(s, sizeof(s));
}

static void op_enc(int fixed, void *ctx) {
	mp_crypto_camellia_t cam;
	uint8_t key[16], pt[16], ct[16];
	unsigned int i;

	(void)ctx;
	fill_key(fixed, key);
	for(i = 0; i < 16u; i++)
		pt[i] = (uint8_t)rand();
	if(mp_crypto_camellia_init(&cam, key, 16) != TRUE)
		return;
	mp_crypto_camellia_update_block(&cam, pt, 16, ct);
	mp_crypto_camellia_free(&cam);
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(ct, sizeof(ct));
}

static void op_enc256(int fixed, void *ctx) {
	mp_crypto_camellia_t cam;
	uint8_t key[32], pt[16], ct[16];
	unsigned int i;

	(void)ctx;
	if(fixed) {
		memcpy(key, fixed_key, 16);
		memset(key + 16, 0, 16);
	}
	else {
		for(i = 0; i < 32u; i++)
			key[i] = (uint8_t)rand();
	}
	for(i = 0; i < 16u; i++)
		pt[i] = (uint8_t)rand();
	if(mp_crypto_camellia_init(&cam, key, 32) != TRUE)
		return;
	mp_crypto_camellia_update_block(&cam, pt, 16, ct);
	mp_crypto_camellia_free(&cam);
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(ct, sizeof(ct));
}

static void op_dec(int fixed, void *ctx) {
	mp_crypto_camellia_t cam;
	uint8_t key[16], ct[16], pt[16];
	unsigned int i;

	(void)ctx;
	fill_key(fixed, key);
	for(i = 0; i < 16u; i++)
		ct[i] = (uint8_t)rand();
	if(mp_crypto_camellia_init(&cam, key, 16) != TRUE)
		return;
	mp_crypto_camellia_update_block_inv(&cam, ct, 16, pt);
	mp_crypto_camellia_free(&cam);
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(pt, sizeof(pt));
}

static int run(const char *name, tvla_op_t op, int expect, unsigned int traces) {
	int got = tvla_check(name, op, NULL, traces);

	if(got == expect)
		return(0);
	fprintf(stderr, "tvla: %s returned %d, expected %d\n", name, got, expect);
	return(1);
}

int main(void) {
	int rc;

	srand(1);
	rc = run("camellia-open", op_open, 1, 500);
	rc |= run("camellia-share", op_share, 0, 500);
	rc |= run("camellia-128", op_enc, 0, 400);
	rc |= run("camellia-128-dec", op_dec, 0, 200);
	rc |= run("camellia-256", op_enc256, 0, 80);
	return(rc ? 1 : 0);
}
