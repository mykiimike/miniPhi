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

/* Host-only. Three pthreads stand for three cores on two HQC workspaces.
 * Each thread runs key generation, encapsulation and decapsulation, including
 * one known-answer vector. Not linked into the firmware. */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <sys/time.h>

#ifndef MP_CRYPTO_HQC_SLOTS
#define MP_CRYPTO_HQC_SLOTS 2
#endif
#ifndef MP_CRYPTO_HQC_LEVEL
#define MP_CRYPTO_HQC_LEVEL 1
#endif
#if MP_CRYPTO_HQC_LEVEL != 1
#error this test is HQC-1
#endif

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_KEM_HQC
#define SUPPORT_COMMON_CRYPTO_CT

#include <mp.h>
#include <crypto/smp.h>

static inline void mp_interrupt_enable(void) { }

#include <crypto/shake.h>
#include <crypto/lock.h>
#include <crypto/hqc.h>
#include <hostcrypto.h>

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#define MP_HOST_TEST
#include "../hqc.c"
#include "hqc1.h"

#define THREADS 3
#define ROUNDS 2

static mp_kernel_t kernel;
static mp_task_handler_t hdl;
static int _bad;
static unsigned _ok;
static unsigned _hold_max;

/* depth is published under the pool lock. This reader only checks the bound. */
__attribute__((no_sanitize("thread")))
static void _hold_tick(int sig) {
	unsigned i, n, m;

	(void)sig;
	n = 0;
	for(i = 0; i < MP_CRYPTO_HQC_SLOTS; i++)
		if(_hqc_pool_slots[i].depth)
			n++;
	m = __atomic_load_n(&_hold_max, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&_hold_max, &m, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

static void boom(const char *msg) {
	__atomic_store_n(&_bad, 1, __ATOMIC_RELAXED);
	fprintf(stderr, "hqc smp: %s\n", msg);
}

static void dig32(uint8_t dig[32], const void *p, unsigned n) {
	mp_crypto_shake256(dig, 32, p, n);
}

static void kat(void) {
	uint8_t priv[MP_CRYPTO_HQC_PRIV];
	uint8_t pub[MP_CRYPTO_HQC_PUB];
	uint8_t ct[MP_CRYPTO_HQC_CT];
	uint8_t ss[MP_CRYPTO_HQC_SS], ss2[MP_CRYPTO_HQC_SS], dig[32];

	if(mp_crypto_hqc_keypair(hqc1_at(0, 0), MP_CRYPTO_HQC_SEED, priv, sizeof(priv), pub, sizeof(pub)) != TRUE) {
		boom("keypair");
		return;
	}
	dig32(dig, pub, sizeof(pub));
	if(memcmp(dig, hqc1_at(0, 2), 32) != 0) {
		boom("pk");
		return;
	}
#ifdef MP_CRYPTO_SCA
	{
		uint8_t plain[MP_CRYPTO_HQC_PRIV_PLAIN];

		if(mp_crypto_hqc_priv_export(priv, sizeof(priv), plain, sizeof(plain)) != TRUE) {
			boom("export");
			return;
		}
		dig32(dig, plain, sizeof(plain));
	}
#else
	dig32(dig, priv, sizeof(priv));
#endif
	if(memcmp(dig, hqc1_at(0, 3), 32) != 0) {
		boom("sk");
		return;
	}
	if(mp_crypto_hqc_encaps(pub, sizeof(pub), hqc1_at(0, 1), MP_CRYPTO_HQC_COINS, ss, sizeof(ss), ct, sizeof(ct)) != MP_CRYPTO_HQC_CT) {
		boom("encaps");
		return;
	}
	dig32(dig, ct, sizeof(ct));
	if(memcmp(dig, hqc1_at(0, 4), 32) != 0) {
		boom("ct");
		return;
	}
	if(memcmp(ss, hqc1_at(0, 5), MP_CRYPTO_HQC_SS) != 0) {
		boom("ss");
		return;
	}
	if(mp_crypto_hqc_decaps(priv, sizeof(priv), ct, sizeof(ct), ss2, sizeof(ss2)) != YES || memcmp(ss2, ss, sizeof(ss)) != 0) {
		boom("decaps");
		return;
	}
	__atomic_add_fetch(&_ok, 1u, __ATOMIC_RELAXED);
}

static void roundtrip(int id, int round) {
	uint8_t seed[MP_CRYPTO_HQC_SEED], coins[MP_CRYPTO_HQC_COINS];
	uint8_t priv[MP_CRYPTO_HQC_PRIV], pub[MP_CRYPTO_HQC_PUB], ct[MP_CRYPTO_HQC_CT];
	uint8_t ss[MP_CRYPTO_HQC_SS], ss2[MP_CRYPTO_HQC_SS];

	memset(seed, (uint8_t)(0x11u * (unsigned)(id + 1) + (unsigned)round), sizeof(seed));
	memset(coins, (uint8_t)(0x22u * (unsigned)(id + 1) + (unsigned)round), sizeof(coins));
	if(mp_crypto_hqc_keypair(seed, sizeof(seed), priv, sizeof(priv), pub, sizeof(pub)) != TRUE) {
		boom("round keypair");
		return;
	}
	if(mp_crypto_hqc_encaps(pub, sizeof(pub), coins, sizeof(coins), ss, sizeof(ss), ct, sizeof(ct)) != MP_CRYPTO_HQC_CT) {
		boom("round encaps");
		return;
	}
	if(mp_crypto_hqc_decaps(priv, sizeof(priv), ct, sizeof(ct), ss2, sizeof(ss2)) != YES || memcmp(ss2, ss, sizeof(ss)) != 0) {
		boom("round decaps");
		return;
	}
	__atomic_add_fetch(&_ok, 1u, __ATOMIC_RELAXED);
}

static void *worker(void *arg) {
	int id = *(int *)arg;
	int r;

	for(r = 0; r < ROUNDS && !__atomic_load_n(&_bad, __ATOMIC_RELAXED); r++) {
		kat();
		roundtrip(id, r);
	}
	return(NULL);
}

int main(void) {
	struct itimerval tick;
	void *args[THREADS];
	int ids[THREADS];
	int i;
	unsigned hold;

	struct sigaction prof;

	smp_watchdog(90);
	memset(&prof, 0, sizeof(prof));
	prof.sa_handler = _hold_tick;
	sigaction(SIGPROF, &prof, NULL);
	tick.it_interval.tv_sec = 0;
	tick.it_interval.tv_usec = 2000;
	tick.it_value = tick.it_interval;
	setitimer(ITIMER_PROF, &tick, NULL);
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &hdl);
	for(i = 0; i < THREADS; i++) {
		ids[i] = i;
		args[i] = &ids[i];
	}
	if(smp_run(THREADS, worker, args) != 0)
		return(host_fail("hqc smp thread"));
	tick.it_value.tv_sec = 0;
	tick.it_value.tv_usec = 0;
	setitimer(ITIMER_PROF, &tick, NULL);
	hold = __atomic_load_n(&_hold_max, __ATOMIC_RELAXED);
	if(__atomic_load_n(&_bad, __ATOMIC_RELAXED))
		return(host_fail("hqc smp"));
	if(hold < 1u || hold > MP_CRYPTO_HQC_SLOTS) {
		fprintf(stderr, "hqc smp: holders %u\n", hold);
		return(host_fail("hqc smp holders"));
	}
	for(i = 0; i < (int)MP_CRYPTO_HQC_SLOTS; i++)
		if(_hqc_pool_slots[i].depth)
			return(host_fail("hqc smp drained"));
	if(_ok != (unsigned)THREADS * ROUNDS * 2u)
		return(host_fail("hqc smp count"));
	host_valid_n = _ok;
	printf("hqc smp: holders %u of %u\n", hold, (unsigned)MP_CRYPTO_HQC_SLOTS);
	host_report("hqc smp");
	return(0);
}
