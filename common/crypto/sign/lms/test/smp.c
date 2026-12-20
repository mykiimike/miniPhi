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

/* Host concurrency. Not linked into the firmware.
 * Three pthreads, two workspaces. The leaf counter is a pool of one:
 * signatures of one key get distinct leaves, and two keys sign at once.
 * persist is RAM-only and acknowledges q. No non-volatile store. */

#ifndef MP_CRYPTO_LMS_SLOTS
#define MP_CRYPTO_LMS_SLOTS 2
#endif
#define MP_HOST_TASK
#define MP_TASK_MAX 8
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 3
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_SIGN_LMS

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>

#include <mp.h>
#include <crypto/sha256.h>
#include <crypto/lock.h>
#include <crypto/ct.h>
#include <crypto/lms.h>
#include <crypto/smp.h>
#include "rfc8554.h"

static inline void mp_interrupt_enable(void) { }

void test_printk(const char *fmt, ...) {
	(void)fmt;
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../ct/ct.c"
#include "../../../hash/sha256/sha256.c"
#include "../../../lock/lock.c"
#include "../lms.c"

#define NTHREAD 3
#define SAME_N 2

static int _failed;
static int _most;
static int _saw_parallel;
static int _done;
static int _hit;
static int _epoch;
static mp_crypto_lms_priv_t _same_sk;
static uint8_t _same_pub[MP_CRYPTO_LMS_PUB];
static uint8_t _same_sig[NTHREAD][SAME_N][MP_CRYPTO_LMS_SIG];
static mp_kernel_t _kernel;
static mp_task_handler_t _hdl;

static void _fail(const char *msg) {
	__atomic_add_fetch(&_failed, 1, __ATOMIC_RELAXED);
	fprintf(stderr, "lms smp: %s\n", msg);
}

static void _barrier(int nthreads) {
	int e, c;

	e = __atomic_load_n(&_epoch, __ATOMIC_SEQ_CST);
	c = __atomic_add_fetch(&_hit, 1, __ATOMIC_SEQ_CST);
	if(c == nthreads) {
		__atomic_store_n(&_hit, 0, __ATOMIC_SEQ_CST);
		__atomic_store_n(&_epoch, e + 1, __ATOMIC_SEQ_CST);
	} else {
		while(__atomic_load_n(&_epoch, __ATOMIC_SEQ_CST) == e)
			;
	}
}

static mp_ret_t _ok(const mp_crypto_lms_priv_t *priv, void *user) {
	(void)priv;
	(void)user;
	return(TRUE);
}

static uint32_t _be32(const uint8_t *p) {
	return((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]);
}

static int _ws_held(void) {
	unsigned int i, n;

	n = 0;
	for(i = 0; i < MP_CRYPTO_LMS_SLOTS; i++) {
		if(__atomic_load_n(&_lms_pool_slots[i].owner, __ATOMIC_RELAXED))
			n++;
	}
	return((int)n);
}

static int _q_held(void) {
	return(__atomic_load_n(&_lms_q_pool_slots[0].owner, __ATOMIC_RELAXED) != NULL);
}

static void _note(void) {
	int n, m;

	n = _ws_held();
	m = __atomic_load_n(&_most, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&_most, &m, n, 0,
			__ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
	if(n > MP_CRYPTO_LMS_SLOTS)
		_fail("holders");
	if(n >= 2 && !_q_held())
		__atomic_store_n(&_saw_parallel, 1, __ATOMIC_RELAXED);
}

static void *_watch(void *arg) {
	(void)arg;
	while(__atomic_load_n(&_done, __ATOMIC_ACQUIRE) < NTHREAD)
		_note();
	_note();
	return(NULL);
}

static int _rfc(mp_crypto_lms_priv_t *sk, uint8_t *pub, uint8_t *sig) {
	uint8_t in[48];

	memcpy(in, rfc8554_tc2_l1_seed, 32);
	memcpy(in + 32, rfc8554_tc2_l1_I, 16);
	if(mp_crypto_lms_keypair(in, sizeof(in), sk, pub) != TRUE)
		return(0);
	if(memcmp(pub, rfc8554_tc2_l1_pub, MP_CRYPTO_LMS_PUB) != 0)
		return(0);
	if(memcmp(sk->seed, rfc8554_tc2_l1_seed, 32) != 0 || memcmp(sk->I, rfc8554_tc2_l1_I, 16) != 0)
		return(0);
	sk->q = rfc8554_tc2_l1_q;
	sk->persist = _ok;
	sk->load = NULL;
	sk->user = NULL;
	if(mp_crypto_lms_sign(sk, rfc8554_tc2_l1_msg, sizeof(rfc8554_tc2_l1_msg), sig) != MP_CRYPTO_LMS_SIG)
		return(0);
	if(sk->q != rfc8554_tc2_l1_q + 1)
		return(0);
	if(memcmp(sig, rfc8554_tc2_l1_sig, MP_CRYPTO_LMS_SIG) != 0)
		return(0);
	if(mp_crypto_lms_verify(pub, rfc8554_tc2_l1_msg, sizeof(rfc8554_tc2_l1_msg), sig, MP_CRYPTO_LMS_SIG) != YES)
		return(0);
	return(1);
}

static void *_same(void *arg) {
	int id, i;
	static const char msg[] = "miniPhi";

	id = (int)(intptr_t)arg;
	_barrier(NTHREAD);
	for(i = 0; i < SAME_N; i++) {
		if(mp_crypto_lms_sign(&_same_sk, msg, 7, _same_sig[id][i]) != MP_CRYPTO_LMS_SIG)
			_fail("same sign");
	}
	__atomic_add_fetch(&_done, 1, __ATOMIC_RELEASE);
	return(NULL);
}

static void *_diff(void *arg) {
	int id;
	mp_crypto_lms_priv_t sk, own;
	uint8_t pub[MP_CRYPTO_LMS_PUB], opub[MP_CRYPTO_LMS_PUB];
	uint8_t sig[MP_CRYPTO_LMS_SIG], osig[MP_CRYPTO_LMS_SIG];
	uint8_t seed[32];
	static const char msg[] = "miniPhi";

	id = (int)(intptr_t)arg;
	_barrier(NTHREAD);
	if(!_rfc(&sk, pub, sig))
		_fail("rfc");
	memset(seed, (uint8_t)(0x30 + id), sizeof(seed));
	if(mp_crypto_lms_keypair(seed, sizeof(seed), &own, opub) != TRUE)
		_fail("diff key");
	own.persist = _ok;
	own.load = NULL;
	own.user = NULL;
	if(mp_crypto_lms_sign(&own, msg, 7, osig) != MP_CRYPTO_LMS_SIG)
		_fail("diff sign");
	if(_be32(osig) != 0 || own.q != 1)
		_fail("diff q");
	if(mp_crypto_lms_verify(opub, msg, 7, osig, MP_CRYPTO_LMS_SIG) != YES)
		_fail("diff verify");
	__atomic_add_fetch(&_done, 1, __ATOMIC_RELEASE);
	return(NULL);
}

static int _run(void *(*fn)(void *)) {
	pthread_t watch;
	void *ids[NTHREAD];
	int i;

	__atomic_store_n(&_done, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&_most, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&_saw_parallel, 0, __ATOMIC_RELAXED);
	for(i = 0; i < NTHREAD; i++)
		ids[i] = (void *)(intptr_t)i;
	if(pthread_create(&watch, NULL, _watch, NULL) != 0) {
		_fail("watch");
		return(1);
	}
	if(smp_run(NTHREAD, fn, ids) != 0)
		_fail("threads");
	__atomic_store_n(&_done, NTHREAD, __ATOMIC_RELEASE);
	if(pthread_join(watch, NULL) != 0)
		_fail("join watch");
	if(__atomic_load_n(&_most, __ATOMIC_RELAXED) < 2 || __atomic_load_n(&_most, __ATOMIC_RELAXED) > MP_CRYPTO_LMS_SLOTS)
		_fail("parallel slots");
	if(!__atomic_load_n(&_saw_parallel, __ATOMIC_RELAXED))
		_fail("reservation overlapped the signature");
	return(__atomic_load_n(&_failed, __ATOMIC_RELAXED) != 0);
}

static int _check_same(void) {
	uint8_t seen[MP_CRYPTO_LMS_LEAVES];
	static const char msg[] = "miniPhi";
	int t, i, n;
	uint32_t q;

	memset(seen, 0, sizeof(seen));
	n = 0;
	for(t = 0; t < NTHREAD; t++) {
		for(i = 0; i < SAME_N; i++) {
			q = _be32(_same_sig[t][i]);
			if(q >= (uint32_t)(NTHREAD * SAME_N) || seen[q]) {
				_fail("same leaf reused");
				return(1);
			}
			seen[q] = 1;
			n++;
			if(mp_crypto_lms_verify(_same_pub, msg, 7, _same_sig[t][i], MP_CRYPTO_LMS_SIG) != YES) {
				_fail("same verify");
				return(1);
			}
		}
	}
	if(n != NTHREAD * SAME_N || _same_sk.q != (uint32_t)n) {
		_fail("same counter");
		return(1);
	}
	if(mp_crypto_lms_remaining(&_same_sk) != (uint32_t)MP_CRYPTO_LMS_LEAVES - _same_sk.q) {
		_fail("same remaining");
		return(1);
	}
	return(0);
}

static int _drained(void) {
	unsigned int i;

	for(i = 0; i < MP_CRYPTO_LMS_SLOTS; i++) {
		if(_lms_pool_slots[i].depth != 0 || _lms_pool_slots[i].owner != NULL) {
			_fail("workspace leaked");
			return(1);
		}
	}
	if(_lms_q_pool.count != 1 || _lms_q_pool_slots[0].depth != 0 || _lms_q_pool_slots[0].owner != NULL) {
		_fail("reservation leaked");
		return(1);
	}
	for(i = 0; i < MP_CPUS; i++) {
		if(mp_task_sched_runpri((int)i) != 0) {
			_fail("priority");
			return(1);
		}
	}
	return(0);
}

int main(void) {
	uint8_t seed[32];

	smp_watchdog(120);
	memset(&_kernel, 0, sizeof(_kernel));
	mp_task_init(&_kernel, &_hdl);
	if(_lms_q_pool.count != 1 || MP_CRYPTO_LMS_SLOTS < 2) {
		_fail("slots");
		return(1);
	}
	memset(seed, 0x41, sizeof(seed));
	if(mp_crypto_lms_keypair(seed, sizeof(seed), &_same_sk, _same_pub) != TRUE) {
		_fail("same key");
		return(1);
	}
	_same_sk.persist = _ok;
	_same_sk.load = NULL;
	_same_sk.user = NULL;
	if(_run(_same))
		return(1);
	if(_check_same())
		return(1);
	if(_run(_diff))
		return(1);
	if(_drained())
		return(1);
	printf("lms smp: 3 threads, slots %d, same-key leaves distinct\n", MP_CRYPTO_LMS_SLOTS);
	return(0);
}
