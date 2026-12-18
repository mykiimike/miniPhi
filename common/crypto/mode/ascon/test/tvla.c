/* Host leakage of Ascon-AEAD128. Not linked into the firmware.
 * fixed is an all-zero key (Hamming weight 0). The random class draws the
 * key from rand. Nonce, associated data and plaintext are fresh in both
 * classes. Masks come from the AEAD call, not from these inputs.
 * The two controls are one opened word (must fail) and one share (must pass).
 * Ciphertext and tag are not probed. */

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
#define SUPPORT_COMMON_CRYPTO_MODE_ASCON
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include "../ascon_aead.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../permutation/ascon/asconp.c"
#include "../ascon_aead.c"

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

static void op_enc(int fixed, void *ctx) {
	uint8_t key[16], nonce[16], aad[8], pt[16], ct[16], tag[16];
	unsigned int i;

	(void)ctx;
	for(i = 0; i < 16u; i++) {
		key[i] = fixed ? 0 : (uint8_t)rand();
		nonce[i] = (uint8_t)rand();
		pt[i] = (uint8_t)rand();
	}
	for(i = 0; i < sizeof(aad); i++)
		aad[i] = (uint8_t)rand();
	mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, aad, sizeof(aad), pt, sizeof(pt), ct, tag, 16);
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(ct, sizeof(ct));
	mp_crypto_wipe(tag, sizeof(tag));
}

static void op_enc_part(int fixed, void *ctx) {
	uint8_t key[16], nonce[16], aad[3], pt[7], ct[7], tag[5];
	unsigned int i;

	(void)ctx;
	for(i = 0; i < 16u; i++) {
		key[i] = fixed ? 0 : (uint8_t)rand();
		nonce[i] = (uint8_t)rand();
	}
	for(i = 0; i < sizeof(aad); i++)
		aad[i] = (uint8_t)rand();
	for(i = 0; i < sizeof(pt); i++)
		pt[i] = (uint8_t)rand();
	mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, aad, sizeof(aad), pt, sizeof(pt), ct, tag, sizeof(tag));
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(ct, sizeof(ct));
	mp_crypto_wipe(tag, sizeof(tag));
}

static void op_enc_pt(int fixed, void *ctx) {
	uint8_t key[16], nonce[16], aad[3], pt[23], ct[23], tag[5];
	unsigned int i;

	(void)ctx;
	for(i = 0; i < sizeof(key); i++) {
		key[i] = (uint8_t)rand();
		nonce[i] = (uint8_t)rand();
	}
	for(i = 0; i < sizeof(aad); i++)
		aad[i] = (uint8_t)rand();
	for(i = 0; i < sizeof(pt); i++)
		pt[i] = fixed ? 0 : (uint8_t)rand();
	mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, aad, sizeof(aad), pt, sizeof(pt), ct, tag, sizeof(tag));
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(pt, sizeof(pt));
}

static void op_dec_bad(int fixed, void *ctx) {
	uint8_t key[16], nonce[16], aad[3], ct[7], tag[5], pt[7];
	unsigned int i;

	(void)ctx;
	for(i = 0; i < 16u; i++) {
		key[i] = fixed ? 0 : (uint8_t)rand();
		nonce[i] = (uint8_t)rand();
	}
	for(i = 0; i < sizeof(aad); i++)
		aad[i] = (uint8_t)rand();
	for(i = 0; i < sizeof(ct); i++)
		ct[i] = (uint8_t)rand();
	for(i = 0; i < sizeof(tag); i++)
		tag[i] = (uint8_t)rand();
	memset(pt, 0xa5, sizeof(pt));
	mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, aad, sizeof(aad), ct, sizeof(ct), tag, sizeof(tag), pt);
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(pt, sizeof(pt));
}

static void op_dec_ok(int fixed, void *ctx) {
	uint8_t key[16], nonce[16], aad[3], pt[7], ct[7], tag[5], back[7];
	unsigned int i;

	(void)ctx;
	for(i = 0; i < 16u; i++) {
		key[i] = fixed ? 0 : (uint8_t)rand();
		nonce[i] = (uint8_t)rand();
	}
	for(i = 0; i < sizeof(aad); i++)
		aad[i] = (uint8_t)rand();
	for(i = 0; i < sizeof(pt); i++)
		pt[i] = (uint8_t)rand();
	mp_crypto_ascon_aead128_encrypt(key, 16, nonce, 16, aad, sizeof(aad), pt, sizeof(pt), ct, tag, sizeof(tag));
	mp_crypto_ascon_aead128_decrypt(key, 16, nonce, 16, aad, sizeof(aad), ct, sizeof(ct), tag, sizeof(tag), back);
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(ct, sizeof(ct));
	mp_crypto_wipe(tag, sizeof(tag));
	mp_crypto_wipe(back, sizeof(back));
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
	rc = run("ascon-aead-open", op_open, 1, 1500);
	rc |= run("ascon-aead-share", op_share, 0, 1500);
	rc |= run("ascon-aead-enc", op_enc, 0, 200);
	rc |= run("ascon-aead-part", op_enc_part, 0, 100);
	rc |= run("ascon-aead-bad", op_dec_bad, 0, 100);
	rc |= run("ascon-aead-verify", op_dec_ok, 0, 100);
	rc |= run("ascon-aead-pt", op_enc_pt, 0, 200);
	return(rc);
}
