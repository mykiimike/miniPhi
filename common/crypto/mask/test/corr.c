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

/* Operands that share one mask. The adder probes the propagate share
 * before any and(), so the first recorded word is that share: it must
 * not be the unmasked x ^ y. No later probe may be that word or the
 * unmasked sum more often than a uniform 32-bit draw. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#define MP_CRYPTO_MASK_TVLA 1
#include <mp.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#define REC_MAX 128u
#define TRIALS 4096u

static uint32_t rec[REC_MAX];
static unsigned int rec_n;
static int rec_on;
static int rec_over;

void mp_crypto_mask_tvla_probe(uint32_t v) {
	if(!rec_on)
		return;
	if(rec_n >= REC_MAX) {
		rec_over = 1;
		return;
	}
	rec[rec_n++] = v;
}

static int fail(const char *what) {
	fprintf(stderr, "mask corr: %s\n", what);
	return(1);
}

static void arm(void) {
	rec_n = 0;
	rec_over = 0;
	rec_on = 1;
}

static void disarm(void) {
	rec_on = 0;
}

int main(void) {
	mp_crypto_mask_rng_t rng;
	unsigned int i, k, probes, p_bad, xor_hits, sum_hits;
	unsigned int p64_bad, half_hits, sum64_hits, probes64;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(fail("start"));
	probes = 0;
	p_bad = 0;
	xor_hits = 0;
	sum_hits = 0;
	for(i = 0; i < TRIALS; i++) {
		uint32_t a[2], b[2], z[2];
		uint32_t va = mp_crypto_mask_word(&rng);
		uint32_t vb = (i & 7u) == 0u ? va : mp_crypto_mask_word(&rng);
		uint32_t m = mp_crypto_mask_word(&rng);
		uint32_t xv = va ^ vb;
		uint32_t sm = (uint32_t)(va + vb);
		unsigned int n0;

		a[0] = va ^ m;
		a[1] = m;
		b[0] = vb ^ m;
		b[1] = m;
		arm();
		mp_crypto_mask_add(&rng, z, a, b);
		disarm();
		if(rec_over)
			return(fail("probe overflow"));
		if(!rec_n)
			return(fail("add probe missing"));
		if(i == 0)
			probes = rec_n;
		else if(rec_n != probes)
			return(fail("add probe count"));
		if((z[0] ^ z[1]) != sm)
			return(fail("add value"));
		/* the propagate share is probed before the and chain */
		if(rec[0] == xv)
			p_bad++;
		n0 = rec_n;
		for(k = 0; k < n0; k++) {
			if(rec[k] == xv)
				xor_hits++;
			if(rec[k] == sm)
				sum_hits++;
		}
		mp_crypto_wipe(a, sizeof(a));
		mp_crypto_wipe(b, sizeof(b));
		mp_crypto_wipe(z, sizeof(z));
	}
	printf("mask corr add trials %u probes %u p_bad %u xor_hits %u sum_hits %u\n",
		TRIALS, probes, p_bad, xor_hits, sum_hits);
	if(p_bad)
		return(fail("p share equals a^b"));
	/* N * probes / 2^32 is far below 1; a handful would already be the unmasked word */
	if(xor_hits > 3u || sum_hits > 3u)
		return(fail("probe hit"));

	p64_bad = 0;
	half_hits = 0;
	sum64_hits = 0;
	probes64 = 0;
	for(i = 0; i < TRIALS; i++) {
		uint64_t a[2], b[2], z[2];
		uint64_t va = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);
		uint64_t vb = (i & 7u) == 0u ? va : (((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng));
		uint64_t m = ((uint64_t)mp_crypto_mask_word(&rng) << 32) | mp_crypto_mask_word(&rng);
		uint64_t xv = va ^ vb;
		uint64_t sm = va + vb;
		uint32_t lo = (uint32_t)xv;
		uint32_t hi = (uint32_t)(xv >> 32);

		a[0] = va ^ m;
		a[1] = m;
		b[0] = vb ^ m;
		b[1] = m;
		arm();
		mp_crypto_mask_add64(&rng, z, a, b);
		disarm();
		if(rec_over)
			return(fail("add64 probe overflow"));
		if(rec_n < 2u)
			return(fail("add64 probe missing"));
		if(i == 0)
			probes64 = rec_n;
		else if(rec_n != probes64)
			return(fail("add64 probe count"));
		if((z[0] ^ z[1]) != sm)
			return(fail("add64 value"));
		if(rec[0] == lo || rec[1] == hi)
			p64_bad++;
		for(k = 0; k < rec_n; k++) {
			if(rec[k] == lo || rec[k] == hi)
				half_hits++;
			if(rec[k] == (uint32_t)sm || rec[k] == (uint32_t)(sm >> 32))
				sum64_hits++;
		}
		mp_crypto_wipe(a, sizeof(a));
		mp_crypto_wipe(b, sizeof(b));
		mp_crypto_wipe(z, sizeof(z));
	}
	printf("mask corr add64 trials %u probes %u p_bad %u half_hits %u sum_hits %u\n",
		TRIALS, probes64, p64_bad, half_hits, sum64_hits);
	if(p64_bad)
		return(fail("p64 share equals a^b"));
	if(half_hits > 3u || sum64_hits > 3u)
		return(fail("add64 probe hit"));
	mp_crypto_mask_stop(&rng);
	printf("mask corr ok\n");
	return(0);
}
