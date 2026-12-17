/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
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
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_CAMELLIA

#ifndef _HAVE_MP_COMMON_CAMELLIA_H
	#define _HAVE_MP_COMMON_CAMELLIA_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonCamellia
	 * @{
	 */

	/** Camellia block size (bytes) */
	#define MP_CRYPTO_CAMELLIA_BLOCK 16

	/* The configured size is what the generic cipher dispatch accepts.
	 * mp_crypto_camellia_init() still accepts 16, 24 and 32. */
	#if MP_CRYPTO_CAMELLIA_BITS == 128
		#define MP_CRYPTO_CAMELLIA_KEY 16
	#elif MP_CRYPTO_CAMELLIA_BITS == 192
		#define MP_CRYPTO_CAMELLIA_KEY 24
	#elif MP_CRYPTO_CAMELLIA_BITS == 256
		#define MP_CRYPTO_CAMELLIA_KEY 32
	#else
		#error MP_CRYPTO_CAMELLIA_BITS must be 128, 192 or 256
	#endif

	/**
	 * @brief Camellia context, owned by the caller
	 *
	 * KL, KR, KA and KB are the RFC 3713 128-bit schedule values. Round
	 * keys are rotations of those, taken when a block runs. With
	 * MP_CRYPTO_SCA each half is two Boolean shares and is refreshed on
	 * every block. One context is not safe to use from two tasks at once:
	 * a block refreshes those shares in place.
	 */
	typedef struct mp_crypto_camellia_s mp_crypto_camellia_t;

	struct mp_crypto_camellia_s {
		/** 18 for a 128-bit key, 24 for 192 and 256; 0 before init */
		unsigned int rounds;
		/** key length in bytes (16, 24 or 32); 0 before init */
		unsigned int keylen;
#ifdef MP_CRYPTO_SCA
		/** [half][share], half 0 is the left 64 bits. Value is share0 XOR share1. */
		uint64_t kl[2][2];
		uint64_t kr[2][2];
		uint64_t ka[2][2];
		uint64_t kb[2][2];
#else
		/** left 64 bits, then right 64 bits */
		uint64_t kl[2];
		uint64_t kr[2];
		uint64_t ka[2];
		uint64_t kb[2];
#endif
	};

	/** @} */

	/** FALSE when the key length is not 16, 24 or 32, or mask entropy is missing */
	mp_ret_t mp_crypto_camellia_init(mp_crypto_camellia_t *ctx, const void *key, unsigned int keylen);
	/** MP_CRYPTO_CAMELLIA_BLOCK bytes written, 0 when the cipher was not started or inlen is not 16 */
	unsigned int mp_crypto_camellia_update_block(mp_crypto_camellia_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** MP_CRYPTO_CAMELLIA_BLOCK bytes written, 0 when the cipher was not started or inlen is not 16 */
	unsigned int mp_crypto_camellia_update_block_inv(mp_crypto_camellia_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** wipes the context; safe on NULL and on a cipher already freed */
	void mp_crypto_camellia_free(mp_crypto_camellia_t *ctx);

#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>

	/**
	 * Encrypt one block on Boolean shares. rng is a generator the caller
	 * already started; this does not call mp_crypto_mask_start(). in1 may
	 * be NULL when the input is public: the block enters as (in0, 0) and
	 * is refreshed. out0 and out1 receive the ciphertext shares. The
	 * caller unmasks only when that block is public. Returns 16, or 0 when
	 * the context was not started or a pointer is NULL. Schedule values
	 * are refreshed.
	 */
	unsigned int mp_crypto_camellia_block_shares(mp_crypto_camellia_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
	/** Decrypt one block on Boolean shares. Same contract as mp_crypto_camellia_block_shares(). */
	unsigned int mp_crypto_camellia_block_inv_shares(mp_crypto_camellia_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
#endif

#endif
#endif
