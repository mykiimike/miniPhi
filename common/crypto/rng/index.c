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

#include <mp.h>
#include <crypto/ct.h>

#ifdef SUPPORT_COMMON_CRYPTO_RNG

#if defined(MP_CRYPTO_RNG_JITTER) && !defined(MP_ARCH_CYCLE_COUNTER)
	#error MP_CRYPTO_RNG_JITTER requires MP_ARCH_CYCLE_COUNTER and mp_clock_cycle()
#endif

/**
@defgroup mpCommonRng RNG

@ingroup mpCommon

@brief The running generator

One task, started with the kernel. It reseeds HMAC-DRBG after
MP_CRYPTO_RNG_RESEED draws, or on the first draw once the seed is
MP_CRYPTO_RNG_PERIOD milliseconds old; nobody drawing, it sleeps. A combiner
reads every available source on each attempt and keeps their health verdicts
separate. The HSM is read explicitly behind its health tests; the die sensors
supply the low bytes of temperature and reference samples. Healthy source
bytes are concatenated, with clock ticks and a stir counter, and at least one
healthy source is required. A degraded source produces one warning while the
remaining sources continue. ADC samples below MP_CRYPTO_RNG_LEVELS distinct
levels are refused. The hash is selected by MP_CRYPTO_RNG_HASH: AUTO picks
SHA-256 when usable, else the first usable registered hash; a named hash that
is absent or unusable refuses the seed with one warning.

mp_crypto_rng_bytes() draws from that generator. It stays FALSE until the
first seed. The combined sources are the entropy; this is the draw.
The generator state is shared by every task and core, so each draw and
reseed holds the generator's own lock, not mp_crypto_lock(): a draw does
not wait behind a long KEM or signature. An interrupt must not draw.

@{
*/

/* retry of a seed that found no noise */
#define _MP_CRYPTO_RNG_RETRY 100

#define _MP_CRYPTO_RNG_SOURCE_HSM 1u
#define _MP_CRYPTO_RNG_SOURCE_ADC 2u
#define _MP_CRYPTO_RNG_SOURCE_JITTER 4u
#ifdef MP_CRYPTO_RNG_JITTER
	#define _MP_CRYPTO_RNG_JITTER_SEED (MP_CRYPTO_RNG_JITTER_SAMPLES * 4)
#else
	#define _MP_CRYPTO_RNG_JITTER_SEED 0
#endif
#define _MP_CRYPTO_RNG_SEED_MAX (MP_CRYPTO_HASH_SIZE_MAX + MP_CRYPTO_RNG_SAMPLES + _MP_CRYPTO_RNG_JITTER_SEED + 8)

/* The generator alone: a draw does not wait behind a long KEM or
 * signature. Inside it only the hash, HSM and engine pools are taken. */
MP_CRYPTO_POOL(_mp_crypto_rng_pool, 1);

static mp_crypto_lock_t _mp_crypto_rng_lock(void) {
	unsigned int slot;

	return(mp_crypto_pool_take(&_mp_crypto_rng_pool, &slot));
}

static void _mp_crypto_rng_unlock(mp_crypto_lock_t key) {
	mp_crypto_pool_give(&_mp_crypto_rng_pool, 0, key);
}

