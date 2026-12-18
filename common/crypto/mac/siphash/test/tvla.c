/* Host leakage test for masked SipHash-2-4. Not linked into the firmware.
 * The key is fixed versus random. The message is public and fresh in both
 * classes. control-unmasked probes an opened word (expect a difference).
 * control-share probes one share (expect none). The MAC probes are one
 * share inside the implementation.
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

#define SUPPORT_COMMON_CRYPTO_MAC_SIPHASH
#define SUPPORT_COMMON_CRYPTO_CT
#include <mp.h>
#include <tvla.h>
#include "../siphash.h"

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include "../siphash.c"

static uint32_t host_rng = 0xA5A5F00Du;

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
	uint8_t key[16], msg[16], tag[8];
	mp_crypto_siphash_t c;

	if(fixed)
		memcpy(key, fixed_key, 16);
	else
		rnd_bytes(key, 16);
	rnd_bytes(msg, 16);
	if(mp_crypto_siphash_init(&c, key, 16) == TRUE) {
		if(mp_crypto_siphash_update(&c, msg, 16) == TRUE)
			mp_crypto_siphash_final(&c, tag);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(tag, sizeof(tag));
}

static void op_shares(int fixed, void *ctx) {
	const uint8_t *fixed_key = ctx;
	uint8_t key[16], k0[16], k1[16];
	uint8_t msg[16], m0[16], m1[16];
	uint8_t d0[8], d1[8];
	mp_crypto_siphash_t c;
	unsigned int i;

	if(fixed)
		memcpy(key, fixed_key, 16);
	else
		rnd_bytes(key, 16);
	rnd_bytes(k1, 16);
	rnd_bytes(msg, 16);
	rnd_bytes(m1, 16);
	for(i = 0; i < 16u; i++) {
		k0[i] = (uint8_t)(key[i] ^ k1[i]);
		m0[i] = (uint8_t)(msg[i] ^ m1[i]);
	}
	if(mp_crypto_siphash_init_shares(&c, k0, k1, 16) == TRUE) {
		if(mp_crypto_siphash_update_shares(&c, m0, m1, 16) == TRUE)
			mp_crypto_siphash_final_shares(&c, d0, d1);
	}
	mp_crypto_wipe(key, sizeof(key));
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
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
	uint8_t key[16];
	int rc = 0;

	memset(key, 0, sizeof(key));
	rc |= run("control-unmasked", op_unmasked, NULL, 200, 1);
	rc |= run("control-share", op_share, NULL, 200, 0);
	rc |= run("siphash-key", op_keyed, key, 200, 0);
	rc |= run("siphash-shares", op_shares, key, 200, 0);
	mp_crypto_wipe(key, sizeof(key));
	return(rc);
}
