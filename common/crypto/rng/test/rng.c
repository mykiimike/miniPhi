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

/* Host test of the running generator on the die-sensor path: no draw
 * before the seed, a stuck or flat converter is refused, the seed warns
 * once, and two pthreads on distinct cpu ids draw without ever sharing an
 * output. The host interrupt mask is a no-op; this does not prove
 * same-core exclusion. Not linked into the firmware. */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <pthread.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 2
#define MP_CRYPTO_RNG_RESEED 100000
#define MP_CRYPTO_RNG_PERIOD 3600000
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

static int printed;
static int stuck;
static int flat;
static unsigned int flatN;
static uint32_t noise = 0x2545F491u;
static __thread int _cpu;

void test_printk(const char *fmt, ...) {
	(void)fmt;
	printed++;
}

int mp_adc_convert(int channel) {
	(void)channel;
	if(stuck)
		return(0x123);
	if(flat)
		return((int)((flatN++ & 1) ? 0x100 : 0x1FF));
	noise ^= noise << 13;
	noise ^= noise >> 17;
	noise ^= noise << 5;
	return((int)(noise & 0xFFF));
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

#define DRAWS 20000
#define BLOCK 16

static mp_kernel_t kernel;
static uint8_t drawn[2][DRAWS][BLOCK];
static volatile int refused;

static void *_draw(void *arg) {
	int i, cpu = (int)(intptr_t)arg;

	_cpu = cpu;
	for(i = 0; i < DRAWS; i++)
		if(mp_crypto_rng_bytes(drawn[cpu][i], BLOCK) != TRUE)
			refused = 1;
	return(NULL);
}

static int _cmp(const void *a, const void *b) {
	return(memcmp(a, b, BLOCK));
}

int main(void) {
	uint8_t buf[BLOCK];
	pthread_t t0, t1;
	int i;

	_cpu = 0;
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);
	mp_crypto_rng_start(&kernel);
	if(!_mp_crypto_rng_task)
		return(host_fail("rng task"));
	if(mp_crypto_rng_bytes(buf, sizeof(buf)) != FALSE)
		return(host_fail("rng drew before the seed"));

	stuck = 1;
	printed = 0;
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready == YES || mp_crypto_rng_bytes(buf, sizeof(buf)) != FALSE)
		return(host_fail("rng seeded from a stuck converter"));
	if(printed != 1)
		return(host_fail("rng stuck message"));

	stuck = 0;
	flat = 1;
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready == YES || mp_crypto_rng_bytes(buf, sizeof(buf)) != FALSE)
		return(host_fail("rng seeded from a flat converter"));
	if(printed != 1)
		return(host_fail("rng flat warned twice"));
	flat = 0;

	printed = 0;
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 1)
		return(host_fail("rng seed warning"));
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(printed != 1)
		return(host_fail("rng warned twice"));

	if(pthread_create(&t0, NULL, _draw, (void *)(intptr_t)0) != 0 ||
	   pthread_create(&t1, NULL, _draw, (void *)(intptr_t)1) != 0)
		return(host_fail("rng threads"));
	pthread_join(t0, NULL);
	pthread_join(t1, NULL);
	if(refused)
		return(host_fail("rng refused a draw"));
	if(_mp_crypto_rng_pool_slots[0].depth != 0 || _mp_crypto_rng_pool_slots[0].owner != NULL
		|| _mp_crypto_global_slots[0].depth != 0)
		return(host_fail("rng lock left held"));
	if(_mp_crypto_rng_draws != 2ul * DRAWS)
		return(host_fail("rng lost a draw count"));

	qsort(drawn, 2 * DRAWS, BLOCK, _cmp);
	for(i = 1; i < 2 * DRAWS; i++)
		if(memcmp(((uint8_t *)drawn) + (i - 1) * BLOCK, ((uint8_t *)drawn) + i * BLOCK, BLOCK) == 0)
			return(host_fail("rng two draws shared an output"));

	mp_crypto_rng_stop();
	if(mp_crypto_rng_bytes(buf, sizeof(buf)) != FALSE)
		return(host_fail("rng drew after stop"));
	return(0);
}