static mp_task_t *_mp_crypto_rng_task;
static mp_crypto_hmac_drbg_t _mp_crypto_rng_drbg;
static mp_crypto_hmac_drbg_t _mp_crypto_rng_drbg_noncritical;
static mp_bool_t _mp_crypto_rng_ready;
static mp_bool_t _mp_crypto_rng_ready_noncritical;
static mp_bool_t _mp_crypto_rng_noncriticalWarned;
static uint32_t _mp_crypto_rng_stir;
static volatile unsigned long _mp_crypto_rng_draws_noncritical;
static unsigned long _mp_rng_seededAt_noncritical;
static uint8_t _mp_crypto_rng_cache[MP_CRYPTO_HASH_SIZE_MAX];
static unsigned int _mp_crypto_rng_cache_len, _mp_crypto_rng_cache_pos;
static const char _mp_crypto_rng_noncritical_personal[] = "miniPhi/RNG/noncritical-v1";
static unsigned int _mp_crypto_rng_warnedSources;
static unsigned int _mp_crypto_rng_warnedFlat;
static unsigned int _mp_crypto_rng_warnedRead;
static unsigned int _mp_crypto_rng_usedSources;
static unsigned int _mp_crypto_rng_failedSources;
static mp_bool_t _mp_crypto_rng_stopping;
static mp_bool_t _mp_crypto_rng_warnedFallback;
static mp_bool_t _mp_crypto_rng_badHash;
static volatile unsigned long _mp_crypto_rng_draws;
static unsigned long _mp_rng_seededAt;
#ifdef SUPPORT_COMMON_MEM
static mp_kernel_t *_mp_crypto_rng_kernel;
static mp_bool_t _mp_rng_memKeyed;
#endif

/* Called with the RNG pool held. A stop/start generation change invalidates
 * an in-flight callback even when the new generation cleared stopping. */
static mp_bool_t _mp_crypto_rng_current(mp_task_t *task) {
	return(_mp_crypto_rng_stopping == NO && task == _mp_crypto_rng_task && task->signal != MP_TASK_SIG_STOP && task->signal != MP_TASK_SIG_DEAD) ? YES : NO;
}

static unsigned long _mp_crypto_rng_ticks(unsigned long ms) {
	unsigned long hz = mp_clock_tick_hz();
	unsigned long ticks;

	if(hz == 0 || ms == 0)
		return(1);
	ticks = (ms / 1000) * hz + ((ms % 1000) * hz) / 1000;
	return(ticks ? ticks : 1);
}

#define _MP_CRYPTO_RNG_STR_(x) #x
#define _MP_CRYPTO_RNG_STR(x) _MP_CRYPTO_RNG_STR_(x)

static int _mp_crypto_rng_hash_ok(const mp_crypto_hash_algo_t *algo) {
	return(algo && algo->size <= algo->block && algo->block <= MP_CRYPTO_HASH_BLOCK_MAX && algo->size <= MP_CRYPTO_HASH_SIZE_MAX);
}

/* NULL when a named hash is absent or cannot back HMAC-DRBG. */
static const char *_mp_crypto_rng_pick(const char *want) {
	const mp_crypto_hash_algo_t *algo;
	int i;

	if(want && strcmp(want, "AUTO") != 0) {
		algo = mp_crypto_hash_find(want);
		return(_mp_crypto_rng_hash_ok(algo) ? want : NULL);
	}
	algo = mp_crypto_hash_find("SHA256");
	if(_mp_crypto_rng_hash_ok(algo))
		return("SHA256");
	for(i = 0; i < mp_crypto_hash_count(); i++) {
		algo = mp_crypto_hash_at(i);
		if(_mp_crypto_rng_hash_ok(algo))
			return(algo->name);
	}
	return(NULL);
}

static const char *_mp_crypto_rng_hash(void) {
	const char *want = _MP_CRYPTO_RNG_STR(MP_CRYPTO_RNG_HASH);
	const char *name = _mp_crypto_rng_pick(want);

	if(!name && strcmp(want, "AUTO") != 0 && __atomic_exchange_n(&_mp_crypto_rng_badHash, YES, __ATOMIC_RELAXED) == NO)
		mp_printk("RNG: hash %s is absent or unusable, no seed", want);
	return(name);
}

#ifdef MP_ADC_CHANNEL_TEMP

/* Low bytes of the die sensors, alternating the temperature and the
 * reference. Positive is a byte count, 0 means no usable sample, and -1
 * means that collected samples failed the level test and were wiped. */
