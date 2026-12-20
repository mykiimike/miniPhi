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

/* Host-only. Three cores, two ML-DSA workspaces. Each thread repeats a
 * keygen, a deterministic sign and a verify, and checks them against the
 * single-thread result from main. One Wycheproof sign vector from l2 is
 * reproduced inside the threads. Not linked into the firmware. */

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdint.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#undef MP_CRYPTO_MLDSA_SLOTS
#define MP_CRYPTO_MLDSA_SLOTS 2
#define MP_CRYPTO_MLDSA_LEVEL 2
#define SUPPORT_COMMON_CRYPTO_HASH_SHAKE
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_MLDSA

#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../ct/ct.c"
#include "../../../hash/shake/shake.c"
#include "../../../lock/lock.c"
#include "../mldsa.c"
#include "mldsa44_sign.h"
#include <crypto/smp.h>

#define THREADS 3
#ifdef MP_CRYPTO_SCA
#define ROUNDS 1
#else
#define ROUNDS 2
#endif

void test_printk(const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static int failed;
static volatile int watch;
static unsigned peak;

typedef struct {
	int id;
	uint8_t seed[32];
	uint8_t msg[8];
	unsigned int mlen;
	uint8_t pub[MP_CRYPTO_MLDSA_PK_SIZE];
	uint8_t sig[MP_CRYPTO_MLDSA_SIG_SIZE];
} ref_t;

static ref_t ref[THREADS];

static void fail(const char *msg) {
	fprintf(stderr, "mldsa smp: %s\n", msg);
	__atomic_store_n(&failed, 1, __ATOMIC_RELAXED);
}

static unsigned holders(void) {
	unsigned n = 0;
	unsigned i;

	for(i = 0; i < MP_CRYPTO_MLDSA_SLOTS; i++) {
		if(__atomic_load_n(&_mldsa_pool_slots[i].owner, __ATOMIC_RELAXED) != NULL)
			n++;
	}
	return(n);
}

static void *watcher(void *arg) {
	(void)arg;
	while(__atomic_load_n(&watch, __ATOMIC_RELAXED)) {
		unsigned n = holders();
		unsigned m = __atomic_load_n(&peak, __ATOMIC_RELAXED);

		if(n > MP_CRYPTO_MLDSA_SLOTS)
			fail("more holders than slots");
		while(n > m && !__atomic_compare_exchange_n(&peak, &m, n, 0,
				__ATOMIC_RELAXED, __ATOMIC_RELAXED))
			;
	}
	return(NULL);
}

static int kat_one(void) {
	uint8_t priv[MP_CRYPTO_MLDSA_PRIV];
	uint8_t pub[MP_CRYPTO_MLDSA_PK_SIZE];
	uint8_t sig[MP_CRYPTO_MLDSA_SIG_SIZE];
	uint8_t rnd[32];
	unsigned int n;
	const mldsa44s_vec_t *v = &mldsa44s_vec[0];

	memset(rnd, 0, sizeof(rnd));
	if(mp_crypto_mldsa_keypair(mldsa44s_at(0, 0), 32, priv, pub) != TRUE)
		return(1);
	if(mp_crypto_mldsa_verify(pub, mldsa44s_at(0, 1), v->n[1], mldsa44s_at(0, 2), v->n[2]) != YES)
		return(1);
	n = mp_crypto_mldsa_sign_rnd(priv, mldsa44s_at(0, 1), v->n[1], rnd, sig);
	if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, mldsa44s_at(0, 2), n) != 0)
		return(1);
	mp_crypto_wipe(priv, sizeof(priv));
	return(0);
}

static void *worker(void *arg) {
	ref_t *r = arg;
	uint8_t priv[MP_CRYPTO_MLDSA_PRIV];
	uint8_t pub[MP_CRYPTO_MLDSA_PK_SIZE];
	uint8_t sig[MP_CRYPTO_MLDSA_SIG_SIZE];
	uint8_t rnd[32];
	int i;

	if(kat_one()) {
		fail("kat");
		return(NULL);
	}
	memset(rnd, 0, sizeof(rnd));
	for(i = 0; i < ROUNDS; i++) {
		unsigned int n;

		if(mp_crypto_mldsa_keypair(r->seed, 32, priv, pub) != TRUE) {
			fail("keypair");
			break;
		}
		if(memcmp(pub, r->pub, sizeof(pub)) != 0) {
			fail("pub");
			break;
		}
		n = mp_crypto_mldsa_sign_rnd(priv, r->msg, r->mlen, rnd, sig);
		if(n != MP_CRYPTO_MLDSA_SIG_SIZE || memcmp(sig, r->sig, n) != 0) {
			fail("sig");
			break;
		}
		if(mp_crypto_mldsa_verify(pub, r->msg, r->mlen, sig, n) != YES) {
			fail("verify");
			break;
		}
	}
	mp_crypto_wipe(priv, sizeof(priv));
	mp_crypto_wipe(rnd, sizeof(rnd));
	return(NULL);
}

int main(void) {
	pthread_t eye;
	void *args[THREADS];
	unsigned i;
	int rc;

	for(i = 0; i < THREADS; i++) {
		uint8_t priv[MP_CRYPTO_MLDSA_PRIV];
		uint8_t rnd[32];
		unsigned int n;

		memset(&ref[i], 0, sizeof(ref[i]));
		ref[i].id = (int)i;
		ref[i].seed[0] = (uint8_t)(i + 1);
		memset(ref[i].seed + 1, 0x5a, 31);
		ref[i].msg[0] = (uint8_t)('a' + i);
		ref[i].mlen = 1;
		memset(rnd, 0, sizeof(rnd));
		if(mp_crypto_mldsa_keypair(ref[i].seed, 32, priv, ref[i].pub) != TRUE) {
			fprintf(stderr, "mldsa smp: reference key\n");
			return(1);
		}
		n = mp_crypto_mldsa_sign_rnd(priv, ref[i].msg, ref[i].mlen, rnd, ref[i].sig);
		if(n != MP_CRYPTO_MLDSA_SIG_SIZE ||
				mp_crypto_mldsa_verify(ref[i].pub, ref[i].msg, ref[i].mlen, ref[i].sig, n) != YES) {
			fprintf(stderr, "mldsa smp: reference sign\n");
			return(1);
		}
		mp_crypto_wipe(priv, sizeof(priv));
		args[i] = &ref[i];
	}
	if(holders() != 0) {
		fprintf(stderr, "mldsa smp: slot still held\n");
		return(1);
	}

	smp_watchdog(90);
	__atomic_store_n(&watch, 1, __ATOMIC_RELAXED);
	if(pthread_create(&eye, NULL, watcher, NULL) != 0)
		return(1);
	rc = smp_run(THREADS, worker, args);
	__atomic_store_n(&watch, 0, __ATOMIC_RELAXED);
	pthread_join(eye, NULL);
	alarm(0);

	if(rc) {
		fprintf(stderr, "mldsa smp: thread\n");
		return(1);
	}
	if(failed)
		return(1);
	if(holders() != 0) {
		fprintf(stderr, "mldsa smp: slot leaked\n");
		return(1);
	}
	for(i = 0; i < MP_CRYPTO_MLDSA_SLOTS; i++) {
		if(_mldsa_pool_slots[i].depth != 0) {
			fprintf(stderr, "mldsa smp: depth\n");
			return(1);
		}
	}
	if(peak == 0 || peak > MP_CRYPTO_MLDSA_SLOTS) {
		fprintf(stderr, "mldsa smp: peak %u\n", peak);
		return(1);
	}
	printf("mldsa smp: peak %u\n", peak);
	return(0);
}
