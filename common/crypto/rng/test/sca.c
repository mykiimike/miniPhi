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

/* Host test of the firmware mask source under MP_CRYPTO_SCA: masks come
 * from mp_crypto_rng_bytes(), and HMAC-DRBG must not mask itself with its
 * own output. Before the seed a masked HMAC fails; the seed lands; then
 * masked HMAC gives the RFC 4231 tag and the draws differ. Not linked into
 * the firmware. */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#ifndef MP_CRYPTO_SCA
#define MP_CRYPTO_SCA 1
#endif
#define MP_TEST_MASK_FROM_RNG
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

static uint32_t noise = 0x2545F491u;

void test_printk(const char *fmt, ...) {
	(void)fmt;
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

	for(i = 0; i < size; i++)
		b[i] = _next();
	return(YES);
}

int mp_adc_convert(int channel) {
	(void)channel;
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

#include "../../../task/task.c"
#include "../../../task/sched/preempt.c"
#include "../../lock/lock.c"
#include "../../ct/ct.c"
#include "../../hash/sha256/sha256.c"
#include "../../hash/index.c"
#include "../../mac/hmac/hmac.c"
#include "../hsm/hsm.c"
#include "../hmac_drbg/hmac_drbg.c"
#include "../index.c"

static mp_kernel_t kernel;

/* RFC 4231 test case 2 */
static const uint8_t _tag[32] = {
	0x5b, 0xdc, 0xc1, 0x46, 0xbf, 0x60, 0x75, 0x4e, 0x6a, 0x04, 0x24, 0x26, 0x08, 0x95, 0x75, 0xc7,
	0x5a, 0x00, 0x3f, 0x08, 0x9d, 0x27, 0x39, 0x83, 0x9d, 0xec, 0x58, 0xb9, 0x64, 0xec, 0x38, 0x43,
};

static unsigned int _mac(uint8_t tag[32]) {
	static const char msg[] = "what do ya want for nothing?";

	return(mp_crypto_hmac("SHA256", "Jefe", 4, msg, sizeof(msg) - 1, tag));
}

int main(void) {
	uint8_t a[32], b[32], tag[32];
	mp_crypto_mask_rng_t rng;

	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);

	memset(tag, 0xAA, sizeof(tag));
	if(mp_crypto_mask_start(&rng) != FALSE)
		return(host_fail("mask before seed"));
	if(_mac(tag) != 0 || tag[0] != 0xAA)
		return(host_fail("masked hmac before seed"));

	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES)
		return(host_fail("rng seed"));
	if(mp_crypto_rng_bytes(a, sizeof(a)) != TRUE || mp_crypto_rng_bytes(b, sizeof(b)) != TRUE)
		return(host_fail("rng draw"));
	if(memcmp(a, b, sizeof(a)) == 0)
		return(host_fail("rng repeats"));
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(host_fail("mask after seed"));
	mp_crypto_mask_stop(&rng);
	if(_mac(tag) != 32 || memcmp(tag, _tag, sizeof(tag)) != 0)
		return(host_fail("masked hmac after seed"));
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(mp_crypto_rng_bytes(a, sizeof(a)) != TRUE)
		return(host_fail("rng after reseed"));
	mp_crypto_rng_stop();
	return(0);
}