static int _mp_crypto_rng_noise(uint8_t *out, unsigned int cap) {
	unsigned int n = 0;
	unsigned int i, levels = 0;
	uint8_t seen[32];

	memset(seen, 0, sizeof(seen));
	for(i = 0; i < MP_CRYPTO_RNG_SAMPLES && n < cap; i++) {
		int sample = mp_adc_convert(i & 1 ? MP_ADC_CHANNEL_VREF : MP_ADC_CHANNEL_TEMP);
		uint8_t b;

		if(sample < 0)
			continue;
		b = (uint8_t)sample;
		if(!(seen[b >> 3] & (uint8_t)(1u << (b & 7)))) {
			seen[b >> 3] |= (uint8_t)(1u << (b & 7));
			levels++;
		}
		out[n++] = b;
	}
	if(levels < MP_CRYPTO_RNG_LEVELS) {
		mp_crypto_wipe(out, n);
		return(n ? -1 : 0);
	}
	return((int)n);
}

#endif

#ifdef MP_CRYPTO_RNG_JITTER
/* Encode consecutive counter deltas as little-endian words. Positive is a
 * byte count, 0 means no sample, -1 is a health refusal and -2 is a counter
 * read failure. Distinct deltas and repeated runs are checked independently. */
static int _mp_crypto_rng_jitter(uint8_t *out, unsigned int cap) {
	unsigned int i, j, n = 0, levels = 0, run = 0, maxRun = 0;
	uint32_t previous, previousDelta = 0;

	if(mp_clock_cycle(&previous) != TRUE)
		return(-2);
	for(i = 0; i < MP_CRYPTO_RNG_JITTER_SAMPLES && n + 4 <= cap; i++) {
		uint32_t now, delta;

		if(mp_clock_cycle(&now) != TRUE) {
			mp_crypto_wipe(out, n);
			return(-2);
		}
		delta = now - previous;
		previous = now;
		for(j = 0; j < i; j++)
			if(mp_ct_load32(out + 4 * j) == delta)
				break;
		if(j == i)
			levels++;
		if(i && delta == previousDelta)
			run++;
		else
			run = 1;
		if(run > maxRun)
			maxRun = run;
		previousDelta = delta;
		out[n++] = (uint8_t)delta;
		out[n++] = (uint8_t)(delta >> 8);
		out[n++] = (uint8_t)(delta >> 16);
		out[n++] = (uint8_t)(delta >> 24);
	}
	if(levels < MP_CRYPTO_RNG_JITTER_LEVELS || maxRun > MP_CRYPTO_RNG_JITTER_RUN) {
		mp_crypto_wipe(out, n);
		return(n ? -1 : 0);
	}
	return((int)n);
}
#endif

