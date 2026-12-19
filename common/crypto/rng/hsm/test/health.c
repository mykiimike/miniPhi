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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Host test of the HSM health tests and failure window against a simulated
 * block: uniform bytes pass, bias and runs are refused, eight successes
 * expire old failures, three non-consecutive failures within eight reads
 * latch the source, and concurrent callers leave the pool unlocked. Not
 * linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <pthread.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 4
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_RNG_HSM
#define MP_ARCH_HSM
#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/hsm.h>
#include <hostcrypto.h>

static int printed;
static __thread int _cpu;

void test_printk(const char *fmt, ...) {
	(void)fmt;
	__atomic_add_fetch(&printed, 1, __ATOMIC_RELAXED);
}

enum { UNIFORM, BIASED, RUN, STUCK, REFUSE };
static int mode;
static uint32_t state = 0x9E3779B9u;

static uint8_t _next(void) {
	uint32_t old = __atomic_load_n(&state, __ATOMIC_RELAXED);
	uint32_t next;

	do {
		next = old;
		next ^= next << 13;
		next ^= next >> 17;
		next ^= next << 5;
	} while(!__atomic_compare_exchange_n(&state, &old, next, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED));
	return((uint8_t)(next >> 24));
}

mp_bool_t mp_arch_hsm_entropy(void *out, unsigned int size) {
	uint8_t *b = out;
	unsigned int i;

	if(mode == REFUSE)
		return(NO);
	for(i = 0; i < size; i++) {
		uint8_t x = _next();

		if(mode == BIASED)
			b[i] = (x < 179) ? 0x55 : _next();
		else if(mode == STUCK)
			b[i] = 0xA7;
		else
			b[i] = x;
	}
	if(mode == RUN && size > 30)
		memset(b + 5, 0x3C, 21);
	return(YES);
}

int mp_cpu_id(void) {
	return(_cpu);
}

mp_bool_t mp_cpu_start(int cpu, void (*entry)(void)) {
	(void)cpu;
	(void)entry;
	return(NO);
}

void mp_cpu_kick(int cpu) {
	(void)cpu;
}

void mp_cpu_pend(int cpu) {
	(void)cpu;
}

void mp_cpu_idle(void) {
}

#include <system/task/task.c>
#include <system/task/sched/preempt.c>
#include "../../../lock/lock.c"
#include "../../../ct/ct.c"
#include "../hsm.c"

static mp_kernel_t kernel;
static volatile int refused;

static int _all(const uint8_t *b, unsigned int n, uint8_t v) {
	unsigned int i;

	for(i = 0; i < n; i++)
		if(b[i] != v)
			return(0);
	return(1);
}

static int _uniform(uint8_t *buf, unsigned int count) {
	unsigned int i;

	mode = UNIFORM;
	for(i = 0; i < count; i++)
		if(mp_crypto_hsm_entropy(buf, 64) != TRUE)
			return(0);
	return(1);
}

static void *_draw(void *arg) {
	uint8_t buf[64];
	int i;

	_cpu = (int)(intptr_t)arg;
	for(i = 0; i < 2000; i++)
		if(mp_crypto_hsm_entropy(buf, sizeof(buf)) != TRUE)
			__atomic_store_n(&refused, 1, __ATOMIC_RELAXED);
	return(NULL);
}

int main(void) {
	uint8_t buf[64];
	pthread_t threads[4];
	int i;

	_cpu = 0;
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);

	mode = UNIFORM;
	for(i = 0; i < 20000; i++)
		if(mp_crypto_hsm_entropy(buf, sizeof(buf)) != TRUE)
			return(host_fail("hsm uniform refused"));
	if(_all(buf, sizeof(buf), 0))
		return(host_fail("hsm uniform zero"));

	/* one byte in 0.7 is 0x55: above the 311 / 512 cutoff */
	mode = BIASED;
	refused = 0;
	for(i = 0; i < 64 && !refused; i++)
		if(mp_crypto_hsm_entropy(buf, sizeof(buf)) != TRUE)
			refused = 1;
	if(!refused || !_all(buf, sizeof(buf), 0))
		return(host_fail("hsm biased"));

	/* one recovery read and eight more expire the biased failure */
	if(!_uniform(buf, 9))
		return(host_fail("hsm recovers"));

	printed = 0;
	mode = RUN;
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) == TRUE || !_all(buf, sizeof(buf), 0))
		return(host_fail("hsm run of 21"));
	if(printed != 0 || !_uniform(buf, 9) || printed != 0)
		return(host_fail("hsm old failure did not expire"));

	/* concurrent readers share the health state behind the HSM pool */
	mode = UNIFORM;
	refused = 0;
	printed = 0;
	for(i = 0; i < 4; i++)
		if(pthread_create(&threads[i], NULL, _draw, (void *)(intptr_t)i) != 0)
			return(host_fail("hsm threads"));
	for(i = 0; i < 4; i++)
		pthread_join(threads[i], NULL);
	if(refused || printed != 0)
		return(host_fail("hsm concurrent read"));
	if(_mp_crypto_hsm_pool_slots[0].depth != 0 || _mp_crypto_hsm_pool_slots[0].owner != NULL)
		return(host_fail("hsm lock left held"));

	/* three failures in five reads latch even with successes between them */
	mode = REFUSE;
	memset(buf, 0xEE, sizeof(buf));
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) == TRUE || !_all(buf, sizeof(buf), 0))
		return(host_fail("hsm refuse"));
	if(!_uniform(buf, 1))
		return(host_fail("hsm window success one"));
	mode = RUN;
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) == TRUE)
		return(host_fail("hsm window run"));
	if(!_uniform(buf, 1))
		return(host_fail("hsm window success two"));
	printed = 0;
	mode = STUCK;
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) == TRUE)
		return(host_fail("hsm sliding latch"));
	if(printed != 1)
		return(host_fail("hsm latch message"));
	mode = UNIFORM;
	if(mp_crypto_hsm_entropy(buf, sizeof(buf)) == TRUE)
		return(host_fail("hsm latched"));
	if(_mp_crypto_hsm_pool_slots[0].depth != 0 || _mp_crypto_hsm_pool_slots[0].owner != NULL)
		return(host_fail("hsm final lock left held"));
	return(0);
}
