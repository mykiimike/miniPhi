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

/* Host test of the multi-source combiner: healthy sources are concatenated,
 * either source can fail without losing the other, warnings are independent
 * and emitted once, a double failure preserves an earlier seed, and a double
 * failure before the first seed keeps the generator unready. Not linked into
 * the firmware. */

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

static int printed;
static int hsmRefuse;
static int adcStuck;
static int adcDown;
static int hsmReads;
static int adcReads;
static char said[256];
static uint32_t noise = 0x2545F491u;

void test_printk(const char *fmt, ...) {
	printed++;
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

	hsmReads++;
	if(hsmRefuse)
		return(NO);
	for(i = 0; i < size; i++)
		b[i] = _next();
	return(YES);
}

int mp_adc_convert(int channel) {
	(void)channel;
	adcReads++;
	if(adcDown)
		return(-1);
	if(adcStuck)
		return(0x123);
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
	int reads;

	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);
	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 0 || hsmReads == 0 || adcReads == 0)
		return(host_fail("combiner healthy seed"));
	if(_mp_crypto_rng_usedSources != (_MP_CRYPTO_RNG_SOURCE_HSM | _MP_CRYPTO_RNG_SOURCE_ADC) || _mp_crypto_rng_failedSources != 0)
		return(host_fail("combiner healthy masks"));
	if(mp_crypto_rng_bytes(a, sizeof(a)) != TRUE)
		return(host_fail("combiner healthy draw"));

	/* ADC alone fails: HSM continues with one source warning */
	adcStuck = 1;
	printed = 0;
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 1)
		return(host_fail("combiner ADC degraded"));
	if(_mp_crypto_rng_usedSources != _MP_CRYPTO_RNG_SOURCE_HSM || _mp_crypto_rng_failedSources != _MP_CRYPTO_RNG_SOURCE_ADC)
		return(host_fail("combiner ADC masks"));
	if(!strstr(said, "too few levels"))
		return(host_fail("combiner ADC warning"));
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(printed != 1)
		return(host_fail("combiner ADC warned twice"));
	if(mp_crypto_rng_bytes(b, sizeof(b)) != TRUE || memcmp(a, b, sizeof(a)) == 0)
		return(host_fail("combiner ADC draw"));

	/* HSM alone fails: ADC continues and its fallback warning is independent */
	adcStuck = 0;
	hsmRefuse = 1;
	printed = 0;
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 2)
		return(host_fail("combiner HSM degraded"));
	if(_mp_crypto_rng_usedSources != _MP_CRYPTO_RNG_SOURCE_ADC || _mp_crypto_rng_failedSources != _MP_CRYPTO_RNG_SOURCE_HSM)
		return(host_fail("combiner HSM masks"));
	if(!strstr(said, "HSM refused"))
		return(host_fail("combiner HSM warning"));
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(printed != 2)
		return(host_fail("combiner HSM warned twice"));

	/* the third HSM failure latches it; the double failure keeps the old seed */
	adcStuck = 1;
	printed = 0;
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 1)
		return(host_fail("combiner double failure state"));
	if(_mp_crypto_rng_usedSources != 0 || _mp_crypto_rng_failedSources != (_MP_CRYPTO_RNG_SOURCE_HSM | _MP_CRYPTO_RNG_SOURCE_ADC))
		return(host_fail("combiner double failure masks"));

	/* after restart, the latched HSM and a stuck ADC cannot produce a first seed */
	mp_crypto_rng_stop();
	printed = 0;
	reads = hsmReads;
	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != NO || printed != 1 || hsmReads != reads)
		return(host_fail("combiner first seed double failure"));
	if(_mp_crypto_rng_usedSources != 0 || _mp_crypto_rng_failedSources != (_MP_CRYPTO_RNG_SOURCE_HSM | _MP_CRYPTO_RNG_SOURCE_ADC))
		return(host_fail("combiner first seed masks"));
	if(mp_crypto_rng_bytes(a, sizeof(a)) != FALSE)
		return(host_fail("combiner first seed draw"));

	/* a missing converter is quiet and still cannot produce a first seed */
	adcStuck = 0;
	adcDown = 1;
	printed = 0;
	mp_crypto_rng_stop();
	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != NO || printed != 0)
		return(host_fail("combiner missing converter warning"));
	if(_mp_crypto_rng_usedSources != 0 || _mp_crypto_rng_failedSources != (_MP_CRYPTO_RNG_SOURCE_HSM | _MP_CRYPTO_RNG_SOURCE_ADC))
		return(host_fail("combiner missing converter masks"));
	if(mp_crypto_rng_bytes(a, sizeof(a)) != FALSE)
		return(host_fail("combiner missing converter draw"));
	mp_crypto_rng_stop();
	return(0);
}