/* Called with the RNG pool held, before a new state becomes visible. */
static void _mp_crypto_rng_warn(unsigned int used, unsigned int failed, mp_bool_t adcFlat, mp_bool_t jitterFlat, mp_bool_t jitterError, mp_bool_t ok) {
#ifndef MP_CRYPTO_RNG_JITTER
	(void)jitterFlat;
	(void)jitterError;
#endif
	if(adcFlat) {
		if((_mp_crypto_rng_warnedFlat & _MP_CRYPTO_RNG_SOURCE_ADC) == 0) {
			_mp_crypto_rng_warnedFlat |= _MP_CRYPTO_RNG_SOURCE_ADC;
			mp_printk("RNG: the die sensors carry too few levels, source refused");
		}
	}
	else if(used != 0 && (failed & _MP_CRYPTO_RNG_SOURCE_ADC)) {
		if((_mp_crypto_rng_warnedSources & _MP_CRYPTO_RNG_SOURCE_ADC) == 0) {
			_mp_crypto_rng_warnedSources |= _MP_CRYPTO_RNG_SOURCE_ADC;
			mp_printk("RNG: the ADC refused, continuing with remaining sources");
		}
	}
#ifdef MP_CRYPTO_RNG_JITTER
	if(jitterError) {
		if((_mp_crypto_rng_warnedRead & _MP_CRYPTO_RNG_SOURCE_JITTER) == 0) {
			_mp_crypto_rng_warnedRead |= _MP_CRYPTO_RNG_SOURCE_JITTER;
			mp_printk("RNG: cycle counter read failed, source refused");
		}
	}
	else if(jitterFlat) {
		if((_mp_crypto_rng_warnedFlat & _MP_CRYPTO_RNG_SOURCE_JITTER) == 0) {
			_mp_crypto_rng_warnedFlat |= _MP_CRYPTO_RNG_SOURCE_JITTER;
			mp_printk("RNG: cycle deltas carry too little variation, source refused");
		}
	}
	else if(used != 0 && (failed & _MP_CRYPTO_RNG_SOURCE_JITTER)) {
		if((_mp_crypto_rng_warnedSources & _MP_CRYPTO_RNG_SOURCE_JITTER) == 0) {
			_mp_crypto_rng_warnedSources |= _MP_CRYPTO_RNG_SOURCE_JITTER;
			mp_printk("RNG: jitter refused, continuing with remaining sources");
		}
	}
#endif
	if(ok == YES && (used & _MP_CRYPTO_RNG_SOURCE_HSM) == 0 && _mp_crypto_rng_warnedFallback == NO) {
		_mp_crypto_rng_warnedFallback = YES;
#ifdef SUPPORT_COMMON_CRYPTO_RNG_HSM
		mp_printk("RNG: the HSM refused, seeded from fallback noise; not fit for keys");
#else
		mp_printk("RNG: no hardware entropy source, seeded from fallback noise; not fit for keys");
#endif
	}
}

/* Sample outside the DRBG lock. Every publication and task action then happens
 * in one short locked section, so stop either precedes it or follows it. */
