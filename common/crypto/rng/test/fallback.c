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

/* Host test of the source combiner: a working HSM and healthy ADC are
 * combined without warning; a refusing HSM leaves the ADC source with one
 * warning, and the draws work. Not linked into the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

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
#define MP_ADC_CHANNEL_TEMP 16
#define MP_ADC_CHANNEL_VREF 17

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

static char said[256];
static int printed;
static int adcWarn;
static int refuse;
static int adcReads;
static uint32_t noise = 0x2545F491u;

void test_printk(const char *fmt, ...) {
	printed++;
	if(strstr(fmt, "seeded from fallback"))
		adcWarn++;
	snprintf(said, sizeof(said), "%s", fmt);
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

	if(refuse)
		return(NO);
	for(i = 0; i < size; i++)
		b[i] = _next();
	return(YES);
}

int mp_adc_convert(int channel) {
	(void)channel;
	adcReads++;
	return((int)_next() << 4 | (int)(_next() & 15));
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

int main(void) {
	uint8_t a[32], b[32];

	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);

	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 0 || adcReads == 0)
		return(host_fail("rng combined seed"));
	if(_mp_crypto_rng_usedSources != (_MP_CRYPTO_RNG_SOURCE_HSM | _MP_CRYPTO_RNG_SOURCE_ADC) || _mp_crypto_rng_failedSources != 0)
		return(host_fail("rng combined sources"));
	if(mp_crypto_rng_bytes(a, sizeof(a)) != TRUE)
		return(host_fail("rng hsm draw"));
	mp_crypto_rng_stop();

	refuse = 1;
	printed = 0;
	adcWarn = 0;
	adcReads = 0;
	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || adcReads == 0)
		return(host_fail("rng fallback seed"));
	if(_mp_crypto_rng_usedSources != _MP_CRYPTO_RNG_SOURCE_ADC || _mp_crypto_rng_failedSources != _MP_CRYPTO_RNG_SOURCE_HSM)
		return(host_fail("rng fallback sources"));
	if(adcWarn != 1 || !strstr(said, "HSM refused"))
		return(host_fail("rng fallback warning"));
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(adcWarn != 1)
		return(host_fail("rng fallback warned more than once"));
	if(mp_crypto_rng_bytes(b, sizeof(b)) != TRUE || memcmp(a, b, sizeof(a)) == 0)
		return(host_fail("rng fallback draw"));
	mp_crypto_rng_stop();
	return(0);
}
