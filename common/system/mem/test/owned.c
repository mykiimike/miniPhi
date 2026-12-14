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

/* Host test of owned chunks on the fixed pool. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define SUPPORT_COMMON_MEM
#define SUPPORT_COMMON_PROCESS
#define MP_MEM_SIZE 512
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

static int failed;
static int panics;
static mp_kernel_t kernel;
static const void *owner_a = "owner-a";
static const void *owner_b = "owner-b";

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

static void reset(void) {
	panics = 0;
	memset(&kernel, 0, sizeof(kernel));
	expect(mp_mem_erase(&kernel) == TRUE, "erase prepares the pool");
}

int main(void) {
	mp_mem_state_t state;
	unsigned char *legacy;
	unsigned char *owned_a;
	unsigned char *owned_b;
	unsigned char *held;
	unsigned char *again;
	void *got[64];
	int n, i, panics_before;

	reset();

	legacy = mp_mem_alloc(&kernel, 8);
	expect(legacy != NULL, "legacy alloc");
	expect(legacy[0] == 0, "legacy chunk is zeroed");
	legacy[0] = 0x5a;
	mp_mem_free(&kernel, legacy);
	expect(panics == 0, "legacy free does not panic");

	owned_a = mp_mem_alloc_owned(&kernel, 8, owner_a);
	expect(owned_a != NULL, "owned alloc");
	expect(owned_a[0] == 0, "owned chunk is zeroed");
	owned_a[0] = 0xa5;
	expect(mp_mem_free_owned(&kernel, owned_a, owner_a) == TRUE, "owned free by the owner");
	expect(panics == 0, "owned free does not panic");

	expect(mp_mem_alloc_owned(&kernel, 8, NULL) == NULL, "NULL owner is refused");
	expect(mp_mem_free_owned(&kernel, owned_a, NULL) == FALSE, "owned free with NULL owner is refused");
	expect(panics == 0, "NULL owner does not panic");

	panics_before = panics;
	expect(mp_mem_alloc_owned(&kernel, -1, owner_a) == NULL, "negative owned size is refused");
	expect(mp_mem_alloc_owned(&kernel, MP_MEM_CHUNK + 1, owner_a) == NULL, "oversize owned request is refused");
	expect(panics == panics_before, "wrong owned size does not panic");

	legacy = mp_mem_alloc(&kernel, MP_MEM_CHUNK + 1);
	expect(legacy == NULL, "legacy oversize still fails");
	expect(panics == panics_before + 1, "legacy oversize still panics");

	reset();
	owned_a = mp_mem_alloc_owned(&kernel, 8, owner_a);
	owned_b = mp_mem_alloc_owned(&kernel, 8, owner_b);
	legacy = mp_mem_alloc(&kernel, 8);
	expect(owned_a && owned_b && legacy, "mixed alloc");
	held = owned_b;
	held[0] = 0x3c;

	expect(mp_mem_free_owned(&kernel, owned_a, owner_b) == FALSE, "foreign owned free is refused");
	expect(owned_a[0] == 0, "foreign free leaves the chunk");
	panics_before = panics;
	mp_mem_free(&kernel, owned_a);
	expect(panics == panics_before + 1, "legacy free of an owned chunk panics");
	expect(mp_mem_free_owned(&kernel, owned_a, owner_a) == TRUE, "owner can still free after a refused legacy free");

	expect(mp_mem_free_owned(&kernel, legacy, owner_a) == FALSE, "owned free of a legacy chunk is refused");
	panics_before = panics;
	mp_mem_free(&kernel, legacy);
	expect(panics == panics_before, "legacy chunk stays freeable by mp_mem_free()");

	expect(held[0] == 0x3c, "held chunk keeps its address and data");
	again = mp_mem_alloc_owned(&kernel, 8, owner_a);
	expect(again != NULL, "realloc after free");
	expect(held == owned_b, "held object address is stable");
	expect(held[0] == 0x3c, "held object data is stable");
	expect(mp_mem_free_owned(&kernel, owned_b, owner_b) == TRUE, "free held");
	expect(mp_mem_free_owned(&kernel, again, owner_a) == TRUE, "free realloc");

	reset();
	owned_a = mp_mem_alloc_owned(&kernel, 4, owner_a);
	owned_b = mp_mem_alloc_owned(&kernel, 4, owner_a);
	legacy = mp_mem_alloc(&kernel, 4);
	held = mp_mem_alloc_owned(&kernel, 4, owner_b);
	expect(owned_a && owned_b && legacy && held, "release setup");
	mp_mem_release_owner(&kernel, owner_a);
	expect(panics == 0, "release owner does not panic");
	mp_mem_state(&state);
	expect(state.used == 2, "release drops only that owner");
	expect(mp_mem_free_owned(&kernel, owned_a, owner_a) == FALSE, "released chunk is already free");
	expect(mp_mem_free_owned(&kernel, held, owner_b) == TRUE, "other owner is untouched");
	mp_mem_free(&kernel, legacy);
	mp_mem_release_owner(&kernel, NULL);
	expect(panics == 0, "NULL release is ignored");

	reset();
	n = 0;
	while(n < (int)(sizeof(got) / sizeof(got[0]))) {
		got[n] = mp_mem_alloc_owned(&kernel, 1, owner_a);
		if(!got[n])
			break;
		n++;
	}
	expect(n > 0, "owned alloc fills the pool");
	expect(n < (int)(sizeof(got) / sizeof(got[0])), "owned OOM returns NULL");
	expect(panics == 0, "owned OOM does not panic");
	expect(mp_mem_alloc_owned(&kernel, 1, owner_b) == NULL, "owned OOM stays empty");
	expect(panics == 0, "second owned OOM does not panic");
	expect(mp_mem_free_owned(&kernel, got[0], owner_a) == TRUE, "free one owned chunk");
	again = mp_mem_alloc_owned(&kernel, 1, owner_b);
	expect(again != NULL, "owned alloc after a free");
	expect(mp_mem_free_owned(&kernel, again, owner_b) == TRUE, "free the replacement");
	for(i=1; i<n; i++)
		expect(mp_mem_free_owned(&kernel, got[i], owner_a) == TRUE, "drain owned chunks");

	reset();
	n = 0;
	while(n < (int)(sizeof(got) / sizeof(got[0]))) {
		got[n] = mp_mem_alloc(&kernel, 1);
		if(!got[n])
			break;
		n++;
	}
	expect(n > 0, "legacy alloc fills the pool");
	panics_before = panics;
	expect(mp_mem_alloc(&kernel, 1) == NULL, "legacy OOM returns NULL");
	expect(panics == panics_before + 1, "legacy OOM still panics");
	for(i=0; i<n; i++)
		mp_mem_free(&kernel, got[i]);

	reset();
	legacy = mp_mem_alloc(&kernel, 4);
	owned_a = mp_mem_alloc_owned(&kernel, 4, owner_a);
	expect(legacy && owned_a, "state setup");
	mp_mem_state(&state);
	expect(state.used == 2 && state.total > 0, "state counts used and total");
	expect(state.peak == 2, "peak tracks the high water mark");
	expect(state.corruptions == 0, "no corruption yet");
	mp_mem_free(&kernel, legacy);
	mp_mem_state(&state);
	expect(state.used == 1 && state.peak == 2, "peak keeps the high water mark");
	panics_before = panics;
	mp_mem_free(&kernel, legacy);
	expect(panics == panics_before + 1, "double free panics");
	mp_mem_state(&state);
	expect(state.corruptions == 1, "double free is counted");
	expect(mp_mem_free_owned(&kernel, owned_a, owner_a) == TRUE, "drain state chunks");

	reset();
	legacy = mp_mem_alloc(&kernel, 8);
	expect(legacy != NULL, "legacy for rekey path");
	expect(mp_mem_rekey(&kernel) == FALSE, "rekey without RNG stays FALSE");
	mp_mem_free(&kernel, legacy);

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	return(0);
}