static mp_bool_t _mp_crypto_rng_reseed(mp_task_t *task) {
	uint8_t seed[_MP_CRYPTO_RNG_SEED_MAX];
	uint8_t nonce[4];
	uint8_t nonce_noncritical[5];
	const char *hash;
	const mp_crypto_hash_algo_t *algo;
	unsigned long ticks = 0;
	unsigned int n = 0, used = 0, failed = 0;
	mp_bool_t adcFlat = NO, jitterFlat = NO, jitterError = NO, ok, ok_noncritical;
	mp_crypto_lock_t key;

	key = _mp_crypto_rng_lock();
	if(_mp_crypto_rng_current(task) == NO) {
		task->signal = MP_TASK_SIG_DEAD;
		_mp_crypto_rng_unlock(key);
		return(NO);
	}
	hash = _mp_crypto_rng_hash();
	algo = mp_crypto_hash_find(hash);
	_mp_crypto_rng_unlock(key);
	if(_mp_crypto_rng_hash_ok(algo)) {
		ticks = mp_clock_ticks();
#ifdef SUPPORT_COMMON_CRYPTO_RNG_HSM
		if(mp_crypto_hsm_entropy(seed + n, algo->size) == TRUE) {
			n += algo->size;
			used |= _MP_CRYPTO_RNG_SOURCE_HSM;
		}
		else
			failed |= _MP_CRYPTO_RNG_SOURCE_HSM;
#endif

#if defined(MP_ADC_CHANNEL_TEMP) && defined(MP_CRYPTO_RNG_ADC_POLICY)
		if((used & _MP_CRYPTO_RNG_SOURCE_HSM) == 0 || strcmp(_MP_CRYPTO_RNG_STR(MP_CRYPTO_RNG_ADC_POLICY), "FALLBACK") != 0) {
			int m = _mp_crypto_rng_noise(seed + n, MP_CRYPTO_RNG_SAMPLES);

			if(m > 0) {
				n += (unsigned int)m;
				used |= _MP_CRYPTO_RNG_SOURCE_ADC;
			}
			else {
				failed |= _MP_CRYPTO_RNG_SOURCE_ADC;
				if(m < 0)
					adcFlat = YES;
			}
		}
#endif

#ifdef MP_CRYPTO_RNG_JITTER
		{
			int m = _mp_crypto_rng_jitter(seed + n, MP_CRYPTO_RNG_JITTER_SAMPLES * 4);

			if(m > 0) {
				n += (unsigned int)m;
				used |= _MP_CRYPTO_RNG_SOURCE_JITTER;
			}
			else {
				failed |= _MP_CRYPTO_RNG_SOURCE_JITTER;
				if(m == -1)
					jitterFlat = YES;
				else if(m == -2)
					jitterError = YES;
			}
		}
#endif
	}

	key = _mp_crypto_rng_lock();
	if(_mp_crypto_rng_current(task) == NO) {
		task->signal = MP_TASK_SIG_DEAD;
		mp_crypto_wipe(seed, sizeof(seed));
		_mp_crypto_rng_unlock(key);
		return(NO);
	}
	_mp_crypto_rng_usedSources = used;
	_mp_crypto_rng_failedSources = failed;
	if(used == 0 || !_mp_crypto_rng_hash_ok(algo))
		ok = NO;
	else {
		seed[n++] = (uint8_t)ticks;
		seed[n++] = (uint8_t)(ticks >> 8);
		seed[n++] = (uint8_t)(ticks >> 16);
		seed[n++] = (uint8_t)(ticks >> 24);
		seed[n++] = (uint8_t)_mp_crypto_rng_stir;
		seed[n++] = (uint8_t)(_mp_crypto_rng_stir >> 8);
		seed[n++] = (uint8_t)(_mp_crypto_rng_stir >> 16);
		seed[n++] = (uint8_t)(_mp_crypto_rng_stir >> 24);
		_mp_crypto_rng_stir++;
		nonce[0] = (uint8_t)ticks;
		nonce[1] = (uint8_t)(ticks >> 8);
		nonce[2] = (uint8_t)(ticks >> 16);
		nonce[3] = (uint8_t)(ticks >> 24);
		memcpy(nonce_noncritical, nonce, sizeof(nonce));
		nonce_noncritical[4] = 0x01u;
		if(_mp_crypto_rng_ready == YES)
			ok = mp_crypto_hmac_drbg_reseed(&_mp_crypto_rng_drbg, seed, n, NULL, 0) == TRUE ? YES : NO;
		else
			ok = mp_crypto_hmac_drbg_init(&_mp_crypto_rng_drbg, hash, seed, n, nonce, sizeof(nonce), NULL, 0) == TRUE ? YES : NO;
	}
	if(used == 0 || !_mp_crypto_rng_hash_ok(algo))
		ok_noncritical = NO;
	else if(_mp_crypto_rng_ready_noncritical == YES)
		ok_noncritical = mp_crypto_hmac_drbg_reseed(&_mp_crypto_rng_drbg_noncritical, seed, n, NULL, 0) == TRUE ? YES : NO;
	else
		ok_noncritical = mp_crypto_hmac_drbg_init(&_mp_crypto_rng_drbg_noncritical, hash, seed, n, nonce_noncritical, sizeof(nonce_noncritical), _mp_crypto_rng_noncritical_personal, sizeof(_mp_crypto_rng_noncritical_personal) - 1) == TRUE ? YES : NO;
	_mp_crypto_rng_warn(used, failed, adcFlat, jitterFlat, jitterError, (ok == YES || ok_noncritical == YES) ? YES : NO);
	if(ok == YES && _mp_crypto_rng_ready == NO)
		_mp_crypto_rng_ready = YES;
	if(ok_noncritical == YES) {
		_mp_crypto_rng_ready_noncritical = YES;
		_mp_crypto_rng_draws_noncritical = 0;
		_mp_rng_seededAt_noncritical = mp_clock_ticks();
		mp_crypto_wipe(_mp_crypto_rng_cache, sizeof(_mp_crypto_rng_cache));
		_mp_crypto_rng_cache_len = 0;
		_mp_crypto_rng_cache_pos = 0;
	}
	else if(used && _mp_crypto_rng_noncriticalWarned == NO) {
		_mp_crypto_rng_noncriticalWarned = YES;
		mp_printk("RNG: non-critical context init/reseed failed");
	}
	if(ok == YES) {
		_mp_crypto_rng_draws = 0;
		_mp_rng_seededAt = mp_clock_ticks();
#ifdef SUPPORT_COMMON_MEM
		if(_mp_rng_memKeyed == NO && mp_mem_rekey(_mp_crypto_rng_kernel) == TRUE)
			_mp_rng_memKeyed = YES;
#endif
		mp_task_signal(task, MP_TASK_SIG_SLEEP);
	}
	else
		mp_task_delay(task, _mp_crypto_rng_ticks(_MP_CRYPTO_RNG_RETRY));
	mp_crypto_wipe(seed, sizeof(seed));
	if(used) {
		mp_crypto_wipe(nonce, sizeof(nonce));
		mp_crypto_wipe(nonce_noncritical, sizeof(nonce_noncritical));
	}
	_mp_crypto_rng_unlock(key);
	return(ok);
}

