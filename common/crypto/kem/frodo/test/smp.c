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

/* Host-only. Three pthreads, two Frodo workspaces. Each thread runs a
 * known answer and its own keygen, encaps, decaps and implicit rejection.
 * Not linked into the firmware. */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

/* -std=c99 does not declare this POSIX pause. */
extern int usleep(unsigned int);

#define MP_CRYPTO_FRODO_SLOTS 2
#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_KEM_FRODO
#define MP_CRYPTO_FRODO_LEVEL 640
#define MP_CRYPTO_FRODO_PRG SHAKE
#define MP_CRYPTO_FRODO_VARIANT FRODO

#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../lock/lock.c"
#include "../../../hash/shake/shake.c"
#include "../frodo.c"
#include <crypto/smp.h>
#include "f640shake.h"

#define THREADS 3
/* Keygen, encaps and decaps are the whole matrix. One known answer plus
 * these rounds stays under the host budget; the masked build is slower. */
#ifdef MP_CRYPTO_SCA
#define ROUNDS 1
#else
#define ROUNDS 2
#endif

static uint8_t _priv[THREADS][MP_CRYPTO_FRODO_PRIV];
static uint8_t _spare[THREADS][MP_CRYPTO_FRODO_PRIV];
static uint8_t _pub[THREADS][MP_CRYPTO_FRODO_PUB];
static uint8_t _ct[THREADS][MP_CRYPTO_FRODO_CT];
#ifdef MP_CRYPTO_SCA
static uint8_t _std[THREADS][MP_CRYPTO_FRODO_PRIV_STD];
#endif

static int failed;
static unsigned holders_over;
static unsigned holders_peak;
static uint8_t _ss[THREADS][MP_CRYPTO_FRODO_SS];
static mp_kernel_t kernel;
static mp_task_handler_t hdl;
static volatile int sample_stop;

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

static int bad(const char *msg) {
	__atomic_add_fetch(&failed, 1, __ATOMIC_RELAXED);
	fprintf(stderr, "frodo smp: %s\n", msg);
	return(1);
}

static void dig32(uint8_t dig[32], const void *p, unsigned n) {
	mp_crypto_shake256(dig, 32, p, n);
}

static void fill(uint8_t *p, unsigned n, unsigned tag) {
	unsigned i;

	for(i = 0; i < n; i++)
		p[i] = (uint8_t)(tag + i * 17u);
}

static int roundtrip(int id, const uint8_t *seed, const uint8_t *coins) {
	uint8_t back[MP_CRYPTO_FRODO_SS];

	if(mp_crypto_frodo_keypair(seed, MP_CRYPTO_FRODO_SEED, _priv[id], sizeof(_priv[id]), _pub[id], sizeof(_pub[id])) != TRUE)
		return(bad("keypair"));
	if(mp_crypto_frodo_encaps(_pub[id], sizeof(_pub[id]), coins, MP_CRYPTO_FRODO_COINS, _ss[id], sizeof(_ss[id]), _ct[id], sizeof(_ct[id])) != sizeof(_ct[id]))
		return(bad("encaps"));
	if(mp_crypto_frodo_decaps(_priv[id], sizeof(_priv[id]), _ct[id], sizeof(_ct[id]), back, sizeof(back)) != YES || memcmp(back, _ss[id], sizeof(back)) != 0)
		return(bad("decaps"));
	return(0);
}

static int known(int id) {
	uint8_t ss[MP_CRYPTO_FRODO_SS], back[MP_CRYPTO_FRODO_SS];
	uint8_t dig[32];
	const uint8_t *seed = f640shake_at(0, 0);
	const uint8_t *coins = f640shake_at(0, 1);

	if(f640shake_vec[0].n[0] != MP_CRYPTO_FRODO_SEED || f640shake_vec[0].n[1] != MP_CRYPTO_FRODO_COINS || f640shake_vec[0].n[5] != MP_CRYPTO_FRODO_SS)
		return(bad("kat lengths"));
	if(mp_crypto_frodo_keypair(seed, MP_CRYPTO_FRODO_SEED, _priv[id], sizeof(_priv[id]), _pub[id], sizeof(_pub[id])) != TRUE)
		return(bad("kat keypair"));
	dig32(dig, _pub[id], MP_CRYPTO_FRODO_PUB);
	if(memcmp(dig, f640shake_at(0, 2), 32) != 0)
		return(bad("kat pk"));
	if(mp_crypto_frodo_encaps(_pub[id], sizeof(_pub[id]), coins, MP_CRYPTO_FRODO_COINS, ss, sizeof(ss), _ct[id], sizeof(_ct[id])) != sizeof(_ct[id]))
		return(bad("kat encaps"));
	dig32(dig, _ct[id], MP_CRYPTO_FRODO_CT);
	if(memcmp(dig, f640shake_at(0, 4), 32) != 0)
		return(bad("kat ct"));
	if(memcmp(ss, f640shake_at(0, 5), MP_CRYPTO_FRODO_SS) != 0)
		return(bad("kat ss"));
	if(mp_crypto_frodo_decaps(_priv[id], sizeof(_priv[id]), _ct[id], sizeof(_ct[id]), back, sizeof(back)) != YES || memcmp(back, ss, sizeof(ss)) != 0)
		return(bad("kat decaps"));
	if(mp_crypto_frodo_decaps_to(_priv[id], sizeof(_priv[id]), _spare[id], sizeof(_spare[id]), _ct[id], sizeof(_ct[id]), back, sizeof(back)) != YES || memcmp(back, ss, sizeof(ss)) != 0)
		return(bad("kat decaps_to"));
#ifndef MP_CRYPTO_SCA
	if(memcmp(_spare[id], _priv[id], sizeof(_priv[id])) != 0)
		return(bad("kat decaps_to copy"));
#else
	if(memcmp(_spare[id], _priv[id], sizeof(_priv[id])) == 0)
		return(bad("kat decaps_to shares"));
#endif
	return(0);
}

