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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_ARIA

#ifndef _HAVE_MP_COMMON_ARIA_H
	#define _HAVE_MP_COMMON_ARIA_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonAria
	 * @{
	 */

	/** ARIA block size (bytes). RFC 5794 is 128 bits. */
	#define MP_CRYPTO_ARIA_BLOCK 16

	/** Round keys stored: 12, 14 or 16 rounds, plus the final key addition. */
	#define MP_CRYPTO_ARIA_KEYS 17

	/* The configured size is what the generic cipher dispatch accepts.
	 * mp_crypto_aria_init() still accepts 16, 24 and 32. */
	#if MP_CRYPTO_ARIA_BITS == 128
		#define MP_CRYPTO_ARIA_KEY 16
	#elif MP_CRYPTO_ARIA_BITS == 192
		#define MP_CRYPTO_ARIA_KEY 24
	#elif MP_CRYPTO_ARIA_BITS == 256
		#define MP_CRYPTO_ARIA_KEY 32
	#else
		#error MP_CRYPTO_ARIA_BITS must be 128, 192 or 256
	#endif

	/**
	 * @brief ARIA context, owned by the caller
	 *
	 * Encryption round keys ek1..ek{n+1}. Decryption keys are the same
	 * bytes with the diffusion of RFC 5794 applied to the middle keys
	 * when a block runs; they are not stored again. With MP_CRYPTO_SCA
	 * each key byte is two Boolean shares, refreshed on every block.
	 * blockShare is room a mode can borrow; ARIA does not read it.
	 * mp_crypto_aria_free() wipes both. One context is not safe to use
	 * from two tasks at once: a block refreshes those shares in place.
	 */
	typedef struct mp_crypto_aria_s mp_crypto_aria_t;

	struct mp_crypto_aria_s {
		/** 12, 14 or 16 when started, 0 otherwise */
		unsigned int rounds;
#ifdef MP_CRYPTO_SCA
		/** ek[i] is share 0 XOR share 1, i = 0 .. rounds */
		uint8_t ek[MP_CRYPTO_ARIA_KEYS][2][MP_CRYPTO_ARIA_BLOCK];
		/**
		 * Second shares a mode may keep across calls. ARIA does not read
		 * them. Wiped by mp_crypto_aria_free().
		 */
		uint8_t blockShare[2][MP_CRYPTO_ARIA_BLOCK];
#else
		/** encryption round keys, 16 bytes each */
		uint8_t ek[MP_CRYPTO_ARIA_KEYS][MP_CRYPTO_ARIA_BLOCK];
#endif
	};

	/** @} */

	/**
	 * FALSE when a pointer is missing, keylen is not 16, 24 or 32, or
	 * (under MP_CRYPTO_SCA) the mask generator has no entropy. A rejected
	 * length or a NULL argument leaves an already started context as it
	 * was. An entropy failure wipes the context and does not start it.
	 */
	mp_ret_t mp_crypto_aria_init(mp_crypto_aria_t *ctx, const void *key, unsigned int keylen);
	/** MP_CRYPTO_ARIA_BLOCK bytes written, 0 when the cipher was not started,
	 *  a pointer is missing, inlen is not 16, or mask entropy is missing.
	 *  On 0, out is left unchanged. out may alias in. */
	unsigned int mp_crypto_aria_update_block(mp_crypto_aria_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** Decrypt one block. Same contract as mp_crypto_aria_update_block(). */
	unsigned int mp_crypto_aria_update_block_inv(mp_crypto_aria_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** Wipes the context. Safe on NULL and on a cipher already freed. */
	void mp_crypto_aria_free(mp_crypto_aria_t *ctx);

#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>

	/**
	 * Encrypt one block on Boolean shares. rng is a generator the caller
	 * already started; this does not call mp_crypto_mask_start(). in1 may
	 * be NULL when the input is public: the block enters as (in0, 0) and
	 * is refreshed. out0 and out1 receive the ciphertext shares. The
	 * caller unmasks only when that block is public. Returns 16, or 0 when
	 * the context was not started, rng is NULL, or a pointer is missing.
	 * On 0, out0 and out1 are left unchanged. Round keys are refreshed.
	 */
	unsigned int mp_crypto_aria_block_shares(mp_crypto_aria_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
	/** Decrypt one block on Boolean shares. Same contract as mp_crypto_aria_block_shares(). */
	unsigned int mp_crypto_aria_block_inv_shares(mp_crypto_aria_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
#endif

#endif
#endif
