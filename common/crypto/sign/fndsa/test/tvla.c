/* Host leakage test. Not linked into the firmware.
 * FN-DSA-512 share refresh and masked absorb of a short secret.
 * A full signature is far past the trace budget, so this program
 * refreshes 16 coefficients and absorbs 32 secret bytes. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_BN
#define SUPPORT_COMMON_CRYPTO_SIGN_FNDSA
#define MP_CRYPTO_FNDSA_LEVEL 1
#define MP_CRYPTO_FNDSA_DETERMINISTIC
#include <mp.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/fndsa.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../../../bn/bn.c"
#include "../codec.c"
#include "../common.c"
#include "../fft.c"
#include "../fpr.c"
#include "../keygen.c"
#include "../rng.c"
#include "../sign.c"
#include "../vrfy.c"
#include "../fndsa.c"

static uint32_t tvla_rand(void) {
	static uint32_t x = 0xC0FFEEu;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return(x);
}

static void op(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_keccak_t mk;
	uint16_t s0[16], s1[16];
	uint8_t secret[32], sh0[32], sh1[32], out0[32], out1[32];
	unsigned int i;
	volatile uint32_t sink = 0;

	(void)ctx;
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	for(i = 0; i < 16; i++) {
		int16_t c = fixed ? (int16_t)(i - 8) : (int16_t)((tvla_rand() % 17u) - 8u);
		uint16_t r = (uint16_t)mp_crypto_mask_word(&rng);

		s0[i] = r;
		s1[i] = (uint16_t)((uint16_t)c - r);
	}
	for(i = 0; i < 16; i++) {
		uint16_t r = (uint16_t)mp_crypto_mask_word(&rng);

		s0[i] = (uint16_t)(s0[i] + r);
		s1[i] = (uint16_t)(s1[i] - r);
		MP_CRYPTO_MASK_PROBE((uint32_t)s0[i]);
	}
	for(i = 0; i < 32; i++)
		secret[i] = fixed ? (uint8_t)(0xA0u + i) : (uint8_t)tvla_rand();
	mp_crypto_mask_fill(&rng, sh1, sizeof(sh1));
	for(i = 0; i < 32; i++)
		sh0[i] = (uint8_t)(secret[i] ^ sh1[i]);
	mp_crypto_mask_keccak_init(&mk, 136, 0x1F);
	mp_crypto_mask_keccak_absorb(&mk, &rng, sh0, sh1, sizeof(sh0));
	mp_crypto_mask_keccak_squeeze(&mk, &rng, out0, out1, sizeof(out0));
	MP_CRYPTO_MASK_PROBE(out0[0]);
	sink ^= out0[0] ^ out1[0];
	mp_crypto_mask_keccak_wipe(&mk);
	mp_crypto_mask_stop(&rng);
	(void)sink;
}

static void leak(int fixed, void *ctx) {
	unsigned int i;
	volatile uint32_t sink = 0;

	(void)ctx;
	for(i = 0; i < 16; i++) {
		uint32_t v = fixed ? 0x11111111u : tvla_rand();

		MP_CRYPTO_MASK_PROBE(v);
		sink ^= v;
	}
	(void)sink;
}

static void oneshare(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	unsigned int i;
	volatile uint32_t sink = 0;

	(void)ctx;
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	for(i = 0; i < 16; i++) {
		uint32_t secret = fixed ? 0xA5A5A5A5u : tvla_rand();
		uint32_t share = secret ^ mp_crypto_mask_word(&rng);

		MP_CRYPTO_MASK_PROBE(share);
		sink ^= share;
	}
	mp_crypto_mask_stop(&rng);
	(void)sink;
}

int main(void) {
	if(tvla_check("fndsa leak", leak, NULL, 200) != 1)
		return(1);
	if(tvla_check("fndsa one share", oneshare, NULL, 200) != 0)
		return(1);
	return(tvla_check("fndsa refresh", op, NULL, 200));
}
