/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * miniPhi - RTOS                                                          *
 * Copyright (C) 2026  Michael VERGOZ                                      *
 *                                                                         *
 * This program is free software; you can redistribute it and/or modify    *
 * it under the terms of the GNU General Public License as published by    *
 * the Free Software Foundation; either version 3 of the License, or       *
 * (at your option) any later version.                                     *
 *                                                                         *
 * This program is distributed in the hope that it will be useful,         *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 * GNU General Public License for more details.                            *
 *                                                                         *
 * You should have received a copy of the GNU General Public License       *
 * along with this program; if not, write to the Free Software Foundation, *
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Fixed-vs-random leakage test of the mask gadgets. The secret is the
 * unmasked input; shares are new on every run. The two controls prove the
 * harness: the XOR of the two shares must be reported, one share must not.
 * refresh() does not probe, so this test probes one output share of it.
 */

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#include <mp.h>
#include <tvla.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#define TVLA_N 2000u

static mp_crypto_mask_rng_t gen;
static uint64_t host_rng = 0xA5A5F00D12345678ull;

static uint32_t rnd32(void) {
	host_rng ^= host_rng << 13;
	host_rng ^= host_rng >> 7;
	host_rng ^= host_rng << 17;
	return((uint32_t)(host_rng >> 32));
}

static uint64_t rnd64(void) {
	return(((uint64_t)rnd32() << 32) | rnd32());
}

static uint32_t secret32(int fixed) {
	return(fixed ? 0u : rnd32());
}

static uint32_t secret_q(int fixed, uint32_t q) {
	uint32_t m, v;

	if(fixed)
		return(0);
	m = q - 1u;
	m |= m >> 1;
	m |= m >> 2;
	m |= m >> 4;
	m |= m >> 8;
	m |= m >> 16;
	do
		v = rnd32() & m;
	while(v >= q);
	return(v);
}

static uint32_t mask_q(uint32_t q) {
	uint32_t m, w;

	m = q - 1u;
	m |= m >> 1;
	m |= m >> 2;
	m |= m >> 4;
	m |= m >> 8;
	m |= m >> 16;
	do
		w = mp_crypto_mask_word(&gen) & m;
	while(w >= q);
	return(w);
}

static void split_bool(uint32_t x[2], uint32_t v) {
	x[1] = mp_crypto_mask_word(&gen);
	x[0] = v ^ x[1];
}

static void split_bool64(uint64_t x[2], uint64_t v) {
	x[1] = ((uint64_t)mp_crypto_mask_word(&gen) << 32) | mp_crypto_mask_word(&gen);
	x[0] = v ^ x[1];
}

static void split_arith(uint32_t x[2], uint32_t v, unsigned int k) {
	uint32_t m = k >= 32 ? 0xFFFFFFFFu : ((1u << k) - 1u);
	uint32_t r = mp_crypto_mask_word(&gen) & m;

	x[1] = r;
	x[0] = (v - r) & m;
}

static void split_q(uint32_t x[2], uint32_t v, uint32_t q) {
	uint32_t r = mask_q(q);
	uint32_t s = v + q - r;

	x[1] = r;
	x[0] = s >= q ? s - q : s;
}

