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

/* Host leakage harness for MP_CRYPTO_MASK_TVLA. Include once, after <mp.h>,
 * in a test built with -DMP_CRYPTO_SCA=1 -DMP_CRYPTO_MASK_TVLA.
 *
 * Each probe records two samples: the Hamming weight of the word, and the
 * Hamming distance to the previous probe in the same run (0 before the
 * first). Welch's t is kept online, one mean and one second moment per
 * class, so the memory follows the number of samples. The runs are split
 * into two halves. A sample fails only when |t| > 4.5 in both. Traces of
 * different lengths are cut to the shortest. The fixed/random class is
 * drawn here, from a host xorshift, not from the mask generator.
 *
 * This header defines functions. One test file includes it.
 */

#ifndef _MP_TVLA_H
#define _MP_TVLA_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*tvla_op_t)(int fixed, void *ctx);

#define TVLA_T 4.5

typedef struct {
	double mean;
	double m2;
	uint64_t n;
} tvla_acc_t;

typedef struct {
	/* [half][class], class 1 = fixed */
	tvla_acc_t acc[2][2];
} tvla_point_t;

static tvla_point_t *tvla_pts;
static unsigned int tvla_alloc;
static unsigned int tvla_limit = 1u << 20;
static unsigned int tvla_index;
static unsigned int tvla_half;
static unsigned int tvla_cls;
static unsigned int tvla_active;
static unsigned int tvla_oom;
static uint32_t tvla_prev;
static uint64_t tvla_rng = 0x9E3779B97F4A7C15ull;

static uint64_t tvla_prng(void) {
	uint64_t x = tvla_rng;

	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;
	tvla_rng = x;
	return(x);
}

static unsigned int tvla_pop(uint32_t v) {
	v = v - ((v >> 1) & 0x55555555u);
	v = (v & 0x33333333u) + ((v >> 2) & 0x33333333u);
	v = (v + (v >> 4)) & 0x0F0F0F0Fu;
	v = v + (v >> 8);
	v = v + (v >> 16);
	return(v & 0x3Fu);
}

static unsigned int tvla_max_points(void) {
	const char *env = getenv("TVLA_MAX_POINTS");
	char *end;
	unsigned long n;
	unsigned int cap;

	cap = (unsigned int)((size_t)-1 / sizeof(tvla_point_t));
	if(cap > (1u << 28))
		cap = 1u << 28;
	if(!env || !env[0])
		return(1u << 20);
	n = strtoul(env, &end, 10);
	if(end == env || *end != '\0')
		return(1u << 20);
	if(n > cap)
		return(cap);
	return((unsigned int)n);
}

static int tvla_grow(unsigned int need) {
	unsigned int n = tvla_alloc ? tvla_alloc : 64u;
	tvla_point_t *p;

	if(need > tvla_limit)
		need = tvla_limit;
	if(!need)
		return(0);
	while(n < need) {
		if(n > tvla_limit / 2u)
			n = tvla_limit;
		else
			n *= 2u;
	}
	if(n > tvla_limit)
		n = tvla_limit;
	p = realloc(tvla_pts, (size_t)n * sizeof(*p));
	if(!p)
		return(0);
	memset((char *)p + (size_t)tvla_alloc * sizeof(*p), 0, (size_t)(n - tvla_alloc) * sizeof(*p));
	tvla_pts = p;
	tvla_alloc = n;
	return(1);
}

static void tvla_push(tvla_acc_t *a, double x) {
	double d;

	a->n++;
	d = x - a->mean;
	a->mean += d / (double)a->n;
	a->m2 += d * (x - a->mean);
}

static void tvla_sample(unsigned int s) {
	if(tvla_oom || tvla_index >= tvla_limit)
		return;
	if(tvla_index >= tvla_alloc && !tvla_grow(tvla_index + 1u)) {
		tvla_oom = 1;
		return;
	}
	tvla_push(&tvla_pts[tvla_index].acc[tvla_half][tvla_cls], (double)s);
	tvla_index++;
}

/* mask.h declares this when MP_CRYPTO_MASK_TVLA is set. One sample is the
 * weight of v, the next is the distance to the previous probed word. */
void mp_crypto_mask_tvla_probe(uint32_t v) {
	unsigned int hw, hd;

	if(!tvla_active)
		return;
	hw = tvla_pop(v);
	hd = tvla_pop(v ^ tvla_prev);
	tvla_prev = v;
	tvla_sample(hw);
	tvla_sample(hd);
}

static double tvla_welch(const tvla_acc_t *a, const tvla_acc_t *b) {
	double v0, v1, s;

	if(a->n < 2 || b->n < 2)
		return(0);
	v0 = a->m2 / (double)(a->n - 1);
	v1 = b->m2 / (double)(b->n - 1);
	if(v0 < 0)
		v0 = 0;
	if(v1 < 0)
		v1 = 0;
	/* both classes constant: a mean gap is a leak, not a zero t */
	if(v0 + v1 == 0)
		return(a->mean == b->mean ? 0 : (a->mean > b->mean ? INFINITY : -INFINITY));
	s = sqrt(v0 / (double)a->n + v1 / (double)b->n);
	if(s == 0)
		return(0);
	return((a->mean - b->mean) / s);
}

/**
 * @brief Fixed-vs-random Welch t-test over the probes of op
 * @param[in] name Printed on the result line
 * @param[in] op One run. fixed is 1 or 0, chosen here
 * @param[in] ctx Passed through to op
 * @param[in] traces Number of runs
 * @return 0 when no sample fails both halves, 1 otherwise
 */
int tvla_check(const char *name, tvla_op_t op, void *ctx, unsigned int traces) {
	unsigned int i, shortest, half;
	double max0 = 0, max1 = 0;
	int fail = 0;

	if(!name)
		name = "?";
	tvla_limit = tvla_max_points();
	free(tvla_pts);
	tvla_pts = NULL;
	tvla_alloc = 0;
	tvla_oom = 0;
	shortest = ~0u;
	half = traces / 2u;
	if(!op) {
		printf("tvla %s traces %u points 0 |t| 0.00 0.00 FAIL\n", name, traces);
		return(1);
	}
	for(i = 0; i < traces; i++) {
		tvla_cls = (unsigned int)(tvla_prng() & 1ull);
		tvla_half = i < half ? 0u : 1u;
		tvla_prev = 0;
		tvla_index = 0;
		tvla_active = 1;
		op((int)tvla_cls, ctx);
		tvla_active = 0;
		if(tvla_index < shortest)
			shortest = tvla_index;
	}
	if(shortest == ~0u)
		shortest = 0;
	for(i = 0; i < shortest; i++) {
		double t0 = fabs(tvla_welch(&tvla_pts[i].acc[0][0], &tvla_pts[i].acc[0][1]));
		double t1 = fabs(tvla_welch(&tvla_pts[i].acc[1][0], &tvla_pts[i].acc[1][1]));

		if(t0 > max0)
			max0 = t0;
		if(t1 > max1)
			max1 = t1;
		if(t0 > TVLA_T && t1 > TVLA_T)
			fail = 1;
	}
	if(tvla_oom)
		fail = 1;
	printf("tvla %s traces %u points %u |t| %.2f %.2f %s\n",
		name, traces, shortest, max0, max1, fail ? "FAIL" : "pass");
	free(tvla_pts);
	tvla_pts = NULL;
	tvla_alloc = 0;
	return(fail ? 1 : 0);
}

#endif