static MP_TASK(_mp_crypto_rng_wake) {
	if(task->signal == MP_TASK_SIG_STOP) {
		task->signal = MP_TASK_SIG_DEAD;
		return;
	}
	(void)_mp_crypto_rng_reseed(task);
}

/**
 * @brief Start the generator task
 *
 * Called from the kernel after the task pool exists. Safe to call twice.
 *
 * @param[in] kernel Kernel
 */
void mp_crypto_rng_start(mp_kernel_t *kernel) {
	mp_crypto_lock_t key;
	mp_task_t *task;

	if(!kernel)
		return;
	for(;;) {
		key = _mp_crypto_rng_lock();
		if(_mp_crypto_rng_stopping == NO)
			break;
		_mp_crypto_rng_unlock(key);
		mp_task_pend();
	}
	if(_mp_crypto_rng_task) {
		_mp_crypto_rng_unlock(key);
		return;
	}
	_mp_crypto_rng_stopping = NO;
	_mp_crypto_rng_ready = NO;
	_mp_crypto_rng_ready_noncritical = NO;
	_mp_crypto_rng_noncriticalWarned = NO;
	_mp_crypto_rng_draws_noncritical = 0;
	_mp_rng_seededAt_noncritical = 0;
	_mp_crypto_rng_cache_len = 0;
	_mp_crypto_rng_cache_pos = 0;
	mp_crypto_wipe(_mp_crypto_rng_cache, sizeof(_mp_crypto_rng_cache));
	memset(&_mp_crypto_rng_drbg_noncritical, 0, sizeof(_mp_crypto_rng_drbg_noncritical));
	_mp_crypto_rng_stir = 0;
	_mp_crypto_rng_warnedSources = 0;
	_mp_crypto_rng_warnedFlat = 0;
	_mp_crypto_rng_warnedRead = 0;
	_mp_crypto_rng_usedSources = 0;
	_mp_crypto_rng_failedSources = 0;
	_mp_crypto_rng_warnedFallback = NO;
	__atomic_store_n(&_mp_crypto_rng_badHash, NO, __ATOMIC_RELAXED);
	_mp_crypto_rng_draws = 0;
#ifdef SUPPORT_COMMON_MEM
	_mp_crypto_rng_kernel = kernel;
	_mp_rng_memKeyed = NO;
#endif
	memset(&_mp_crypto_rng_drbg, 0, sizeof(_mp_crypto_rng_drbg));
	task = mp_task_create(&kernel->tasks, "RNG", _mp_crypto_rng_wake, NULL, _mp_crypto_rng_ticks(_MP_CRYPTO_RNG_RETRY));
	_mp_crypto_rng_task = task;
	_mp_crypto_rng_unlock(key);
	if(!task)
		mp_printk("RNG: no task slot");
}

