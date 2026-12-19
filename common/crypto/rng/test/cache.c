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

/* Host test of generate_ex and the non-critical tail cache: standard generate
 * is unchanged, a 40-byte request caches 24 tail bytes, later calls drain them
 * FIFO without another Generate, consumed bytes are wiped, strong and
 * non-critical domains differ, and reseed/stop wipe the cache. Not linked into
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
#define mp_crypto_hmac_drbg_init mp_crypto_hmac_drbg_init_real
#define mp_crypto_hmac_drbg_reseed mp_crypto_hmac_drbg_reseed_real
#include "../hmac_drbg/hmac_drbg.c"
#undef mp_crypto_hmac_drbg_init
#undef mp_crypto_hmac_drbg_reseed
#include "../index.c"

static unsigned int init_calls, reseed_calls;
static unsigned int init_nonce_lens[2], init_personal_lens[2], reseed_addlens[2];
static uint8_t init_nonces[2][5];
static const void *init_personal[2], *reseed_additional[2];

mp_ret_t mp_crypto_hmac_drbg_init(mp_crypto_hmac_drbg_t *ctx, const char *hash, const void *entropy, unsigned int entropylen, const void *nonce, unsigned int noncelen, const void *personal, unsigned int personlen) {
	unsigned int slot = init_calls < 2 ? init_calls : 1;

	if(init_calls < 2) {
		init_nonce_lens[slot] = noncelen;
		init_personal_lens[slot] = personlen;
		init_personal[slot] = personal;
		if(nonce && noncelen <= sizeof(init_nonces[slot]))
			memcpy(init_nonces[slot], nonce, noncelen);
	}
	init_calls++;
	return(mp_crypto_hmac_drbg_init_real(ctx, hash, entropy, entropylen, nonce, noncelen, personal, personlen));
}

mp_ret_t mp_crypto_hmac_drbg_reseed(mp_crypto_hmac_drbg_t *ctx, const void *entropy, unsigned int entropylen, const void *additional, unsigned int addlen) {
	unsigned int slot = reseed_calls < 2 ? reseed_calls : 1;

	if(reseed_calls < 2) {
		reseed_addlens[slot] = addlen;
		reseed_additional[slot] = additional;
	}
	reseed_calls++;
	return(mp_crypto_hmac_drbg_reseed_real(ctx, entropy, entropylen, additional, addlen));
}

static mp_kernel_t kernel;

static int _zero(const uint8_t *buf, unsigned int size) {
	unsigned int i;

	for(i = 0; i < size; i++)
		if(buf[i] != 0)
			return(0);
	return(1);
}

static void _fill(uint8_t *buf, unsigned int size, uint8_t seed) {
	unsigned int i;

	for(i = 0; i < size; i++)
		buf[i] = (uint8_t)(seed + i * 17u);
}

static int _tail_api(void) {
	mp_crypto_hmac_drbg_t a, b, c;
	uint8_t entropy[32], nonce[16];
	uint8_t out_a[40], out_b[40], out_c[64];
	uint8_t tail_b[MP_CRYPTO_HASH_SIZE_MAX], tail_c[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int len_b = 99, len_c = 99;

	_fill(entropy, sizeof(entropy), 1);
	_fill(nonce, sizeof(nonce), 2);
	if(mp_crypto_hmac_drbg_init(&a, "SHA256", entropy, sizeof(entropy), nonce, sizeof(nonce), "cache-test", 10) != TRUE ||
		mp_crypto_hmac_drbg_init(&b, "SHA256", entropy, sizeof(entropy), nonce, sizeof(nonce), "cache-test", 10) != TRUE ||
		mp_crypto_hmac_drbg_init(&c, "SHA256", entropy, sizeof(entropy), nonce, sizeof(nonce), "cache-test", 10) != TRUE)
		return(host_fail("cache init"));
	if(mp_crypto_hmac_drbg_generate(&a, out_a, sizeof(out_a), NULL, 0) != TRUE ||
		mp_crypto_hmac_drbg_generate_ex(&b, out_b, sizeof(out_b), NULL, 0, tail_b, &len_b) != TRUE ||
		mp_crypto_hmac_drbg_generate_ex(&c, out_c, sizeof(out_c), NULL, 0, tail_c, &len_c) != TRUE)
		return(host_fail("cache generate"));
	if(memcmp(out_a, out_b, sizeof(out_a)) != 0 || memcmp(out_a, out_c, sizeof(out_a)) != 0)
		return(host_fail("cache standard output changed"));
	if(len_b != 24 || len_c != 0 || memcmp(tail_b, out_c + 40, 24) != 0)
		return(host_fail("cache wrong tail"));
	mp_crypto_hmac_drbg_free(&a);
	mp_crypto_hmac_drbg_free(&b);
	mp_crypto_hmac_drbg_free(&c);

	if(mp_crypto_hmac_drbg_init(&a, "SHA256", entropy, sizeof(entropy), nonce, sizeof(nonce), NULL, 0) != TRUE)
		return(host_fail("cache reinit"));
	if(mp_crypto_hmac_drbg_generate_ex(&a, out_a, 32, NULL, 0, tail_b, NULL) != FALSE ||
		mp_crypto_hmac_drbg_generate_ex(&a, out_a, 32, NULL, 0, NULL, &len_b) != FALSE)
		return(host_fail("cache invalid tail arguments"));
	mp_crypto_hmac_drbg_free(&a);
	return(0);
}

int main(void) {
	uint8_t first[40], second[8], rest[32], strong[40];
	uint8_t expected[24], cached[16];

	if(_tail_api() != 0)
		return(1);
	init_calls = 0;
	reseed_calls = 0;
	memset(&kernel, 0, sizeof(kernel));
	mp_task_init(&kernel, &kernel.tasks);
	mp_crypto_rng_start(&kernel);
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(_mp_crypto_rng_ready != YES || _mp_crypto_rng_ready_noncritical != YES || printed != 0)
		return(host_fail("cache contexts seed"));
	if(init_calls != 2 || init_nonce_lens[0] != 4 || init_nonce_lens[1] != 5 || init_nonces[1][4] != 0x01u || memcmp(init_nonces[0], init_nonces[1], 4) != 0)
		return(host_fail("cache nonce sizes"));
	if(init_personal_lens[0] != 0 || init_personal_lens[1] != sizeof("miniPhi/RNG/noncritical-v1") - 1 || !init_personal[1] || strcmp(init_personal[1], "miniPhi/RNG/noncritical-v1") != 0)
		return(host_fail("cache init personalization"));
	{
		unsigned long strong_draws = _mp_crypto_rng_draws;

		strong[0] = 0xAA;
		if(mp_crypto_rng_bytes(strong, MP_CRYPTO_HMAC_DRBG_MAX + 1) != FALSE || _mp_crypto_rng_draws != strong_draws || strong[0] != 0xAA || _mp_crypto_rng_pool_slots[0].depth != 0 || _mp_crypto_rng_pool_slots[0].owner != NULL)
			return(host_fail("cache strong size guard"));
		if(mp_crypto_rng_noncritical_bytes(strong, MP_CRYPTO_HMAC_DRBG_MAX + 1) != FALSE || _mp_crypto_rng_draws_noncritical != 0 || strong[0] != 0xAA)
			return(host_fail("cache noncritical size guard"));
	}

	if(mp_crypto_rng_noncritical_bytes(first, sizeof(first)) != TRUE)
		return(host_fail("cache first draw"));
	if(_mp_crypto_rng_cache_len != 24 || _mp_crypto_rng_cache_pos != 0 || _mp_crypto_rng_draws_noncritical != 1)
		return(host_fail("cache first tail"));
	memcpy(expected, _mp_crypto_rng_cache, sizeof(expected));

	if(mp_crypto_rng_noncritical_bytes(second, sizeof(second)) != TRUE)
		return(host_fail("cache drain draw"));
	if(memcmp(second, expected, sizeof(second)) != 0 || _mp_crypto_rng_cache_len != 24 || _mp_crypto_rng_cache_pos != 8 || _mp_crypto_rng_draws_noncritical != 1)
		return(host_fail("cache drain semantics"));
	if(!_zero(_mp_crypto_rng_cache, 8) || memcmp(_mp_crypto_rng_cache + 8, expected + 8, 16) != 0)
		return(host_fail("cache consumed bytes not wiped"));

	if(mp_crypto_rng_noncritical_bytes(rest, sizeof(rest)) != TRUE)
		return(host_fail("cache refill draw"));
	if(memcmp(rest, expected + 8, 16) != 0)
		return(host_fail("cache refill continuity"));
	if(_mp_crypto_rng_cache_len != 16 || _mp_crypto_rng_cache_pos != 0 || _mp_crypto_rng_draws_noncritical != 2)
		return(host_fail("cache refill tail"));
	memcpy(cached, _mp_crypto_rng_cache, sizeof(cached));

	if(mp_crypto_rng_bytes_ex(strong, sizeof(strong), 0) != TRUE)
		return(host_fail("cache strong draw"));
	if(memcmp(strong, first, sizeof(strong)) == 0)
		return(host_fail("cache domains not separated"));
	if(_mp_crypto_rng_cache_len != 16 || _mp_crypto_rng_cache_pos != 0 || memcmp(_mp_crypto_rng_cache, cached, 16) != 0 || _mp_crypto_rng_draws_noncritical != 2)
		return(host_fail("cache strong path touched cache"));
	if(mp_crypto_rng_bytes_ex(strong, 32, 0x80) != FALSE)
		return(host_fail("cache unknown flags"));

	reseed_calls = 0;
	_mp_crypto_rng_wake(_mp_crypto_rng_task);
	if(reseed_calls != 2 || reseed_addlens[0] != 0 || reseed_addlens[1] != 0 || reseed_additional[0] != NULL || reseed_additional[1] != NULL)
		return(host_fail("cache reseed additional input"));
	if(_mp_crypto_rng_cache_len != 0 || _mp_crypto_rng_cache_pos != 0 || !_zero(_mp_crypto_rng_cache, sizeof(_mp_crypto_rng_cache)))
		return(host_fail("cache reseed wipe"));
	if(_mp_crypto_rng_ready != YES || _mp_crypto_rng_ready_noncritical != YES || printed != 0)
		return(host_fail("cache reseed state"));
	if(mp_crypto_rng_noncritical_bytes(second, sizeof(second)) != TRUE)
		return(host_fail("cache draw after reseed"));

	mp_crypto_rng_stop();
	if(_mp_crypto_rng_ready != NO || _mp_crypto_rng_ready_noncritical != NO || _mp_crypto_rng_drbg_noncritical.algo != NULL)
		return(host_fail("cache stop state"));
	if(_mp_crypto_rng_cache_len != 0 || _mp_crypto_rng_cache_pos != 0 || !_zero(_mp_crypto_rng_cache, sizeof(_mp_crypto_rng_cache)))
		return(host_fail("cache stop wipe"));
	if(mp_crypto_rng_noncritical_bytes(second, sizeof(second)) != FALSE || mp_crypto_rng_bytes(strong, sizeof(strong)) != FALSE)
		return(host_fail("cache draw after stop"));
	return(0);
}
