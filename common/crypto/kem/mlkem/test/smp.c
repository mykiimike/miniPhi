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

/* Host-only. Three pthreads, two workspaces. Each thread runs key
 * generation, encapsulation and decapsulation on its own seeds, one
 * known-answer vector, and a tampered ciphertext whose shared secret was
 * computed on one thread before the others started. Not linked into the
 * firmware. */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define MP_CRYPTO_MLKEM_SLOTS 2
#define MP_CRYPTO_MLKEM_TEST_HOLD 1
#ifndef MP_CRYPTO_MLKEM_LEVEL
#define MP_CRYPTO_MLKEM_LEVEL 512
#endif

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define MP_CRYPTO_LOCK_CEILING 1
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_KEM_MLKEM

#include <mp.h>
#include <crypto/smp.h>

static inline void mp_interrupt_enable(void) { }

#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/mlkem.h>

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../lock/lock.c"
#include "../../../hash/shake/shake.c"
#include "../mlkem.c"

#if MP_CRYPTO_MLKEM_LEVEL == 512
	#include "mlkem512.h"
	#define kem_vec mlkem512_vec
	#define kem_at mlkem512_at
#elif MP_CRYPTO_MLKEM_LEVEL == 768
	#include "mlkem768.h"
	#define kem_vec mlkem768_vec
	#define kem_at mlkem768_at
#elif MP_CRYPTO_MLKEM_LEVEL == 1024
	#include "mlkem1024.h"
	#define kem_vec mlkem1024_vec
	#define kem_at mlkem1024_at
#else
	#error MP_CRYPTO_MLKEM_LEVEL
#endif

#define THREADS 3
#ifdef MP_CRYPTO_SCA
#define ROUNDS 4
#else
#define ROUNDS 16
#endif

static int failed;
static mp_kernel_t kernel;
static mp_task_handler_t hdl;
static uint8_t ref_reject[32];

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	__atomic_add_fetch(&failed, 1, __ATOMIC_RELAXED);
	fprintf(stderr, "mlkem smp cpu %d: %s\n", mp_cpu_id(), msg);
}

static void fill_seed(uint8_t seed[64], int tag) {
	int i;

	for(i = 0; i < 64; i++)
		seed[i] = (uint8_t)(tag * 17 + i * 3 + 1);
}

static void fill_coins(uint8_t coins[32], int tag) {
	int i;

	for(i = 0; i < 32; i++)
		coins[i] = (uint8_t)(0x40 + tag + i);
}

/** Key generation, encapsulation, decapsulation. ss_out receives the shared secret. */
static int roundtrip(int tag, uint8_t ss_out[32]) {
	uint8_t seed[64], coins[32];
	uint8_t priv[MP_CRYPTO_MLKEM_PRIV];
	uint8_t pub[MP_CRYPTO_MLKEM_PUB];
	uint8_t ct[MP_CRYPTO_MLKEM_CT];
	uint8_t ss[32], back[32];

	fill_seed(seed, tag);
	fill_coins(coins, tag);
	if(mp_crypto_mlkem_keypair(seed, 64, priv, sizeof(priv), pub, sizeof(pub)) != TRUE)
		return(0);
	if(mp_crypto_mlkem_encaps(pub, sizeof(pub), coins, 32, ss, 32, ct, sizeof(ct)) != MP_CRYPTO_MLKEM_CT)
		return(0);
	if(mp_crypto_mlkem_decaps(priv, sizeof(priv), ct, sizeof(ct), back, 32) != YES)
		return(0);
	if(memcmp(back, ss, 32) != 0)
		return(0);
	memcpy(ss_out, ss, 32);
	return(1);
}

/**
 * Same seed and coins as the single-thread reference, with the first
 * ciphertext byte flipped. The shared secret is the implicit rejection.
 */
