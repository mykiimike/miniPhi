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

/* Host test of mp_mem_rekey() with a deterministic RNG. The firmware only
 * calls it once the RNG task has seeded, so the rewrite of every chunk is
 * otherwise never exercised off target. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define SUPPORT_COMMON_MEM
#define SUPPORT_COMMON_PROCESS
#define SUPPORT_COMMON_CRYPTO_RNG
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
static unsigned long _rng_state = 0x12345678UL;
static const char owner_a[] = "owner-a";
static const char owner_b[] = "owner-b";

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

void mp_kernel_panic(mp_kernel_t *k, int error) {
	(void)k;
	(void)error;
	panics++;
}

/* deterministic full-period LCG: never the same word twice in a row */
mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	unsigned char *p = out;
	unsigned int i;

	for(i = 0; i < size; i++) {
		_rng_state = _rng_state * 1664525UL + 1013904223UL;
		p[i] = (unsigned char)(_rng_state >> 16);
	}
	return(TRUE);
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

int main(void) {
	unsigned char *a;
	unsigned char *b;
	unsigned char *c;
	unsigned long key_before;
	mp_mem_chunk_t *chunk;
	mp_mem_state_t state;
	int panics_before;

	memset(&kernel, 0, sizeof(kernel));
	expect(mp_mem_erase(&kernel) == TRUE, "erase prepares the pool");

	a = mp_mem_alloc(&kernel, 8);
	b = mp_mem_alloc_owned(&kernel, 8, owner_a);
	c = mp_mem_alloc(&kernel, 8);
	expect(a && b && c, "three chunks");
	a[0] = 0x11;
	b[0] = 0x22;
	c[0] = 0x33;
	mp_mem_free(&kernel, c);   /* c goes back to the free list */

	key_before = __mem_key;
	expect(mp_mem_rekey(&kernel) == TRUE, "rekey with RNG");
	expect(__mem_key != key_before, "the key changed");
	expect(panics == 0, "rekey does not panic");

	/* data and ownership survive the rewrite of every chunk */
	expect(a[0] == 0x11 && b[0] == 0x22, "data survives rekey");
	expect(mp_mem_free_owned(&kernel, b, owner_b) == FALSE, "foreign owner still refused");
	expect(mp_mem_free_owned(&kernel, b, owner_a) == TRUE, "owner still frees");

	/* the free chunk is still on the list and allocatable */
	c = mp_mem_alloc(&kernel, 8);
	expect(c != NULL, "free chunk allocates after rekey");
	expect(c[0] == 0, "reallocated chunk is zeroed");
	mp_mem_free(&kernel, c);

	/* a chunk freed after rekey still works */
	mp_mem_free(&kernel, a);
	a = mp_mem_alloc(&kernel, 8);
	expect(a != NULL, "alloc after rekey and free");

	/* a second rekey keeps the pool consistent */
	expect(mp_mem_rekey(&kernel) == TRUE, "second rekey");
	mp_mem_state(&state);
	expect(state.corruptions == 0, "no corruption across rekeys");

	/* a canary forged with the previous key is rejected */
	chunk = (mp_mem_chunk_t *)a;
	chunk->canary = MEM_CANARY_USED ^ key_before ^ (unsigned long)(uintptr_t)chunk;
	panics_before = panics;
	mp_mem_free(&kernel, a);
	expect(panics == panics_before + 1, "a canary from the old key is rejected");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