/**
 * @brief Stop the generator
 *
 * Invalidates the current generation and wipes the DRBG under the RNG lock.
 * An in-flight sampling callback aborts before publication. The task dies on
 * the next tick of the pool. Must not be called by the RNG callback itself
 * or from an entropy source hook.
 */
void mp_crypto_rng_stop(void) {
	mp_crypto_lock_t key;
	mp_task_t *task;

	for(;;) {
		key = _mp_crypto_rng_lock();
		if(_mp_crypto_rng_stopping == NO)
			break;
		_mp_crypto_rng_unlock(key);
		mp_task_pend();
	}
	_mp_crypto_rng_stopping = YES;
	_mp_crypto_rng_ready = NO;
	_mp_crypto_rng_ready_noncritical = NO;
	_mp_crypto_rng_cache_len = 0;
	_mp_crypto_rng_cache_pos = 0;
	mp_crypto_wipe(_mp_crypto_rng_cache, sizeof(_mp_crypto_rng_cache));
	task = _mp_crypto_rng_task;
	_mp_crypto_rng_task = NULL;
	if(task)
		mp_task_destroy(task);
	_mp_crypto_rng_unlock(key);

	key = _mp_crypto_rng_lock();
	mp_crypto_hmac_drbg_free(&_mp_crypto_rng_drbg);
	mp_crypto_hmac_drbg_free(&_mp_crypto_rng_drbg_noncritical);
	mp_crypto_wipe(_mp_crypto_rng_cache, sizeof(_mp_crypto_rng_cache));
	_mp_crypto_rng_cache_len = 0;
	_mp_crypto_rng_cache_pos = 0;
	_mp_crypto_rng_ready = NO;
	_mp_crypto_rng_ready_noncritical = NO;
	_mp_crypto_rng_stopping = NO;
	_mp_crypto_rng_unlock(key);
}

/**
 * @brief Draw random bytes
 *
 * Wakes the task for a reseed after MP_CRYPTO_RNG_RESEED draws, or when the
 * seed is older than MP_CRYPTO_RNG_PERIOD ms.
 *
 * @param[out] out Buffer
 * @param[in] size 1 to MP_CRYPTO_HMAC_DRBG_MAX
 * @return FALSE until the task has seeded, or when size is empty
 */
mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size) {
	mp_crypto_lock_t key;
	mp_ret_t ret;
	mp_bool_t due;

	if(!out || !size || size > MP_CRYPTO_HMAC_DRBG_MAX)
		return(FALSE);
	key = _mp_crypto_rng_lock();
	if(_mp_crypto_rng_stopping == YES || _mp_crypto_rng_ready != YES) {
		_mp_crypto_rng_unlock(key);
		return(FALSE);
	}
	due = (++_mp_crypto_rng_draws >= MP_CRYPTO_RNG_RESEED || mp_clock_ticks() - _mp_rng_seededAt >= _mp_crypto_rng_ticks(MP_CRYPTO_RNG_PERIOD)) ? YES : NO;
	ret = mp_crypto_hmac_drbg_generate(&_mp_crypto_rng_drbg, out, size, NULL, 0);
	if(due == YES && _mp_crypto_rng_task)
		mp_task_wake(_mp_crypto_rng_task);
	_mp_crypto_rng_unlock(key);
	return(ret);
}

/* Non-critical draw with a FIFO cache containing only unconsumed tail bytes.
 * Consumed bytes are wiped as they are copied out. Generate is called only
 * when the request cannot be satisfied from the cache. */