static void op_and(int fixed, void *ctx) {
	uint32_t a[2], b[2], z[2];
	uint32_t va = secret32(fixed);
	uint32_t vb = fixed ? 0xFFFFFFFFu : rnd32();

	(void)ctx;
	split_bool(a, va);
	split_bool(b, vb);
	mp_crypto_mask_and(&gen, z, a, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

static void op_add(int fixed, void *ctx) {
	uint32_t a[2], b[2], z[2];
	uint32_t va = secret32(fixed);
	uint32_t vb = fixed ? 0xFFFFFFFFu : rnd32();

	(void)ctx;
	split_bool(a, va);
	split_bool(b, vb);
	mp_crypto_mask_add(&gen, z, a, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

/* Same mask on x and y. Fixed class is 0 + all-ones, weight 32. */
static void op_add_corr(int fixed, void *ctx) {
	uint32_t a[2], b[2], z[2];
	uint32_t va = fixed ? 0u : rnd32();
	uint32_t vb = fixed ? 0xFFFFFFFFu : rnd32();
	uint32_t m = mp_crypto_mask_word(&gen);

	(void)ctx;
	a[1] = m;
	b[1] = m;
	a[0] = va ^ m;
	b[0] = vb ^ m;
	mp_crypto_mask_add(&gen, z, a, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

static void op_sub(int fixed, void *ctx) {
	uint32_t a[2], b[2], z[2];
	uint32_t va = secret32(fixed);
	uint32_t vb = fixed ? 0xFFFFFFFFu : rnd32();

	(void)ctx;
	split_bool(a, va);
	split_bool(b, vb);
	mp_crypto_mask_sub(&gen, z, a, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

static void op_and64(int fixed, void *ctx) {
	uint64_t a[2], b[2], z[2];
	uint64_t va = fixed ? 0ull : rnd64();
	uint64_t vb = fixed ? ~0ull : rnd64();

	(void)ctx;
	split_bool64(a, va);
	split_bool64(b, vb);
	mp_crypto_mask_and64(&gen, z, a, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

static void op_add64(int fixed, void *ctx) {
	uint64_t a[2], b[2], z[2];
	uint64_t va = fixed ? 0ull : rnd64();
	uint64_t vb = fixed ? ~0ull : rnd64();

	(void)ctx;
	split_bool64(a, va);
	split_bool64(b, vb);
	mp_crypto_mask_add64(&gen, z, a, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

static void op_a2b(int fixed, void *ctx) {
	unsigned int k = *(const unsigned int *)ctx;
	uint32_t m = k >= 32 ? 0xFFFFFFFFu : ((1u << k) - 1u);
	uint32_t x[2], v = secret32(fixed) & m;

	split_arith(x, v, k);
	mp_crypto_mask_a2b(&gen, x, k);
	mp_crypto_wipe(x, sizeof(x));
}

static void op_b2a(int fixed, void *ctx) {
	unsigned int k = *(const unsigned int *)ctx;
	uint32_t m = k >= 32 ? 0xFFFFFFFFu : ((1u << k) - 1u);
	uint32_t x[2], v = secret32(fixed) & m;

	split_bool(x, v);
	x[0] &= m;
	x[1] &= m;
	mp_crypto_mask_b2a(&gen, x, k);
	mp_crypto_wipe(x, sizeof(x));
}

static void op_a2b_q(int fixed, void *ctx) {
	uint32_t q = *(const uint32_t *)ctx;
	uint32_t x[2], v = secret_q(fixed, q);

	split_q(x, v, q);
	mp_crypto_mask_a2b_q(&gen, x, q);
	mp_crypto_wipe(x, sizeof(x));
}

static void op_b2a_q(int fixed, void *ctx) {
	uint32_t q = *(const uint32_t *)ctx;
	uint32_t x[2], v = secret_q(fixed, q);

	split_bool(x, v);
	mp_crypto_mask_b2a_q(&gen, x, q);
	mp_crypto_wipe(x, sizeof(x));
}

static void op_refresh(int fixed, void *ctx) {
	uint32_t x[2], v = secret32(fixed);

	(void)ctx;
	split_bool(x, v);
	mp_crypto_mask_refresh(&gen, x);
	mp_crypto_mask_tvla_probe(x[0]);
	mp_crypto_wipe(x, sizeof(x));
}

/* bits, words, and which fixed secret: 0, or 2^bits-1 when ones is set.
 * 32*words >= bits+65. Random traces draw x < 2^bits. */
typedef struct {
	unsigned int bits;
	unsigned int words;
	int ones;
} wide_spec_t;

static uint32_t wide_keep(unsigned int bits, unsigned int j) {
	if(bits >= 32u * (j + 1u))
		return(0xFFFFFFFFu);
	if(bits <= 32u * j)
		return(0);
	return((1u << (bits - 32u * j)) - 1u);
}

/* Output words of both integer shares. The gadget already probes x0.
 * One share is finished before the other starts: the distance sample is
 * between words, and the xor of the two shares is not a word of x. */
static void op_b2a_wide(int fixed, void *ctx) {
	const wide_spec_t *spec = ctx;
	uint32_t x0[MP_CRYPTO_MASK_WIDE_MAX], x1[MP_CRYPTO_MASK_WIDE_MAX];
	unsigned int j;

	for(j = 0; j < spec->words; j++) {
		uint32_t keep = wide_keep(spec->bits, j);
		uint32_t v = fixed ? (spec->ones ? keep : 0u) : (rnd32() & keep);

		x1[j] = mp_crypto_mask_word(&gen);
		x0[j] = v ^ x1[j];
	}
	(void)mp_crypto_mask_b2a_wide(&gen, x0, x1, spec->bits, spec->words);
	for(j = 0; j < spec->words; j++)
		mp_crypto_mask_tvla_probe(x0[j]);
	for(j = 0; j < spec->words; j++)
		mp_crypto_mask_tvla_probe(x1[j]);
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
}

/* m[0] ^ m[1] is the mask, so only one share is probed. and() probes its
 * own intermediate. Fixed class is x = 0. */
static void op_zero_mask(int fixed, void *ctx) {
	uint32_t x[2], m[2];

	(void)ctx;
	split_bool(x, secret32(fixed));
	mp_crypto_mask_zero_mask(&gen, m, x);
	mp_crypto_mask_tvla_probe(m[0]);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(m, sizeof(m));
}

/* The permutation is drawn from the generator. The secret is only the
 * masked words visited in that order. */
static void op_shuffle(int fixed, void *ctx) {
	enum { N = 16 };
	uint16_t perm[N];
	uint32_t x[N][2];
	unsigned int i;

	(void)ctx;
	mp_crypto_mask_shuffle(&gen, perm, N);
	for(i = 0; i < N; i++)
		split_bool(x[i], secret32(fixed));
	for(i = 0; i < N; i++) {
		unsigned int j = perm[i];

		mp_crypto_mask_refresh(&gen, x[j]);
		mp_crypto_mask_tvla_probe(x[j][0]);
	}
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(perm, sizeof(perm));
}

static void op_or(int fixed, void *ctx) {
	uint32_t a[2], b[2], z[2];
	uint32_t va = secret32(fixed);
	uint32_t vb = fixed ? 0xFFFFFFFFu : rnd32();

	(void)ctx;
	split_bool(a, va);
	split_bool(b, vb);
	mp_crypto_mask_or(&gen, z, a, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

/* mask is a secret bit. Fixed class selects a = 0. */
static void op_select(int fixed, void *ctx) {
	uint32_t a[2], b[2], m[2], z[2];
	uint32_t bit = fixed ? 1u : (rnd32() & 1u);

	(void)ctx;
	split_bool(a, secret32(fixed));
	split_bool(b, rnd32());
	split_bool(m, bit ? 0xFFFFFFFFu : 0u);
	mp_crypto_mask_select(&gen, z, m, a, b);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(z, sizeof(z));
}

static void op_bit_mask(int fixed, void *ctx) {
	uint32_t a[2], m[2];
	uint32_t v = secret32(fixed);

	(void)ctx;
	split_bool(a, fixed ? 1u : v);
	mp_crypto_mask_bit_mask(&gen, m, a);
	mp_crypto_mask_tvla_probe(m[0]);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(m, sizeof(m));
}

static void op_msb(int fixed, void *ctx) {
	uint32_t a[2], m[2];

	(void)ctx;
	split_bool(a, secret32(fixed));
	mp_crypto_mask_msb(&gen, m, a);
	mp_crypto_mask_tvla_probe(m[0]);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(m, sizeof(m));
}

/* Fixed class is x == y == 0. */
static void op_eq_mask(int fixed, void *ctx) {
	uint32_t a[2], b[2], m[2];
	uint32_t va = secret32(fixed);
	uint32_t vb = fixed ? 0u : rnd32();

	(void)ctx;
	split_bool(a, va);
	split_bool(b, vb);
	mp_crypto_mask_eq_mask(&gen, m, a, b);
	mp_crypto_mask_tvla_probe(m[0]);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(m, sizeof(m));
}

static void op_nz_mask(int fixed, void *ctx) {
	uint32_t a[2], m[2];

	(void)ctx;
	split_bool(a, secret32(fixed));
	mp_crypto_mask_nz_mask(&gen, m, a);
	mp_crypto_mask_tvla_probe(m[0]);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(m, sizeof(m));
}

static void op_refresh_bytes(int fixed, void *ctx) {
	uint8_t a[16], b[16], v[16];
	unsigned int i;

	(void)ctx;
	for(i = 0; i < sizeof(v); i++)
		v[i] = fixed ? 0u : (uint8_t)rnd32();
	for(i = 0; i < sizeof(v); i++) {
		b[i] = (uint8_t)mp_crypto_mask_word(&gen);
		a[i] = (uint8_t)(v[i] ^ b[i]);
	}
	mp_crypto_mask_refresh_bytes(&gen, a, b, sizeof(v));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(v, sizeof(v));
}

/* Public multiplier 0x5. The secret is the multiplicand. */
static void op_mul_pub(int fixed, void *ctx) {
	uint32_t a[2], lo[2], hi[2];

	(void)ctx;
	split_bool(a, secret32(fixed));
	mp_crypto_mask_mul_pub(&gen, lo, hi, a, 0x5u);
	mp_crypto_mask_tvla_probe(lo[0]);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(lo, sizeof(lo));
	mp_crypto_wipe(hi, sizeof(hi));
}

static void op_mulhi(int fixed, void *ctx) {
	uint32_t a[2], hi[2];

	(void)ctx;
	split_bool(a, secret32(fixed));
	mp_crypto_mask_mulhi(&gen, hi, a, 0x5u);
	mp_crypto_mask_tvla_probe(hi[0]);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(hi, sizeof(hi));
}

/* n = 17669, mu = floor(2^32 / n), the HQC-1 pair. */
static void op_barrett(int fixed, void *ctx) {
	uint32_t a[2];

	(void)ctx;
	split_bool(a, secret32(fixed));
	mp_crypto_mask_barrett(&gen, a, a, 17669u, 243079u);
	mp_crypto_mask_tvla_probe(a[0]);
	mp_crypto_wipe(a, sizeof(a));
}

/* x0 ^ x1 is the secret. The harness has to flag it. */
static void op_unmasked(int fixed, void *ctx) {
	uint32_t x[2], v = secret32(fixed);

	(void)ctx;
	split_bool(x, v);
	mp_crypto_mask_tvla_probe(x[0] ^ x[1]);
	mp_crypto_wipe(x, sizeof(x));
}

/* one share is uniform, fixed secret or not */
static void op_share(int fixed, void *ctx) {
	uint32_t x[2], v = secret32(fixed);

	(void)ctx;
	split_bool(x, v);
	mp_crypto_mask_tvla_probe(x[0]);
	mp_crypto_wipe(x, sizeof(x));
}

static int run(const char *name, tvla_op_t op, void *ctx, int expect) {
	int got = tvla_check(name, op, ctx, TVLA_N);

	if(got == expect)
		return(0);
	fprintf(stderr, "tvla: %s returned %d, expected %d\n", name, got, expect);
	return(1);
}

int main(void) {
	static const unsigned int k32 = 32u;
	static const uint32_t q3329 = 3329u;
	static const uint32_t q8380417 = 8380417u;
	static const wide_spec_t wide256_0 = { 256u, 11u, 0 };
	static const wide_spec_t wide256_1 = { 256u, 11u, 1 };
	static const wide_spec_t wide512_0 = { 512u, 19u, 0 };
	static const wide_spec_t wide512_1 = { 512u, 19u, 1 };
	int rc = 0;

	if(mp_crypto_mask_start(&gen) != TRUE) {
		fprintf(stderr, "tvla: no entropy\n");
		return(1);
	}
	rc |= run("control-unmasked", op_unmasked, NULL, 1);
	rc |= run("control-share", op_share, NULL, 0);
	rc |= run("and", op_and, NULL, 0);
	rc |= run("add", op_add, NULL, 0);
	rc |= run("add-corr", op_add_corr, NULL, 0);
	rc |= run("sub", op_sub, NULL, 0);
	rc |= run("and64", op_and64, NULL, 0);
	rc |= run("add64", op_add64, NULL, 0);
	rc |= run("a2b", op_a2b, (void *)&k32, 0);
	rc |= run("b2a", op_b2a, (void *)&k32, 0);
	rc |= run("a2b_q-3329", op_a2b_q, (void *)&q3329, 0);
	rc |= run("a2b_q-8380417", op_a2b_q, (void *)&q8380417, 0);
	rc |= run("b2a_q-3329", op_b2a_q, (void *)&q3329, 0);
	rc |= run("b2a_q-8380417", op_b2a_q, (void *)&q8380417, 0);
	rc |= run("refresh", op_refresh, NULL, 0);
	rc |= run("b2a_wide-256-0", op_b2a_wide, (void *)&wide256_0, 0);
	rc |= run("b2a_wide-256-max", op_b2a_wide, (void *)&wide256_1, 0);
	rc |= run("b2a_wide-512-0", op_b2a_wide, (void *)&wide512_0, 0);
	rc |= run("b2a_wide-512-max", op_b2a_wide, (void *)&wide512_1, 0);
	rc |= run("zero_mask", op_zero_mask, NULL, 0);
	rc |= run("shuffle", op_shuffle, NULL, 0);
	rc |= run("or", op_or, NULL, 0);
	rc |= run("select", op_select, NULL, 0);
	rc |= run("bit_mask", op_bit_mask, NULL, 0);
	rc |= run("msb", op_msb, NULL, 0);
	rc |= run("eq_mask", op_eq_mask, NULL, 0);
	rc |= run("nz_mask", op_nz_mask, NULL, 0);
	rc |= run("refresh_bytes", op_refresh_bytes, NULL, 0);
	rc |= run("mul_pub", op_mul_pub, NULL, 0);
	rc |= run("mulhi", op_mulhi, NULL, 0);
	rc |= run("barrett", op_barrett, NULL, 0);
	mp_crypto_mask_stop(&gen);
	return(rc ? 1 : 0);
}
