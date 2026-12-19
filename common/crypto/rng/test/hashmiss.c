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

/* Host test of a configured hash absent from the build: concurrent callers
 * must not silently select SHA-256, read the HSM, seed, or duplicate the
 * warning. The task path repeats the same fail-closed checks. Not linked
 * into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <pthread.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 2
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_RNG_HSM
#define SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG
#define SUPPORT_COMMON_CRYPTO_RNG
#define MP_ARCH_HSM
#define MP_CRYPTO_RNG_HASH SM3

#include <mp.h>

static inline void mp_interrupt_enable(void) { }

#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/sha256.h>
#include <crypto/hash.h>
#include <crypto/hmac.h>
#include <crypto/hsm.h>
#include <crypto/hmac_drbg.h>
#include <crypto/rng.h>
#include <hostcrypto.h>

static int printed;
static pthread_mutex_t printLock = PTHREAD_MUTEX_INITIALIZER;
static volatile int go;
static int hsmReads;
static char said[256];
static uint32_t noise = 0x2545F491u;

void test_printk(const char *fmt, ...) {
	pthread_mutex_lock(&printLock);
	printed++;
	snprintf(said, sizeof(said), "%s", fmt);
	pthread_mutex_unlock(&printLock);
}

static uint8_t _next(void) {
	noise ^= noise << 13;
	noise ^= noise >> 17;
	noise ^= noise << 5;
	return((uint8_t)(noise >> 24));
}

mp_bool_t mp_arch_hsm_entropy(void *out, unsigned int size) {
	uint8_t *b = out;
	unsigned int i;

	hsmReads++;
	for(i = 0; i < size; i++)
		b[i] = _next();
	return(YES);
}

int mp_cpu_id(void) {
	return(0);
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
#include "../hsm/hsm.c"
#include "../hmac_drbg/hmac_drbg.c"
#include "../index.c"

static mp_kernel_t kernel;

static void *_read_hash(void *arg) {
	(void)arg;
	while(__atomic_load_n(&go, __ATOMIC_ACQUIRE) == 0)
		;
	(void)mp_crypto_rng_hash();
	return(NULL);
}

int main(void) {
	uint8_t out[32];
	pthread_t readers[4];
	int i;

	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);
	for(i = 0; i < 4; i++)
		if(pthread_create(&readers[i], NULL, _read_hash, NULL) != 0)
			return(host_fail("rng hash readers"));
	__atomic_store_n(&go, 1, __ATOMIC_RELEASE);
	for(i = 0; i < 4; i++)
		pthread_join(readers[i], NULL);
	if(printed != 1 || hsmReads != 0)
		return(host_fail("rng concurrent hash warning"));
	printed = 0;
	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != NO || hsmReads != 0 || printed != 1)
		return(host_fail("rng missing hash seeded"));
	if(!strstr(said, "absent or unusable"))
		return(host_fail("rng missing hash warning"));
	if(mp_crypto_rng_bytes(out, sizeof(out)) != FALSE)
		return(host_fail("rng missing hash draw"));
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(printed != 1 || hsmReads != 0)
		return(host_fail("rng missing hash repeated"));
	if(mp_crypto_rng_hash() != NULL || printed != 1)
		return(host_fail("rng missing hash label"));
	mp_crypto_rng_stop();
	return(0);
}
