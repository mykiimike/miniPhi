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

/* Host timing-leak harness after dudect (Reparaz, Balasch, Verbauwhede,
 * "Dude, is my code constant time?", DATE 2017). Two input classes, fixed
 * and random, interleaved at random; each sample is one call timed with the
 * host cycle counter; Welch's t over the raw samples and over samples below
 * a few percentiles. |t| above DUDECT_T flags a leak.
 *
 * This measures the host build on the host CPU. A clean result says
 * nothing about a Cortex-M or an ESP32: there, ctlint and inspection are
 * the evidence. A leak found here is real for the C code on this compiler. */

#ifndef _MP_DUDECT_H
#define _MP_DUDECT_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__x86_64__) || defined(__i386__)
#include <x86intrin.h>
static inline uint64_t dudect_ticks(void) {
	unsigned int aux;

	return(__rdtscp(&aux));
}
#else
static inline uint64_t dudect_ticks(void) {
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
	return((uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec);
}
#endif

#define DUDECT_T 4.5
#define DUDECT_CROPS 5

typedef struct {
	double mean[2];
	double m2[2];
	double n[2];
} dudect_welch_t;

typedef struct {
	const char *name;
	/* bytes of one input */
	unsigned int size;
	/* fill the input for class 0 (fixed) or 1 (random) */
	void (*prepare)(uint8_t *in, int cls);
	/* the operation under test */
	void (*run)(const uint8_t *in);
	/* a control that must be flagged, so the harness is shown to detect */
	int leaks;
} dudect_target_t;

static uint64_t dudect_state = 0x9E3779B97F4A7C15ull;

static inline uint64_t dudect_rand(void) {
	dudect_state ^= dudect_state << 13;
	dudect_state ^= dudect_state >> 7;
	dudect_state ^= dudect_state << 17;
	return(dudect_state);
}

static inline void dudect_fill(uint8_t *out, unsigned int size) {
	unsigned int i;

	for(i = 0; i < size; i++)
		out[i] = (uint8_t)(dudect_rand() >> 56);
}

static void dudect_push(dudect_welch_t *w, int cls, double x) {
	double d;

	w->n[cls] += 1;
	d = x - w->mean[cls];
	w->mean[cls] += d / w->n[cls];
	w->m2[cls] += d * (x - w->mean[cls]);
}

static double dudect_t(const dudect_welch_t *w) {
	double v0, v1;

	if(w->n[0] < 2 || w->n[1] < 2)
		return(0);
	v0 = w->m2[0] / (w->n[0] - 1);
	v1 = w->m2[1] / (w->n[1] - 1);
	if(v0 + v1 == 0)
		return(0);
	return((w->mean[0] - w->mean[1]) / sqrt(v0 / w->n[0] + v1 / w->n[1]));
}

static int dudect_cmp(const void *a, const void *b) {
	uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;

	return(x < y ? -1 : x > y);
}

/* worst |t| over the raw samples and the cropped ones; samples per round */
static double dudect_measure(const dudect_target_t *t, unsigned int rounds, unsigned int samples) {
	static const double pct[DUDECT_CROPS] = { 0.5, 0.7, 0.9, 0.95, 0.99 };
	dudect_welch_t w[1 + DUDECT_CROPS];
	uint8_t *in = malloc((size_t)samples * t->size);
	uint64_t *ticks = malloc(samples * sizeof(uint64_t));
	uint64_t *sorted = malloc(samples * sizeof(uint64_t));
	uint64_t cut[DUDECT_CROPS];
	int *cls = malloc(samples * sizeof(int));
	double worst = 0;
	unsigned int r, i, c;

	if(!in || !ticks || !sorted || !cls) {
		fprintf(stderr, "dudect: out of memory\n");
		exit(2);
	}
	memset(w, 0, sizeof(w));
	for(r = 0; r < rounds; r++) {
		for(i = 0; i < samples; i++) {
			cls[i] = (int)(dudect_rand() & 1);
			t->prepare(in + (size_t)i * t->size, cls[i]);
		}
		for(i = 0; i < samples; i++) {
			uint64_t a = dudect_ticks();

			t->run(in + (size_t)i * t->size);
			ticks[i] = dudect_ticks() - a;
		}
		memcpy(sorted, ticks, samples * sizeof(uint64_t));
		qsort(sorted, samples, sizeof(uint64_t), dudect_cmp);
		for(c = 0; c < DUDECT_CROPS; c++)
			cut[c] = sorted[(unsigned int)(pct[c] * (samples - 1))];
		/* the first round warms caches and the predictor */
		if(r == 0)
			continue;
		for(i = 0; i < samples; i++) {
			dudect_push(&w[0], cls[i], (double)ticks[i]);
			for(c = 0; c < DUDECT_CROPS; c++)
				if(ticks[i] <= cut[c])
					dudect_push(&w[1 + c], cls[i], (double)ticks[i]);
		}
	}
	for(c = 0; c < 1 + DUDECT_CROPS; c++)
		if(fabs(dudect_t(&w[c])) > worst)
			worst = fabs(dudect_t(&w[c]));
	free(in);
	free(ticks);
	free(sorted);
	free(cls);
	return(worst);
}

/* prints one line per target; returns the number of targets whose verdict
 * is not the expected one (a control that does not leak counts too) */
static int dudect_run(const dudect_target_t *targets, unsigned int count, unsigned int rounds, unsigned int samples) {
	unsigned int i;
	int wrong = 0;

	for(i = 0; i < count; i++) {
		double t = dudect_measure(&targets[i], rounds, samples);
		int leak = t > DUDECT_T;

		printf("%-28s max|t| %8.2f  %s%s\n", targets[i].name, t, leak ? "LEAK" : "no leak detected",
			targets[i].leaks ? " (control, must leak)" : "");
		if(leak != !!targets[i].leaks)
			wrong++;
	}
	return(wrong);
}

#endif
