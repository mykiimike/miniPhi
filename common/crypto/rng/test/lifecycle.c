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

/* Host regression test for stop during source sampling. The RNG callback and
 * stop run on different pthreads: stop invalidates the generation and the
 * callback must abort without reinitializing or publishing the DRBG. Not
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
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG
#define SUPPORT_COMMON_CRYPTO_RNG
#define MP_ADC_CHANNEL_TEMP 16
#define MP_ADC_CHANNEL_VREF 17

#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hmac_drbg.h>
#include <crypto/rng.h>
#include <hostcrypto.h>

static volatile int publishedAfterStop;
static volatile int earlyStop;
static volatile int stopDuring;
static volatile int stopGo;
static volatile int stopDone;
static __thread int _cpu;
static uint32_t noise = 0x2545F491u;

void test_printk(const char *fmt, ...) {
	(void)fmt;
	if(__atomic_load_n(&stopDone, __ATOMIC_ACQUIRE) != 0)
		__atomic_store_n(&publishedAfterStop, 1, __ATOMIC_RELEASE);
}

static uint8_t _next(void) {
	noise ^= noise << 13;
	noise ^= noise >> 17;
	noise ^= noise << 5;
	return((uint8_t)(noise >> 24));
}

int mp_adc_convert(int channel) {
	(void)channel;
	if(__atomic_exchange_n(&stopDuring, 0, __ATOMIC_RELAXED) != 0)
		__atomic_store_n(&stopGo, 1, __ATOMIC_RELEASE);
	return((int)_next() << 4 | (int)(_next() & 15));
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
#include "../../lock/lock.c"
#include "../../ct/ct.c"
#include "../../hash/sha256/sha256.c"
#include "../../hash/index.c"
#include "../../mac/hmac/hmac.c"
#include "../hmac_drbg/hmac_drbg.c"
#include "../index.c"

static mp_kernel_t kernel;

static void *_wake_rng(void *arg) {
	mp_task_t *task = arg;

	_cpu = 1;
	_mp_crypto_rng_wake(task);
	return(NULL);
}

static void *_stop_rng(void *arg) {
	_cpu = (int)(intptr_t)arg;
	while(__atomic_load_n(&stopGo, __ATOMIC_ACQUIRE) == 0)
		;
	mp_crypto_rng_stop();
	{
		uint8_t out[32];
		mp_crypto_lock_t key = _mp_crypto_rng_lock();
		mp_bool_t clean = _mp_crypto_rng_ready == NO && _mp_crypto_rng_drbg.algo == NULL ? YES : NO;

		_mp_crypto_rng_unlock(key);
		if(clean == NO || mp_crypto_rng_bytes(out, sizeof(out)) != FALSE)
			__atomic_store_n(&earlyStop, 1, __ATOMIC_RELEASE);
	}
	__atomic_add_fetch(&stopDone, 1, __ATOMIC_RELEASE);
	return(NULL);
}

int main(void) {
	pthread_t rngThread, stopThread, stopThread2;
	mp_task_t *task;
	uint8_t out[32];

	_cpu = 0;
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);
	mp_crypto_rng_start(&kernel);
	task = _mp_crypto_rng_task;
	if(!task)
		return(host_fail("lifecycle task"));
	stopDuring = 1;
	if(pthread_create(&stopThread, NULL, _stop_rng, (void *)(intptr_t)2) != 0)
		return(host_fail("lifecycle stop thread"));
	if(pthread_create(&stopThread2, NULL, _stop_rng, (void *)(intptr_t)3) != 0)
		return(host_fail("lifecycle second stop thread"));
	if(pthread_create(&rngThread, NULL, _wake_rng, task) != 0)
		return(host_fail("lifecycle RNG thread"));
	pthread_join(rngThread, NULL);
	pthread_join(stopThread, NULL);
	pthread_join(stopThread2, NULL);
	if(__atomic_load_n(&stopDone, __ATOMIC_ACQUIRE) != 2 || earlyStop != 0)
		return(host_fail("lifecycle concurrent stop incomplete"));
	if(_mp_crypto_rng_ready != NO || _mp_crypto_rng_task != NULL || _mp_crypto_rng_drbg.algo != NULL)
		return(host_fail("lifecycle reseed resurrected"));
	if(publishedAfterStop != 0)
		return(host_fail("lifecycle callback published"));
	if(mp_crypto_rng_bytes(out, sizeof(out)) != FALSE)
		return(host_fail("lifecycle draw after stop"));
	mp_crypto_rng_stop();
	return(0);
}