/* One flipped ciphertext byte. The shared secret is SHAKE(ct || s), not the encapsulated one. */
static int reject(int id) {
	uint8_t back[MP_CRYPTO_FRODO_SS], rej[MP_CRYPTO_FRODO_SS];
	const uint8_t *k;

	_ct[id][0] ^= 1;
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_frodo_priv_export(_priv[id], sizeof(_priv[id]), _std[id], sizeof(_std[id])) != TRUE)
		return(bad("reject export"));
	k = _std[id];
#else
	k = _priv[id];
#endif
	_ss_of(rej, _ct[id], k);
	if(mp_crypto_frodo_decaps(_priv[id], sizeof(_priv[id]), _ct[id], sizeof(_ct[id]), back, sizeof(back)) != YES || memcmp(back, _ss[id], sizeof(back)) == 0 || memcmp(back, rej, sizeof(rej)) != 0)
		return(bad("rejection"));
	_ct[id][0] ^= 1;
	return(0);
}

static void *work(void *raw) {
	int id = (int)(intptr_t)raw;
	int r;
	uint8_t seed[MP_CRYPTO_FRODO_SEED];
	uint8_t coins[MP_CRYPTO_FRODO_COINS];

	if(id < 0 || id >= THREADS)
		return((void *)(intptr_t)bad("id"));
	if(known(id))
		return((void *)(intptr_t)1);
	for(r = 0; r < ROUNDS; r++) {
		fill(seed, sizeof(seed), (unsigned)((id + 1) * 64 + r * 3));
		fill(coins, sizeof(coins), (unsigned)(0x90u + (unsigned)id * 9u + (unsigned)r));
		if(roundtrip(id, seed, coins))
			return((void *)(intptr_t)1);
	}
	if(reject(id))
		return((void *)(intptr_t)1);
	return(NULL);
}

/* Owners are published with an atomic store. Waiters are not owners. */
static void *watch(void *raw) {
	(void)raw;
	while(!__atomic_load_n(&sample_stop, __ATOMIC_ACQUIRE)) {
		unsigned n = 0;
		unsigned i;

		for(i = 0; i < MP_CRYPTO_FRODO_SLOTS; i++) {
			void *own = __atomic_load_n(&_frodo_pool_slots[i].owner, __ATOMIC_RELAXED);

			if(own)
				n++;
		}
		if(n > MP_CRYPTO_FRODO_SLOTS)
			__atomic_store_n(&holders_over, 1u, __ATOMIC_RELAXED);
		else {
			unsigned m = __atomic_load_n(&holders_peak, __ATOMIC_RELAXED);

			while(n > m && !__atomic_compare_exchange_n(&holders_peak, &m, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
				;
		}
		usleep(200);
	}
	return(NULL);
}

int main(void) {
	pthread_t sampler;
	void *args[THREADS];
	struct timespec t0, t1;
	int i;
	double sec;

	smp_watchdog(180);
	_smp_cpu = 0;
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);
	for(i = 0; i < THREADS; i++)
		args[i] = (void *)(intptr_t)i;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	if(pthread_create(&sampler, NULL, watch, NULL) != 0)
		return(bad("sampler"));
	if(smp_run(THREADS, work, args) != 0)
		bad("threads");
	__atomic_store_n(&sample_stop, 1, __ATOMIC_RELEASE);
	pthread_join(sampler, NULL);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	sec = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
	if(holders_over || holders_peak > MP_CRYPTO_FRODO_SLOTS)
		bad("holders");
	if(!failed && holders_peak < 2)
		bad("overlap");
	for(i = 0; i < MP_CRYPTO_FRODO_SLOTS; i++) {
		if(_frodo_pool_slots[i].depth != 0 || _frodo_pool_slots[i].owner != NULL)
			bad("pool drained");
	}
	if(!failed)
		printf("frodo smp: peak %u of %u rounds %d %.3f s\n", holders_peak, (unsigned)MP_CRYPTO_FRODO_SLOTS, ROUNDS, sec);
	return(failed ? 1 : 0);
}
