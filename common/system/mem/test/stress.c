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

/* Host test of the fixed pool under a long random alloc/free sequence,
 * mixing owned and legacy chunks. Checks the live count, that no chunk is
 * corrupted and that no path panics. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define SUPPORT_COMMON_MEM
#define SUPPORT_COMMON_PROCESS
#define MP_MEM_SIZE 4096
#define MP_MEM_CHUNK 32

#include <mp.h>
#include "../mem.h"

#ifndef KPANIC_MEM_SIZE
	#define KPANIC_MEM_SIZE 1
#endif
#ifndef KPANIC_MEM_OOM
	#define KPANIC_MEM_OOM  2
#endif
#ifndef KPANIC_MEM_CORRUPT
	#define KPANIC_MEM_CORRUPT 3
#endif

#define SLOTS  64
#define ROUNDS 50000

static int failed;
static int panics;
static mp_kernel_t kernel;
static unsigned long _rng = 0x9e3779b9UL;
static const char owner[] = "stress";

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

void mp_kernel_panic(mp_kernel_t *k, int error) {
	(void)k;
	(void)error;
	panics++;
}

#if MP_CPUS > 1
void mp_task_cpu_lock(void) {
}

void mp_task_cpu_unlock(void) {
}
#endif

#include "../mem.c"

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "fail: %s\n", msg);
}

static unsigned long rnd(void) {
	_rng = _rng * 1664525UL + 1013904223UL;
	return(_rng >> 8);
}

int main(void) {
	void *slot[SLOTS];
	int owned[SLOTS];
	int sizes[SLOTS];
	mp_mem_state_t state;
	int i, k;
	int live = 0;

	memset(&kernel, 0, sizeof(kernel));
	expect(mp_mem_erase(&kernel) == TRUE, "erase prepares the pool");

	for(i = 0; i < SLOTS; i++) {
		slot[i] = NULL;
		owned[i] = 0;
		sizes[i] = 0;
	}

	for(k = 0; k < ROUNDS; k++) {
		int n = (int)(rnd() % SLOTS);

		if(slot[n] == NULL) {
			int size = 1 + (int)(rnd() % MP_MEM_CHUNK);
			int own = (int)(rnd() & 1);
			unsigned char *p;

			p = own ? mp_mem_alloc_owned(&kernel, size, owner) : mp_mem_alloc(&kernel, size);
			if(p) {
				memset(p, (int)(unsigned char)(n + 1), size);
				slot[n] = p;
				owned[n] = own;
				sizes[n] = size;
				live++;
			}
		}
		else {
			unsigned char *p = slot[n];
			int size = sizes[n];
			int j;

			for(j = 0; j < size; j++)
				if(p[j] != (unsigned char)(n + 1)) {
					expect(0, "chunk data intact");
					break;
				}
			if(owned[n])
				expect(mp_mem_free_owned(&kernel, p, owner) == TRUE, "owned free");
			else
				mp_mem_free(&kernel, p);
			slot[n] = NULL;
			live--;
		}

		mp_mem_state(&state);
		expect(state.used == live, "used matches the live count");
		expect(state.corruptions == 0, "no corruption");
		expect(panics == 0, "no panic");
		if(failed)
			break;
	}

	/* drain every remaining chunk */
	for(i = 0; i < SLOTS; i++) {
		if(!slot[i])
			continue;
		if(owned[i])
			expect(mp_mem_free_owned(&kernel, slot[i], owner) == TRUE, "drain owned");
		else
			mp_mem_free(&kernel, slot[i]);
		slot[i] = NULL;
	}
	mp_mem_state(&state);
	expect(state.used == 0, "pool empty after the drain");
	expect(state.peak > 0, "peak recorded");
	expect(state.corruptions == 0, "no corruption at the end");
	expect(panics == 0, "no panic at the end");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
