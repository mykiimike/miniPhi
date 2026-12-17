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

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_SERPENT

#ifndef _HAVE_MP_COMMON_SERPENT_H
	#define _HAVE_MP_COMMON_SERPENT_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonSerpent
	 * @{
	 */

	/** Serpent block size (bytes). The AES submission is 128 bits. */
	#define MP_CRYPTO_SERPENT_BLOCK 16

	/** Subkeys. 32 round keys plus the final whitening key. */
	#define MP_CRYPTO_SERPENT_KEYS 33

	/* The configured size is what the generic cipher dispatch accepts.
	 * mp_crypto_serpent_init() still accepts 16, 24 and 32. */
	#if MP_CRYPTO_SERPENT_BITS == 128
		#define MP_CRYPTO_SERPENT_KEY 16
	#elif MP_CRYPTO_SERPENT_BITS == 192
		#define MP_CRYPTO_SERPENT_KEY 24
	#elif MP_CRYPTO_SERPENT_BITS == 256
		#define MP_CRYPTO_SERPENT_KEY 32
	#else
		#error MP_CRYPTO_SERPENT_BITS must be 128, 192 or 256
	#endif

	/**
	 * @brief Serpent context, owned by the caller
	 *
	 * 33 subkeys of four 32-bit words, in bitslice form (before IP).
	 * With MP_CRYPTO_SCA each word is two Boolean shares, refreshed on
	 * every block. One context is not safe to use from two tasks at once.
	 * blockShare is room a mode can borrow; Serpent does not read it.
	 * mp_crypto_serpent_free() wipes the context.
	 */
	typedef struct mp_crypto_serpent_s mp_crypto_serpent_t;

	struct mp_crypto_serpent_s {
		/** 32 when started, 0 otherwise */
		unsigned int rounds;
#ifdef MP_CRYPTO_SCA
		/** subkey i word j is k[i][j][0] XOR k[i][j][1] */
		uint32_t k[MP_CRYPTO_SERPENT_KEYS][4][2];
		/**
		 * Second shares a mode may keep across calls. Serpent does not
		 * read them. Wiped by mp_crypto_serpent_free().
		 */
		uint8_t blockShare[2][MP_CRYPTO_SERPENT_BLOCK];
#else
		/** bitslice subkeys, before the initial permutation */
		uint32_t k[MP_CRYPTO_SERPENT_KEYS][4];
#endif
	};

	/** @} */

	/**
	 * FALSE when a pointer is missing, keylen is not 16, 24 or 32, or
	 * (under MP_CRYPTO_SCA) the mask generator has no entropy. A rejected
	 * length or a NULL argument leaves an already started context as it
	 * was. An entropy failure wipes the context and does not start it.
	 * Nothing is written to a caller's buffer on failure.
	 */
	mp_ret_t mp_crypto_serpent_init(mp_crypto_serpent_t *ctx, const void *key, unsigned int keylen);
	/** MP_CRYPTO_SERPENT_BLOCK bytes written, 0 when the cipher was not
	 *  started, a pointer is missing, inlen is not 16, or mask entropy is
	 *  missing. On 0, out is left unchanged. */
	unsigned int mp_crypto_serpent_update_block(mp_crypto_serpent_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** Decrypt one block. Same contract as mp_crypto_serpent_update_block(). */
	unsigned int mp_crypto_serpent_update_block_inv(mp_crypto_serpent_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** Wipes the context. Safe on NULL and on a cipher already freed. */
	void mp_crypto_serpent_free(mp_crypto_serpent_t *ctx);

#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>

	/**
	 * Encrypt one block on Boolean shares. rng is a generator the caller
	 * already started; this does not call mp_crypto_mask_start(). in1 may
	 * be NULL when the input is public: the block enters as (in0, 0) and
	 * is refreshed. out0 and out1 receive the ciphertext shares in
	 * submission byte order. The caller unmasks only when that block is
	 * public. Returns 16, or 0 when the context was not started, rng is
	 * NULL, or a pointer is missing. On 0, out0 and out1 are left
	 * unchanged. Subkeys are refreshed. Does not run the plain cipher.
	 */
	unsigned int mp_crypto_serpent_block_shares(mp_crypto_serpent_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
	/** Decrypt one block on Boolean shares. Same contract as mp_crypto_serpent_block_shares(). */
	unsigned int mp_crypto_serpent_block_inv_shares(mp_crypto_serpent_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
#endif

#endif
#endif
