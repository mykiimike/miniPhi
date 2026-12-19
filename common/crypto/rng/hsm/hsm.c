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

#ifdef SUPPORT_COMMON_CRYPTO_RNG_HSM

#ifndef MP_ARCH_HSM
	#error HSM needs an accelerator declared on the series or the MCU
#endif

/**
@defgroup mpCommonHsm HSM

@ingroup mpCommon

@brief Hardware entropy

The series or the MCU declares the block, and that declaration is what
puts this module in the build. One read fills the caller's buffer from
the accelerator. A DRBG seeds from here. mp_crypto_rng_bytes() is the draw.

Every byte goes through the SP 800-90B section 4.4 health tests, with an
assumed min-entropy H of one bit per byte and alpha = 2^-20: the
repetition count cutoff is 1 + ceil(20 / H) = 21, and the adaptive
proportion cutoff over a window of 512 is the binomial quantile, 311.
The tests have no branch on the samples. They catch a stuck or strongly
biased block. They do not make the block a validated entropy source.
A dedicated pool serializes the tests and the accelerator state. Three
failures within the last eight public read attempts latch the source off;
a success does not erase older failures from that window.

@{
*/

#define _HSM_RCT 21u
#define _HSM_APT_WINDOW 512u
#define _HSM_APT 311u
#define _HSM_STARTUP 1024u
#define _HSM_LATCH 3
#define _HSM_WINDOW 8

MP_CRYPTO_POOL(_mp_crypto_hsm_pool, 1);

static uint32_t _rctLast, _rctRun;
static uint32_t _aptFirst, _aptHits, _aptSeen;
static mp_bool_t _started;
static uint8_t _failureWindow[_HSM_WINDOW];
static unsigned int _failureIndex, _failureSamples, _failureCount;

/* 1 when a byte fails. The state runs across reads, as the tests require. */
static uint32_t _mp_crypto_hsm_health(const uint8_t *bytes, unsigned int size) {
	uint32_t bad = 0;
	unsigned int i;

	for(i = 0; i < size; i++) {
		uint32_t x = bytes[i];
		uint32_t same = mp_ct_eq(x, _rctLast);
		uint32_t open = mp_ct_is_zero(_aptSeen);
		uint32_t hit;

		_rctRun = mp_ct_select(mp_ct_mask(same), _rctRun + 1u, 1u);
		_rctLast = x;
		bad |= mp_ct_ge(_rctRun, _HSM_RCT);

		_aptFirst = mp_ct_select(mp_ct_mask(open), x, _aptFirst);
		hit = mp_ct_eq(x, _aptFirst);
		_aptHits = mp_ct_select(mp_ct_mask(open), 1u, _aptHits + hit);
		bad |= mp_ct_ge(_aptHits, _HSM_APT);
		_aptSeen = (_aptSeen + 1u) & (_HSM_APT_WINDOW - 1u);
	}
	return(bad);
}

static void _mp_crypto_hsm_reset(void) {
	_rctLast = 0;
	_rctRun = 0;
	_aptFirst = 0;
	_aptHits = 0;
	_aptSeen = 0;
}

/* Record one public read outcome. The window retains both successes and
 * failures, so intermittent failures accumulate instead of being reset by
 * an isolated success. */
static void _mp_crypto_hsm_record(int failed) {
	if(_failureSamples == _HSM_WINDOW)
		_failureCount -= _failureWindow[_failureIndex];
	else
		_failureSamples++;
	_failureWindow[_failureIndex] = (uint8_t)failed;
	_failureIndex = (_failureIndex + 1u) & (_HSM_WINDOW - 1u);
	_failureCount += (unsigned int)failed;
}

/* one accelerator read and the tests over it */
static mp_ret_t _mp_crypto_hsm_read(uint8_t *out, unsigned int size) {
	uint32_t bad;

	if(mp_arch_hsm_entropy(out, size) != YES) {
		static mp_bool_t said;

		mp_crypto_wipe(out, size);
		if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
			mp_printk("HSM: accelerator refused the read");
		}
		return(FALSE);
	}
	bad = _mp_crypto_hsm_health(out, size);
	if(bad) {
		mp_crypto_wipe(out, size);
		_mp_crypto_hsm_reset();
		return(FALSE);
	}
	return(TRUE);
}

/* the start-up tests over 1024 discarded bytes */
static mp_ret_t _mp_crypto_hsm_startup(void) {
	uint8_t scratch[32];
	unsigned int done;

	_mp_crypto_hsm_reset();
	for(done = 0; done < _HSM_STARTUP; done += sizeof(scratch)) {
		if(_mp_crypto_hsm_read(scratch, sizeof(scratch)) != TRUE)
			return(FALSE);
	}
	mp_crypto_wipe(scratch, sizeof(scratch));
	return(TRUE);
}

/**
 * @brief Read entropy from the accelerator
 *
 * Three failures within the last eight public read attempts, start-up
 * included, latch the block off until the next reset. The dedicated pool
 * protects the health tests, the startup flag and the failure window.
 *
 * @param[out] out Buffer of size bytes
 * @param[in] size Number of bytes
 * @return FALSE when size is empty, the accelerator refuses or a health test fails; out is then wiped
 */
mp_ret_t mp_crypto_hsm_entropy(void *out, unsigned int size) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_ret_t ok;

	if(!out || !size)
		return(FALSE);
	key = mp_crypto_pool_take(&_mp_crypto_hsm_pool, &slot);
	if(_failureCount >= _HSM_LATCH) {
		mp_crypto_wipe(out, size);
		ok = FALSE;
	}
	else {
		if(_started == NO) {
			ok = _mp_crypto_hsm_startup();
			if(ok == TRUE)
				_started = YES;
		}
		else
			ok = TRUE;
		if(ok == TRUE)
			ok = _mp_crypto_hsm_read(out, size);
		else
			mp_crypto_wipe(out, size);
		_mp_crypto_hsm_record(ok == TRUE ? 0 : 1);
		if(ok != TRUE && _failureCount == _HSM_LATCH)
			mp_printk("HSM: %d failures in the last %d reads, the source is off until reset", _HSM_LATCH, _HSM_WINDOW);
	}
	mp_crypto_pool_give(&_mp_crypto_hsm_pool, slot, key);
	return(ok);
}

/**@}*/

#endif
