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

/* Host test of cycle-delta jitter with a scripted counter: wraparound and
 * varied deltas pass, constant deltas and counter read failures are refused,
 * jitter can seed alone with a fallback warning, ADC and jitter combine, and
 * a double failure preserves
 * an earlier seed but cannot produce a first one. Not linked into firmware. */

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
#define SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG
#define SUPPORT_COMMON_CRYPTO_RNG
#define MP_ARCH_CYCLE_COUNTER
#define MP_CRYPTO_RNG_JITTER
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
static int warningLate;
static int adcStuck;
static char said[256];
static uint32_t noise = 0x2545F491u;
static const uint32_t *steps;
static unsigned int stepIndex;
static uint32_t fakeNow;
static int fakeFail;

static int _ready_for_test(void);

void test_printk(const char *fmt, ...) {
	printed++;
	if(strstr(fmt, "fallback noise") && _ready_for_test() != 0)
		warningLate = 1;
	snprintf(said, sizeof(said), "%s", fmt);
}

mp_ret_t mp_clock_cycle(uint32_t *out) {
	uint32_t result = fakeNow;

	if(!out || fakeFail)
		return(FALSE);
	*out = result;
	if(stepIndex < MP_CRYPTO_RNG_JITTER_SAMPLES)
		fakeNow += steps[stepIndex++];
	return(TRUE);
}

static void _set_steps(const uint32_t *values, uint32_t initial) {
	steps = values;
	stepIndex = 0;
	fakeNow = initial;
}

static uint8_t _next(void) {
	noise ^= noise << 13;
	noise ^= noise >> 17;
	noise ^= noise << 5;
	return((uint8_t)(noise >> 24));
}

int mp_adc_convert(int channel) {
	(void)channel;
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
#include "../hmac_drbg/hmac_drbg.c"
#include "../index.c"

static int _ready_for_test(void) {
	return(_mp_crypto_rng_ready == YES ? 1 : 0);
}

static mp_kernel_t kernel;

static int _zero(const uint8_t *buf, unsigned int size) {
	unsigned int i;

	for(i = 0; i < size; i++)
		if(buf[i] != 0)
			return(0);
	return(1);
}

int main(void) {
	uint8_t out[MP_CRYPTO_RNG_JITTER_SAMPLES * 4];
	uint8_t a[32], b[32];
	uint32_t varying[MP_CRYPTO_RNG_JITTER_SAMPLES];
	uint32_t constant[MP_CRYPTO_RNG_JITTER_SAMPLES];
	unsigned int i;

	for(i = 0; i < MP_CRYPTO_RNG_JITTER_SAMPLES; i++) {
		varying[i] = i + 1;
		constant[i] = 7;
	}

	/* unsigned deltas remain valid when the counter wraps */
	_set_steps(varying, 0xFFFFFFF0u);
	if(_mp_crypto_rng_jitter(out, sizeof(out)) != sizeof(out))
		return(host_fail("jitter wrap refused"));
	if(mp_ct_load32(out) != 1 || mp_ct_load32(out + (MP_CRYPTO_RNG_JITTER_SAMPLES - 1) * 4) != MP_CRYPTO_RNG_JITTER_SAMPLES)
		return(host_fail("jitter delta encoding"));
	if(fakeNow != 0x00000200u)
		return(host_fail("jitter wrap arithmetic"));

	_set_steps(constant, 0);
	printed = 0;
	if(_mp_crypto_rng_jitter(out, sizeof(out)) != -1 || !_zero(out, sizeof(out)) || printed != 0)
		return(host_fail("jitter constant accepted"));
	if(_mp_crypto_rng_jitter(out, sizeof(out)) != -1 || printed != 0)
		return(host_fail("jitter direct warning"));
	fakeFail = 1;
	if(_mp_crypto_rng_jitter(out, sizeof(out)) != -2 || printed != 0)
		return(host_fail("jitter read failure accepted"));
	fakeFail = 0;

	/* jitter alone can perform the first seed, with ADC and fallback warnings */
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);
	adcStuck = 1;
	printed = 0;
	_set_steps(varying, 0x1000);
	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 2)
		return(host_fail("jitter only seed"));
	if(_mp_crypto_rng_usedSources != _MP_CRYPTO_RNG_SOURCE_JITTER || _mp_crypto_rng_failedSources != _MP_CRYPTO_RNG_SOURCE_ADC)
		return(host_fail("jitter only masks"));
	if(!strstr(said, "fallback noise") || warningLate != 0)
		return(host_fail("jitter only warning"));
	if(mp_crypto_rng_bytes(a, sizeof(a)) != TRUE)
		return(host_fail("jitter only draw"));

	/* healthy ADC and jitter are concatenated without another fallback warning */
	adcStuck = 0;
	_set_steps(varying, 0x2000);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_usedSources != (_MP_CRYPTO_RNG_SOURCE_ADC | _MP_CRYPTO_RNG_SOURCE_JITTER) || _mp_crypto_rng_failedSources != 0 || printed != 2)
		return(host_fail("jitter combined masks"));
	if(mp_crypto_rng_bytes(b, sizeof(b)) != TRUE || memcmp(a, b, sizeof(a)) == 0)
		return(host_fail("jitter combined draw"));

	/* constant deltas refuse only jitter; ADC continues */
	printed = 0;
	_set_steps(constant, 0x3000);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 1)
		return(host_fail("jitter degraded"));
	if(_mp_crypto_rng_usedSources != _MP_CRYPTO_RNG_SOURCE_ADC || _mp_crypto_rng_failedSources != _MP_CRYPTO_RNG_SOURCE_JITTER)
		return(host_fail("jitter degraded masks"));
	if(!strstr(said, "too little variation"))
		return(host_fail("jitter degraded warning"));
	_set_steps(constant, 0x4000);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(printed != 1)
		return(host_fail("jitter degraded warned twice"));

	/* a counter read failure is distinct from a health refusal */
	fakeFail = 1;
	printed = 0;
	_set_steps(varying, 0x4500);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 1)
		return(host_fail("jitter read failure seed"));
	if(_mp_crypto_rng_usedSources != _MP_CRYPTO_RNG_SOURCE_ADC || _mp_crypto_rng_failedSources != _MP_CRYPTO_RNG_SOURCE_JITTER)
		return(host_fail("jitter read failure masks"));
	if(!strstr(said, "read failed"))
		return(host_fail("jitter read failure warning"));
	fakeFail = 0;

	/* both sources fail: the previous seed remains, but restart cannot seed */
	adcStuck = 1;
	printed = 0;
	_set_steps(constant, 0x5000);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || printed != 0)
		return(host_fail("jitter double failure state"));
	if(_mp_crypto_rng_usedSources != 0 || _mp_crypto_rng_failedSources != (_MP_CRYPTO_RNG_SOURCE_ADC | _MP_CRYPTO_RNG_SOURCE_JITTER))
		return(host_fail("jitter double failure masks"));
	mp_crypto_rng_stop();
	printed = 0;
	_set_steps(constant, 0x6000);
	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != NO || printed != 2)
		return(host_fail("jitter first seed double failure"));
	if(mp_crypto_rng_bytes(a, sizeof(a)) != FALSE)
		return(host_fail("jitter first seed draw"));
	mp_crypto_rng_stop();
	return(0);
}
