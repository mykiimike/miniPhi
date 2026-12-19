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
#ifdef SUPPORT_COMMON_CRYPTO_RNG

#ifndef _HAVE_MP_COMMON_RNG_H
	#define _HAVE_MP_COMMON_RNG_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonRng
	 * @{
	 */

	/** @} */

	#ifndef MP_CRYPTO_RNG_PERIOD
		#define MP_CRYPTO_RNG_PERIOD 60000
	#endif

	#ifndef MP_CRYPTO_RNG_RESEED
		#define MP_CRYPTO_RNG_RESEED 256
	#endif

	/** die-sensor samples per seed, alternating the temperature and the reference */
	#ifndef MP_CRYPTO_RNG_SAMPLES
		#define MP_CRYPTO_RNG_SAMPLES 128
	#endif

	/** distinct low bytes a die-sensor seed must carry, or it is refused */
	#ifndef MP_CRYPTO_RNG_LEVELS
		#define MP_CRYPTO_RNG_LEVELS 8
	#endif

	/** ADC sampling policy token: COMBINE always samples when available;
	 * FALLBACK samples only when the HSM did not contribute to this attempt. */
	#ifndef MP_CRYPTO_RNG_ADC_POLICY
		#define MP_CRYPTO_RNG_ADC_POLICY COMBINE
	#endif

	/** hash under HMAC-DRBG, a C token stringized at use: AUTO, SHA256, SHA512...
	 * AUTO picks SHA256 when usable, else the first usable registered hash.
	 * A named hash that is absent or unusable refuses the seed. */
	#ifndef MP_CRYPTO_RNG_HASH
		#define MP_CRYPTO_RNG_HASH AUTO
	#endif

	/* Define MP_CRYPTO_RNG_JITTER to mix cycle-counter deltas. The
	 * architecture must declare MP_ARCH_CYCLE_COUNTER and provide
	 * mp_ret_t mp_clock_cycle(uint32_t *out), FALSE on an invalid snapshot. */
	#ifndef MP_CRYPTO_RNG_JITTER_SAMPLES
		#define MP_CRYPTO_RNG_JITTER_SAMPLES 32
	#endif
	#ifndef MP_CRYPTO_RNG_JITTER_LEVELS
		#define MP_CRYPTO_RNG_JITTER_LEVELS 8
	#endif
	#ifndef MP_CRYPTO_RNG_JITTER_RUN
		#define MP_CRYPTO_RNG_JITTER_RUN 4
	#endif

	/** one task, reseeding while the generator is drawn from; called from the kernel */
	void mp_crypto_rng_start(mp_kernel_t *kernel);
	void mp_crypto_rng_stop(void);
	/**
	 * Draws size bytes, at most MP_CRYPTO_HMAC_DRBG_MAX.
	 * FALSE until the task has seeded, or when size is empty.
	 */
	mp_ret_t mp_crypto_rng_bytes(void *out, unsigned int size);

	/** Selects the separate non-critical context and its unconsumed-tail cache.
	 * Not suitable for keys, tokens, nonces or other security-sensitive output. */
	#define MP_CRYPTO_RNG_FLAG_NONCRITICAL 0x01u

	/**
	 * Extended draw. flags == 0 keeps the standard strong path without cache.
	 * MP_CRYPTO_RNG_FLAG_NONCRITICAL selects the separate non-critical DRBG
	 * context and returns unconsumed tail bytes on later calls. Unknown flags
	 * return FALSE. On the non-critical path, a failure after a cache drain may
	 * leave an output prefix written; never use output unless the return is TRUE.
	 */
	mp_ret_t mp_crypto_rng_bytes_ex(void *out, unsigned int size, uint32_t flags);
	/** Convenience wrapper for mp_crypto_rng_bytes_ex(..., MP_CRYPTO_RNG_FLAG_NONCRITICAL). */
	mp_ret_t mp_crypto_rng_noncritical_bytes(void *out, unsigned int size);
	/** the generator the task reseeds, "HMAC-DRBG" */
	const char *mp_crypto_rng_generator(void);
	/** the label of the selected hash; NULL when no usable hash is available */
	const char *mp_crypto_rng_hash(void);

#endif
#endif
