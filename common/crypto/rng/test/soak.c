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

/* Ten-second host soak and throughput test of the complete HSM + ADC +
 * jitter combiner. Sources are simulated: this measures host robustness and
 * throughput, not physical entropy quality or target cycle performance. */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#define MP_HOST_TASK
#define MP_TASK_MAX 4
#define MP_TASK_SCHEDULER 2
#define MP_CPUS 1
#define SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_LOCK
#define SUPPORT_COMMON_CRYPTO_HASH
#define SUPPORT_COMMON_CRYPTO_HASH_SHA256
#define SUPPORT_COMMON_CRYPTO_MAC_HMAC
#define SUPPORT_COMMON_CRYPTO_RNG_HSM
#define SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG
#define SUPPORT_COMMON_CRYPTO_RNG
#define MP_ARCH_HSM
#ifndef MP_RNG_SOAK_NO_JITTER
	#define MP_ARCH_CYCLE_COUNTER
	#define MP_CRYPTO_RNG_JITTER
#endif
#ifndef MP_CRYPTO_RNG_PERIOD
	#define MP_CRYPTO_RNG_PERIOD 100
#endif
#define MP_ADC_CHANNEL_TEMP 16
#define MP_ADC_CHANNEL_VREF 17

#ifndef MP_RNG_SOAK_MS
	#define MP_RNG_SOAK_MS 10000UL
#endif
#ifndef MP_RNG_SOAK_BLOCK
	#define MP_RNG_SOAK_BLOCK 32
#endif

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
static uint32_t noise = 0x2545F491u;
#ifndef MP_RNG_SOAK_NO_JITTER
static uint32_t fakeNow;
static unsigned int cycleIndex;
#endif
static unsigned long hsmReads;
static unsigned long adcReads;

void test_printk(const char *fmt, ...) {
	(void)fmt;
	printed++;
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

int mp_adc_convert(int channel) {
	(void)channel;
	adcReads++;
	return((int)_next() << 4 | ((int)_next() & 15));
}

#ifndef MP_RNG_SOAK_NO_JITTER
mp_ret_t mp_clock_cycle(uint32_t *out) {
	if(!out)
		return(FALSE);
	*out = fakeNow;
	fakeNow += 1u + (cycleIndex++ & 7u);
	return(TRUE);
}
#endif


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

static mp_bool_t _millis(unsigned long long *out) {
	struct timespec ts;

	if(clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
		return(FALSE);
	*out = (unsigned long long)ts.tv_sec * 1000ULL + (unsigned long)ts.tv_nsec / 1000000UL;
	return(TRUE);
}

int main(void) {
#ifdef MP_RNG_SOAK_NONCRITICAL
	const char *api = "noncritical";
#else
	const char *api = "strong";
#endif
	uint8_t buf[MP_RNG_SOAK_BLOCK];
	unsigned long long start, now, elapsed, active, readyAt = 0, draws = 0, bytes = 0, notReady = 0;
	unsigned long long hash = 0xcbf29ce484222325ULL;
	unsigned int i, j, anyNonzero = 0;
	mp_ret_t ret;
	double seconds, drawRate, mibRate;

	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);
	if(_millis(&start) == FALSE)
		return(host_fail("soak clock start"));
	mp_crypto_rng_start(&kernel);

	for(;;) {
		if(_millis(&now) == FALSE)
			return(host_fail("soak clock loop"));
		elapsed = now - start;
		if(elapsed >= MP_RNG_SOAK_MS)
			break;
		mp_test_clock((unsigned long)elapsed);
		(void)mp_task_tick(&kernel.tasks);
		for(i = 0; i < 64; i++) {
#ifdef MP_RNG_SOAK_NONCRITICAL
			ret = mp_crypto_rng_noncritical_bytes(buf, sizeof(buf));
#else
			ret = mp_crypto_rng_bytes(buf, sizeof(buf));
#endif
			if(ret == TRUE) {
				if(draws == 0)
					readyAt = elapsed;
				draws++;
				bytes += sizeof(buf);
				for(j = 0; j < sizeof(buf); j++) {
					anyNonzero |= buf[j] != 0;
					hash ^= buf[j];
					hash *= 0x100000001b3ULL;
				}
			}
			else if(_mp_crypto_rng_ready == YES)
				return(host_fail("soak draw failed after ready"));
			else
				notReady++;
		}
	}
	if(_millis(&now) == FALSE)
		return(host_fail("soak clock end"));
	elapsed = now - start;
	active = readyAt < elapsed ? elapsed - readyAt : 0;
	if(elapsed < MP_RNG_SOAK_MS || active == 0 || draws == 0 || bytes != draws * sizeof(buf) || anyNonzero == 0) {
		printf("soak debug: elapsed=%llu draws=%llu bytes=%llu ready=%d stir=%u notReady=%llu anyNonzero=%u\n",
			elapsed, draws, bytes, (int)_mp_crypto_rng_ready, (unsigned int)_mp_crypto_rng_stir, notReady, anyNonzero);
		return(host_fail("soak invalid results"));
	}
	if(_mp_crypto_rng_stir == 0 || printed != 0)
		return(host_fail("soak source warning"));

	mp_crypto_rng_stop();
	if(mp_crypto_rng_bytes(buf, sizeof(buf)) != FALSE)
		return(host_fail("soak draw after stop"));

	seconds = (double)active / 1000.0;
	drawRate = (double)draws / seconds;
	mibRate = (double)bytes / (1048576.0 * seconds);
	printf("RNG soak: %llu ms total, %llu ms active, %llu draws, %llu bytes, %u reseeds, %llu not-ready, %.2f draws/s, %.2f MiB/s, %lu HSM reads, %lu ADC reads, policy=%s, api=%s, cache=%u, fnv=%016llx\n",
		elapsed, active, draws, bytes, (unsigned int)_mp_crypto_rng_stir, notReady,
		drawRate, mibRate, hsmReads, adcReads, _MP_CRYPTO_RNG_STR(MP_CRYPTO_RNG_ADC_POLICY), api, (unsigned int)_mp_crypto_rng_cache_len, (unsigned long long)hash);
	return(0);
}
