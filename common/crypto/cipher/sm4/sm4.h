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

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_SM4

#ifndef _HAVE_MP_COMMON_SM4_H
	#define _HAVE_MP_COMMON_SM4_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonSm4
	 * @{
	 */

	/** SM4 block size (bytes). GB/T 32907 is 128 bits, one key length. */
	#define MP_CRYPTO_SM4_BLOCK 16

	/** SM4 key size (bytes). */
	#define MP_CRYPTO_SM4_KEY 16

	/** SM4 rounds. Decryption is the same network with these keys reversed. */
	#define MP_CRYPTO_SM4_ROUNDS 32

	/**
	 * @brief SM4 context, owned by the caller
	 *
	 * Thirty-two round keys. With MP_CRYPTO_SCA each key word is two Boolean
	 * shares and the context grows by that second copy plus blockShare.
	 * Round keys are refreshed at every block. blockShare is room a mode can
	 * borrow; SM4 does not read it. mp_crypto_sm4_free() wipes both.
	 */
	typedef struct mp_crypto_sm4_s mp_crypto_sm4_t;

	struct mp_crypto_sm4_s {
		/** MP_CRYPTO_SM4_ROUNDS when started, 0 otherwise */
		unsigned int rounds;
#ifdef MP_CRYPTO_SCA
		/** round key i is rk[i][0] ^ rk[i][1] */
		uint32_t rk[MP_CRYPTO_SM4_ROUNDS][2];
		/**
		 * Second shares a mode may keep across calls. SM4 does not read
		 * them. Wiped by mp_crypto_sm4_free().
		 */
		uint8_t blockShare[2][MP_CRYPTO_SM4_BLOCK];
#else
		/** round keys of the expanded key */
		uint32_t rk[MP_CRYPTO_SM4_ROUNDS];
#endif
	};

	/** @} */

	/**
	 * FALSE when a pointer is missing, keylen is not 16, or (under
	 * MP_CRYPTO_SCA) the mask generator has no entropy. A rejected length
	 * or a NULL argument leaves an already started context as it was. An
	 * entropy failure wipes the context and does not start it.
	 */
	mp_ret_t mp_crypto_sm4_init(mp_crypto_sm4_t *ctx, const void *key, unsigned int keylen);
	/** MP_CRYPTO_SM4_BLOCK bytes written, 0 when the cipher was not started,
	 *  a pointer is missing, inlen is not 16, or mask entropy is missing.
	 *  On 0, out is left unchanged. */
	unsigned int mp_crypto_sm4_update_block(mp_crypto_sm4_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** Decrypt one block. Same contract as mp_crypto_sm4_update_block(). */
	unsigned int mp_crypto_sm4_update_block_inv(mp_crypto_sm4_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** Wipes the context. Safe on NULL and on a cipher already freed. */
	void mp_crypto_sm4_free(mp_crypto_sm4_t *ctx);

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
	unsigned int mp_crypto_sm4_block_shares(mp_crypto_sm4_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
	/** Decrypt one block on Boolean shares. Same contract as mp_crypto_sm4_block_shares(). */
	unsigned int mp_crypto_sm4_block_inv_shares(mp_crypto_sm4_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
#endif

#endif
#endif
