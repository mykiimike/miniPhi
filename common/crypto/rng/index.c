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

#ifdef SUPPORT_COMMON_CRYPTO_RNG

/**
@defgroup mpCommonRng RNG

@ingroup mpCommon

@brief The running generator

One task, started with the kernel. It reseeds HMAC-DRBG after
MP_CRYPTO_RNG_RESEED draws, or on the first draw once the seed is
MP_CRYPTO_RNG_PERIOD milliseconds old; nobody drawing, it sleeps. With an HSM
in the build the reseed passes a NULL entropy pointer and the DRBG
reads the block behind its health tests. Without one, or when the HSM
refuses, the task samples the low byte of the die temperature and of the
internal reference and passes those bytes. That is not a validated
entropy source: the first such seed prints a warning, and a channel that
returns one value for every sample is refused.
SHA-256 is the hash when the build carries it.

mp_crypto_rng_bytes() draws from that generator. It stays FALSE until the
first seed. The HSM, or the die sensors, is the entropy; this is the draw.
The generator state is shared by every task and core, so each draw and
reseed holds mp_crypto_lock(). An interrupt must not draw.

@{
*/

/* retry of a seed that found no noise */
#define _MP_CRYPTO_RNG_RETRY 100

static mp_task_t *_mp_crypto_rng_task;
static mp_crypto_hmac_drbg_t _mp_crypto_rng_drbg;
static mp_bool_t _mp_crypto_rng_ready;
static uint32_t _mp_crypto_rng_stir;
static mp_bool_t _mp_crypto_rng_warned;
static volatile unsigned long _mp_crypto_rng_draws;
static unsigned long _mp_rng_seededAt;
#ifdef SUPPORT_COMMON_MEM
static mp_kernel_t *_mp_crypto_rng_kernel;
static mp_bool_t _mp_rng_memKeyed;
#endif

static unsigned long _mp_crypto_rng_ticks(unsigned long ms) {
	unsigned long hz = mp_clock_tick_hz();
	unsigned long ticks;

	if(hz == 0 || ms == 0)
		return(1);
	ticks = (ms / 1000) * hz + ((ms % 1000) * hz) / 1000;
	return(ticks ? ticks : 1);
}

static const char *_mp_crypto_rng_hash(void) {
	const mp_crypto_hash_algo_t *algo;

	if(mp_crypto_hash_find("SHA256"))
		return("SHA256");
	algo = mp_crypto_hash_at(0);
	return(algo ? algo->name : NULL);
}

#ifdef SUPPORT_COMMON_CRYPTO_RNG_HSM

/* the HSM behind its health tests; NO when it refuses or is latched off */
static mp_bool_t _mp_crypto_rng_reseed_hsm(void) {
	mp_crypto_lock_t key;
	const char *hash;
	mp_bool_t ok;

	key = mp_crypto_lock();
	if(_mp_crypto_rng_ready == YES)
		ok = mp_crypto_hmac_drbg_reseed(&_mp_crypto_rng_drbg, NULL, 0, NULL, 0) == TRUE ? YES : NO;
	else {
		hash = _mp_crypto_rng_hash();
		if(hash && mp_crypto_hmac_drbg_init(&_mp_crypto_rng_drbg, hash, NULL, 0, NULL, 0, NULL, 0) == TRUE)
			_mp_crypto_rng_ready = YES;
		ok = _mp_crypto_rng_ready;
	}
	mp_crypto_unlock(key);
	return(ok);
}

#endif

#define _MP_CRYPTO_RNG_SAMPLES 40

/* low bytes of the die sensors; 0 when the converter is down, busy or stuck */
static unsigned int _mp_crypto_rng_noise(uint8_t *out, unsigned int cap) {
	unsigned int n = 0;

#ifdef MP_ADC_CHANNEL_TEMP
	unsigned int i, moved[2] = { 0, 0 };
	int sample, first[2] = { -1, -1 };

	for(i = 0; i < _MP_CRYPTO_RNG_SAMPLES && n < cap; i++) {
		unsigned int ch = i & 1;

		sample = mp_adc_convert(ch ? MP_ADC_CHANNEL_VREF : MP_ADC_CHANNEL_TEMP);
		if(sample < 0)
			continue;
		if(first[ch] < 0)
			first[ch] = sample;
		moved[ch] |= (unsigned int)(sample != first[ch]);
		out[n++] = (uint8_t)sample;
	}
	if(!moved[0] && !moved[1]) {
		mp_crypto_wipe(out, n);
		n = 0;
	}
#else
	(void)out;
	(void)cap;
#endif
	return(n);
}

