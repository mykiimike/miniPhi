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

/* Host-only. Three pthreads, two SLH workspaces. Each thread keygens,
 * signs and verifies its own deterministic inputs. Thread 0 repeats the
 * OpenSSL KAT (seed 0x11, message miniPhi). Verify reads no workspace.
 * Not linked into the firmware. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sched.h>
#include <pthread.h>

#define MP_CRYPTO_SLH_SLOTS 2
#define MP_CRYPTO_SLH_DETERMINISTIC
#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_SLH

#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include <crypto/smp.h>
#include <crypto/lock.h>
#include <crypto/sha256.h>
#include <crypto/slh.h>
#include "vectors_ref.h"

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../lock/lock.c"
#include "../../../hash/sha256/sha256.c"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../slh.c"
#pragma GCC diagnostic pop

#define THREADS 3
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
#define ROUNDS 1
#define WATCH_S 7200
#elif defined(MP_CRYPTO_SCA)
#define ROUNDS 1
#define WATCH_S 3600
#else
#define ROUNDS 2
#define WATCH_S 120
#endif

static int failed;
static pthread_barrier_t gate;
static volatile int watch_stop;
static unsigned holders_max;

static void expect(int cond, const char *msg);

/* depth is written under the pool gate. This read is a sample. */
__attribute__((no_sanitize("thread")))
static unsigned holders_now(void) {
	unsigned i, n;

	n = 0;
	for(i = 0; i < MP_CRYPTO_SLH_SLOTS; i++) {
		if(_slh_pool_slots[i].depth)
			n++;
	}
	return(n);
}

static void *watch(void *arg) {
	(void)arg;
	for(;;) {
		unsigned n, m;

		if(__atomic_load_n(&watch_stop, __ATOMIC_RELAXED))
			break;
		n = holders_now();
		if(n > MP_CRYPTO_SLH_SLOTS)
			expect(0, "too many holders");
		m = __atomic_load_n(&holders_max, __ATOMIC_RELAXED);
		while(n > m && !__atomic_compare_exchange_n(&holders_max, &m, n, 0,
				__ATOMIC_RELAXED, __ATOMIC_RELAXED))
			;
		sched_yield();
	}
	return(NULL);
}

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	__atomic_add_fetch(&failed, 1, __ATOMIC_RELAXED);
	fprintf(stderr, "smp: %s\n", msg);
}

static void *worker(void *arg) {
	int id = (int)(intptr_t)arg;
	uint8_t seed[48];
	uint8_t priv[MP_CRYPTO_SLH_SK_SIZE];
	uint8_t pub[MP_CRYPTO_SLH_PK_SIZE];
	uint8_t sig[MP_CRYPTO_SLH_SIG_SIZE];
	uint8_t msg[8];
	const uint8_t *kat;
	unsigned int mlen, n, r;
	unsigned int fuse;

	pthread_barrier_wait(&gate);
	kat = slh_at(0, 3);
	mlen = slh_vec[0].n[3];
	expect(mp_crypto_slh_verify(slh_at(0, 2), kat, mlen, slh_at(0, 4), slh_vec[0].n[4]) == YES, "kat verify");
	if(id == 0) {
		memcpy(seed, slh_at(0, 0), 48);
		memcpy(msg, kat, mlen);
	} else {
		memset(seed, (unsigned char)(0x30 + id), 48);
		seed[47] = (uint8_t)id;
		memcpy(msg, "threadX", 7);
		msg[6] = (uint8_t)('0' + id);
		mlen = 7;
	}
	pthread_barrier_wait(&gate);
	expect(mp_crypto_slh_keypair(seed, 48, priv, pub) == TRUE, "keypair");
	if(id == 0) {
		expect(memcmp(priv, slh_at(0, 1), MP_CRYPTO_SLH_SK_SIZE) == 0, "kat priv");
		expect(memcmp(pub, slh_at(0, 2), MP_CRYPTO_SLH_PK_SIZE) == 0, "kat pub");
	}
	for(r = 0; r < ROUNDS; r++) {
		n = mp_crypto_slh_sign(priv, msg, mlen, sig);
		expect(n == MP_CRYPTO_SLH_SIG_SIZE, "sign size");
		if(id == 0)
			expect(n == MP_CRYPTO_SLH_SIG_SIZE && memcmp(sig, slh_at(0, 4), MP_CRYPTO_SLH_SIG_SIZE) == 0, "kat sig");
		expect(n == MP_CRYPTO_SLH_SIG_SIZE && mp_crypto_slh_verify(pub, msg, mlen, sig, n) == YES, "roundtrip");
	}
	pthread_barrier_wait(&gate);
	fuse = mp_crypto_slh_sign_fuse(NULL, NULL, 0, msg, mlen, sig);
	expect(fuse == 0, "fuse");
	return(NULL);
}

int main(void) {
	void *args[THREADS];
	pthread_t eye;
	int i;

	smp_watchdog(WATCH_S);
	if(pthread_barrier_init(&gate, NULL, THREADS) != 0)
		return(1);
	if(pthread_create(&eye, NULL, watch, NULL) != 0)
		return(1);
	for(i = 0; i < THREADS; i++)
		args[i] = (void *)(intptr_t)i;
	if(smp_run(THREADS, worker, args) != 0)
		return(1);
	__atomic_store_n(&watch_stop, 1, __ATOMIC_RELAXED);
	pthread_join(eye, NULL);
	pthread_barrier_destroy(&gate);
	expect(holders_max == MP_CRYPTO_SLH_SLOTS, "holders");
	if(__atomic_load_n(&failed, __ATOMIC_RELAXED))
		return(1);
	return(0);
}