static int reject(uint8_t ss_out[32]) {
	uint8_t seed[64], coins[32];
	uint8_t priv[MP_CRYPTO_MLKEM_PRIV];
	uint8_t pub[MP_CRYPTO_MLKEM_PUB];
	uint8_t ct[MP_CRYPTO_MLKEM_CT];
	uint8_t ss[32];
	int i;

	for(i = 0; i < 64; i++)
		seed[i] = (uint8_t)(0x5a ^ i);
	for(i = 0; i < 32; i++)
		coins[i] = (uint8_t)(0x3c + i);
	if(mp_crypto_mlkem_keypair(seed, 64, priv, sizeof(priv), pub, sizeof(pub)) != TRUE)
		return(0);
	if(mp_crypto_mlkem_encaps(pub, sizeof(pub), coins, 32, ss, 32, ct, sizeof(ct)) != MP_CRYPTO_MLKEM_CT)
		return(0);
	ct[0] ^= 1;
	if(mp_crypto_mlkem_decaps(priv, sizeof(priv), ct, sizeof(ct), ss_out, 32) != YES)
		return(0);
	if(memcmp(ss_out, ss, 32) == 0)
		return(0);
	return(1);
}

static int kat(void) {
	uint8_t priv[MP_CRYPTO_MLKEM_PRIV];
	uint8_t pub[MP_CRYPTO_MLKEM_PUB];
	uint8_t ss[32];

	if(kem_vec[0].result != 1 || kem_vec[0].n[0] != 64)
		return(0);
	if(kem_vec[0].n[1] != MP_CRYPTO_MLKEM_PUB || kem_vec[0].n[2] != MP_CRYPTO_MLKEM_CT || kem_vec[0].n[3] != 32)
		return(0);
	if(mp_crypto_mlkem_keypair(kem_at(0, 0), 64, priv, sizeof(priv), pub, sizeof(pub)) != TRUE)
		return(0);
	if(memcmp(pub, kem_at(0, 1), MP_CRYPTO_MLKEM_PUB) != 0)
		return(0);
	if(mp_crypto_mlkem_decaps(priv, sizeof(priv), kem_at(0, 2), MP_CRYPTO_MLKEM_CT, ss, 32) != YES)
		return(0);
	if(memcmp(ss, kem_at(0, 3), 32) != 0)
		return(0);
	return(1);
}

static void *worker(void *arg) {
	uint8_t ss[32], rej[32];
	int i, tag, cpu;

	(void)arg;
	cpu = mp_cpu_id();
	expect(kat(), "kat");
	for(i = 0; i < ROUNDS; i++) {
		tag = 1 + cpu * ROUNDS + i;
		expect(roundtrip(tag, ss), "roundtrip");
		expect(reject(rej), "reject");
		expect(memcmp(rej, ref_reject, 32) == 0, "reject ref");
	}
	return(NULL);
}

int main(void) {
	uint8_t again[32];
	int i;

	smp_watchdog(90);
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);
	expect(reject(ref_reject), "reference");
	expect(reject(again), "reference again");
	expect(memcmp(again, ref_reject, 32) == 0, "reference stable");
	expect(smp_run(THREADS, worker, NULL) == 0, "thread");
	expect(_mlkem_held == 0, "holders left");
	expect(_mlkem_held_max >= 2 && _mlkem_held_max <= MP_CRYPTO_MLKEM_SLOTS, "holders");
	expect(_mlkem_depth_max == 1, "slot depth");
	for(i = 0; i < MP_CRYPTO_MLKEM_SLOTS; i++)
		expect(_mlkem_pool_slots[i].depth == 0, "pool drained");
	for(i = 0; i < MP_CPUS; i++)
		expect(mp_task_sched_runpri(i) == 0, "priority");
	if(!failed)
		printf("mlkem smp level %d most %d depth %u\n", MP_CRYPTO_MLKEM_LEVEL, _mlkem_held_max, _mlkem_depth_max);
	return(failed ? 1 : 0);
}
