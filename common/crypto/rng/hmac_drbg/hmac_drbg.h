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
#ifdef SUPPORT_COMMON_CRYPTO_RNG_HMAC_DRBG

#ifndef _HAVE_MP_COMMON_HMAC_DRBG_H
	#define _HAVE_MP_COMMON_HMAC_DRBG_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonHmacDrbg
	 * @{
	 */

	/** bytes one mp_crypto_hmac_drbg_generate() may return (NIST: 2^19 bits) */
	#define MP_CRYPTO_HMAC_DRBG_MAX (1u << 16)

	/** generates before the next one asks for mp_crypto_hmac_drbg_reseed(); NIST allows 2^48 */
	#define MP_CRYPTO_HMAC_DRBG_RESEED (1u << 20)

	typedef struct mp_crypto_hmac_drbg_s mp_crypto_hmac_drbg_t;

	struct mp_crypto_hmac_drbg_s {
		/** NULL before init and after free */
		const mp_crypto_hash_algo_t *algo;

		/** HMAC key, algo->size bytes */
		uint8_t key[MP_CRYPTO_HASH_SIZE_MAX];

		/** chaining value, algo->size bytes */
		uint8_t v[MP_CRYPTO_HASH_SIZE_MAX];

		/** successful generates since the last seed; 1 after init and reseed */
		uint32_t reseed;
	};

	/** @} */

	/**
	 * hash is a name of HASH. A NULL entropy pointer reads the HSM when the series
	 * declares one (one digest, plus half a digest of nonce when nonce is also NULL).
	 * An entropy buffer is the deterministic seed. FALSE when the build does not
	 * carry hash, the HSM is absent or returned nothing, or a supplied entropy is empty.
	 */
	mp_ret_t mp_crypto_hmac_drbg_init(mp_crypto_hmac_drbg_t *ctx, const char *hash, const void *entropy, unsigned int entropylen, const void *nonce, unsigned int noncelen, const void *personal, unsigned int personlen);
	/** mixes new entropy in. A NULL entropy pointer reads one digest from the HSM when the series declares one. FALSE when ctx is not started, the HSM is absent or returned nothing, or a supplied entropy is empty; ctx is then unchanged */
	mp_ret_t mp_crypto_hmac_drbg_reseed(mp_crypto_hmac_drbg_t *ctx, const void *entropy, unsigned int entropylen, const void *additional, unsigned int addlen);
	/**
	 * Writes size bytes, at most MP_CRYPTO_HMAC_DRBG_MAX. additional may be NULL with a length of 0.
	 * FALSE when a reseed is due, size is 0 or too big, or ctx is not started; out is then unchanged.
	 */
	mp_ret_t mp_crypto_hmac_drbg_generate(mp_crypto_hmac_drbg_t *ctx, void *out, unsigned int size, const void *additional, unsigned int addlen);
	/**
	 * Extended generate: also returns the unconsumed tail of the last V before
	 * the final Update. tail and tail_len are both NULL or both provided; tail
	 * must hold MP_CRYPTO_HASH_SIZE_MAX bytes. *tail_len is zero on entry and
	 * on failure, and at most digest_size - 1 on success.
	 */
	mp_ret_t mp_crypto_hmac_drbg_generate_ex(mp_crypto_hmac_drbg_t *ctx, void *out, unsigned int size, const void *additional, unsigned int addlen, uint8_t *tail, unsigned int *tail_len);
	/** wipes the context, the key with it */
	void mp_crypto_hmac_drbg_free(mp_crypto_hmac_drbg_t *ctx);

#endif
#endif
