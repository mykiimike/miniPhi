/* Host leakage test for masked KMAC. Not linked into the firmware.
 * The key is fixed versus random. The message is public and fresh in both
 * classes. control-unmasked probes an opened word (expect a difference).
 * control-share probes one share (expect none). KMAC probes one share
 * inside the implementation.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#ifndef MP_CRYPTO_MASK_TVLA
#define MP_CRYPTO_MASK_TVLA 1
#endif

#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_MAC_KMAC
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include <crypto/shake.h>
#include <crypto/kmac.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../../../hash/shake/shake.c"
#include "../kmac.c"

static uint32_t host_rng = 0xC0FFEE01u;

static uint32_t rnd32(void) {
	uint32_t x = host_rng;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	host_rng = x;
	return(x);
}

static void rnd_bytes(uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)rnd32();
}

static void op_keyed(int fixed, void *ctx) {
	const uint8_t *fixed_key = ctx;
	uint8_t key[32], msg[16], tag[32];
	mp_crypto_kmac_t c;

	if(fixed)
		memcpy(key, fixed_key, 32);
	else
		rnd_bytes(key, 32);
	rnd_bytes(msg, 16);
	if(mp_crypto_kmac128_init(&c, key, 32, NULL, 0) == TRUE) {
		mp_crypto_kmac_update(&c, msg, 16);
		mp_crypto_kmac_final(&c, tag, 32);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(tag, sizeof(tag));
}

static void op_shares(int fixed, void *ctx) {
	const uint8_t *fixed_key = ctx;
	uint8_t key[32], msg[16], d0[32], d1[32];
	mp_crypto_kmac_t c;

	if(fixed)
		memcpy(key, fixed_key, 32);
	else
		rnd_bytes(key, 32);
	rnd_bytes(msg, 16);
	if(mp_crypto_kmac128_init(&c, key, 32, NULL, 0) == TRUE) {
		mp_crypto_kmac_update(&c, msg, 16);
		mp_crypto_kmac_final_shares(&c, d0, d1, 32);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
}

/* Fixed secret is 0 (Hamming weight 0, not the 32-bit mean of 16). */
static void op_unmasked(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint32_t s = fixed ? 0u : rnd32();
	uint32_t r, x0, x1;

	(void)ctx;
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	r = mp_crypto_mask_word(&rng);
	x0 = r;
	x1 = s ^ r;
	mp_crypto_mask_tvla_probe(x0 ^ x1);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(&s, sizeof(s));
	mp_crypto_wipe(&x0, sizeof(x0));
	mp_crypto_wipe(&x1, sizeof(x1));
}

static void op_share(int fixed, void *ctx) {
	mp_crypto_mask_rng_t rng;
	uint32_t s = fixed ? 0u : rnd32();
	uint32_t r, x0;

	(void)ctx;
	if(mp_crypto_mask_start(&rng) != TRUE)
		return;
	r = mp_crypto_mask_word(&rng);
	x0 = r;
	r ^= s;
	mp_crypto_mask_tvla_probe(x0);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(&s, sizeof(s));
	mp_crypto_wipe(&r, sizeof(r));
	mp_crypto_wipe(&x0, sizeof(x0));
}

static int run(const char *name, tvla_op_t op, void *ctx, unsigned int traces, int expect) {
	int got = tvla_check(name, op, ctx, traces);

	if(got == expect)
		return(0);
	fprintf(stderr, "tvla: %s returned %d, expected %d\n", name, got, expect);
	return(1);
}

int main(void) {
	uint8_t key[32];
	int rc = 0;

	memset(key, 0, sizeof(key));
	rc |= run("control-unmasked", op_unmasked, NULL, 200, 1);
	rc |= run("control-share", op_share, NULL, 200, 0);
	rc |= run("kmac-key", op_keyed, key, 40, 0);
	rc |= run("kmac-shares", op_shares, key, 40, 0);
	mp_crypto_wipe(key, sizeof(key));
	return(rc);
}