static mp_bool_t _mp_crypto_rng_reseed_adc(void) {
	uint8_t noise[_MP_CRYPTO_RNG_SAMPLES + 8];
	uint8_t nonce[4];
	unsigned long ticks = mp_clock_ticks();
	unsigned int n;
	const char *hash;
	mp_crypto_lock_t key;
	mp_bool_t ok;

	n = _mp_crypto_rng_noise(noise, _MP_CRYPTO_RNG_SAMPLES);
	if(n == 0)
		return(NO);

	noise[n++] = (uint8_t)ticks;
	noise[n++] = (uint8_t)(ticks >> 8);
	noise[n++] = (uint8_t)(ticks >> 16);
	noise[n++] = (uint8_t)(ticks >> 24);
	noise[n++] = (uint8_t)_mp_crypto_rng_stir;
	noise[n++] = (uint8_t)(_mp_crypto_rng_stir >> 8);
	noise[n++] = (uint8_t)(_mp_crypto_rng_stir >> 16);
	noise[n++] = (uint8_t)(_mp_crypto_rng_stir >> 24);
	_mp_crypto_rng_stir++;

	key = mp_crypto_lock();
	if(_mp_crypto_rng_ready == YES)
		ok = mp_crypto_hmac_drbg_reseed(&_mp_crypto_rng_drbg, noise, n, NULL, 0) == TRUE ? YES : NO;
	else {
		hash = _mp_crypto_rng_hash();
		nonce[0] = (uint8_t)ticks;
		nonce[1] = (uint8_t)(ticks >> 8);
		nonce[2] = (uint8_t)(ticks >> 16);
		nonce[3] = (uint8_t)(ticks >> 24);
		if(hash && mp_crypto_hmac_drbg_init(&_mp_crypto_rng_drbg, hash, noise, n, nonce, 4, NULL, 0) == TRUE)
			_mp_crypto_rng_ready = YES;
		ok = _mp_crypto_rng_ready;
	}
	if(ok == YES && _mp_crypto_rng_warned == NO) {
		_mp_crypto_rng_warned = YES;
#ifdef SUPPORT_COMMON_CRYPTO_RNG_HSM
		mp_printk("RNG: the HSM refused, seeded from ADC noise; not fit for keys");
#else
		mp_printk("RNG: no hardware entropy source, seeded from ADC noise; not fit for keys");
#endif
	}
	mp_crypto_unlock(key);
	mp_crypto_wipe(noise, sizeof(noise));
	mp_crypto_wipe(nonce, sizeof(nonce));
	return(ok);
}

/* the HSM first; the die sensors, with a warning, when it refuses */
static mp_bool_t _mp_crypto_rng_reseed(void) {
#ifdef SUPPORT_COMMON_CRYPTO_RNG_HSM
	if(_mp_crypto_rng_reseed_hsm() == YES)
		return(YES);
#endif
	return(_mp_crypto_rng_reseed_adc());
}

static MP_TASK(_mp_crypto_rng_wake) {
	mp_crypto_lock_t key;

	if(task->signal == MP_TASK_SIG_STOP) {
		task->signal = MP_TASK_SIG_DEAD;
		return;
	}
	if(_mp_crypto_rng_reseed() == NO) {
		mp_task_delay(task, _mp_crypto_rng_ticks(_MP_CRYPTO_RNG_RETRY));
		return;
	}
	key = mp_crypto_lock();
	_mp_crypto_rng_draws = 0;
	_mp_rng_seededAt = mp_clock_ticks();
	mp_crypto_unlock(key);
#ifdef SUPPORT_COMMON_MEM
	/* the memory canaries leave their boot key as soon as there is a secret */
	if(_mp_rng_memKeyed == NO && mp_mem_rekey(_mp_crypto_rng_kernel) == TRUE)
		_mp_rng_memKeyed = YES;
#endif
	mp_task_signal(task, MP_TASK_SIG_SLEEP);
}

/**
 * @brief Start the generator task
 *
 * Called from the kernel after the task pool exists. Safe to call twice.
 *
 * @param[in] kernel Kernel
 */
void mp_crypto_rng_start(mp_kernel_t *kernel) {
	if(_mp_crypto_rng_task || !kernel)
		return;
	_mp_crypto_rng_ready = NO;
	_mp_crypto_rng_stir = 0;
	_mp_crypto_rng_warned = NO;
	_mp_crypto_rng_draws = 0;
#ifdef SUPPORT_COMMON_MEM
	_mp_crypto_rng_kernel = kernel;
	_mp_rng_memKeyed = NO;
#endif
	memset(&_mp_crypto_rng_drbg, 0, sizeof(_mp_crypto_rng_drbg));
	_mp_crypto_rng_task = mp_task_create(&kernel->tasks, "RNG", _mp_crypto_rng_wake, NULL, _mp_crypto_rng_ticks(_MP_CRYPTO_RNG_RETRY));
	if(!_mp_crypto_rng_task)
		mp_printk("RNG: no task slot");
}

/**
 * @brief Stop the generator
 *
 * Wipes the DRBG. The task dies on the next tick of the pool.
 */
void mp_crypto_rng_stop(void) {
	mp_crypto_lock_t key;

	if(_mp_crypto_rng_task) {
		mp_task_destroy(_mp_crypto_rng_task);
		_mp_crypto_rng_task = NULL;
	}
	key = mp_crypto_lock();
	mp_crypto_hmac_drbg_free(&_mp_crypto_rng_drbg);
	_mp_crypto_rng_ready = NO;
	mp_crypto_unlock(key);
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

	if(!out || !size)
		return(FALSE);
	key = mp_crypto_lock();
	if(_mp_crypto_rng_ready != YES) {
		mp_crypto_unlock(key);
		return(FALSE);
	}
	due = (++_mp_crypto_rng_draws >= MP_CRYPTO_RNG_RESEED || mp_clock_ticks() - _mp_rng_seededAt >= _mp_crypto_rng_ticks(MP_CRYPTO_RNG_PERIOD)) ? YES : NO;
	ret = mp_crypto_hmac_drbg_generate(&_mp_crypto_rng_drbg, out, size, NULL, 0);
	mp_crypto_unlock(key);
	if(due == YES && _mp_crypto_rng_task)
		mp_task_wake(_mp_crypto_rng_task);
	return(ret);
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