static mp_ret_t _mp_crypto_rng_noncritical_draw(void *out, unsigned int size) {
	uint8_t *bytes = out;
	uint8_t tail[MP_CRYPTO_HASH_SIZE_MAX];
	unsigned int tail_len = 0;
	mp_crypto_lock_t key;
	mp_ret_t ret;
	mp_bool_t due;

	if(!out || !size || size > MP_CRYPTO_HMAC_DRBG_MAX)
		return(FALSE);
	key = _mp_crypto_rng_lock();
	if(_mp_crypto_rng_stopping == YES || _mp_crypto_rng_ready_noncritical != YES) {
		_mp_crypto_rng_unlock(key);
		return(FALSE);
	}
	while(size && _mp_crypto_rng_cache_pos < _mp_crypto_rng_cache_len) {
		*bytes++ = _mp_crypto_rng_cache[_mp_crypto_rng_cache_pos];
		mp_crypto_wipe(&_mp_crypto_rng_cache[_mp_crypto_rng_cache_pos], 1);
		_mp_crypto_rng_cache_pos++;
		size--;
	}
	if(_mp_crypto_rng_cache_len && _mp_crypto_rng_cache_pos == _mp_crypto_rng_cache_len) {
		_mp_crypto_rng_cache_len = 0;
		_mp_crypto_rng_cache_pos = 0;
		mp_crypto_wipe(_mp_crypto_rng_cache, sizeof(_mp_crypto_rng_cache));
	}
	if(size == 0) {
		/* A cache-only call does not increment the Generate counter, but the
		 * age-based reseed policy still applies. */
		due = (mp_clock_ticks() - _mp_rng_seededAt_noncritical >= _mp_crypto_rng_ticks(MP_CRYPTO_RNG_PERIOD)) ? YES : NO;
		if(due == YES && _mp_crypto_rng_task)
			mp_task_wake(_mp_crypto_rng_task);
		_mp_crypto_rng_unlock(key);
		return(TRUE);
	}

	due = (++_mp_crypto_rng_draws_noncritical >= MP_CRYPTO_RNG_RESEED || mp_clock_ticks() - _mp_rng_seededAt_noncritical >= _mp_crypto_rng_ticks(MP_CRYPTO_RNG_PERIOD)) ? YES : NO;
	ret = mp_crypto_hmac_drbg_generate_ex(&_mp_crypto_rng_drbg_noncritical, bytes, size, NULL, 0, tail, &tail_len);
	if(ret == TRUE && tail_len) {
		memcpy(_mp_crypto_rng_cache, tail, tail_len);
		_mp_crypto_rng_cache_len = tail_len;
		_mp_crypto_rng_cache_pos = 0;
	}
	mp_crypto_wipe(tail, sizeof(tail));
	if(due == YES && _mp_crypto_rng_task)
		mp_task_wake(_mp_crypto_rng_task);
	_mp_crypto_rng_unlock(key);
	return(ret);
}

mp_ret_t mp_crypto_rng_bytes_ex(void *out, unsigned int size, uint32_t flags) {
	if(flags == 0)
		return(mp_crypto_rng_bytes(out, size));
	if(flags != MP_CRYPTO_RNG_FLAG_NONCRITICAL)
		return(FALSE);
	return(_mp_crypto_rng_noncritical_draw(out, size));
}

mp_ret_t mp_crypto_rng_noncritical_bytes(void *out, unsigned int size) {
	return(mp_crypto_rng_bytes_ex(out, size, MP_CRYPTO_RNG_FLAG_NONCRITICAL));
}

/**
 * @brief Name of the generator
 */
const char *mp_crypto_rng_generator(void) {
	return("HMAC-DRBG");
}

/**
 * @brief Label of the hash under the generator
 *
 * @return "SHA-256", or NULL when the build carries no hash
 */
const char *mp_crypto_rng_hash(void) {
	const mp_crypto_hash_algo_t *algo = mp_crypto_hash_find(_mp_crypto_rng_hash());

	return(algo ? algo->label : NULL);
}

/**@}*/

#endif
