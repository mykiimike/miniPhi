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

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_TWOFISH

#ifndef _HAVE_MP_COMMON_TWOFISH_H
	#define _HAVE_MP_COMMON_TWOFISH_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonTwofish
	 * @{
	 */

	/** Twofish block size (bytes). The AES submission is 128 bits. */
	#define MP_CRYPTO_TWOFISH_BLOCK 16

	/* The configured size is what the generic cipher dispatch accepts.
	 * mp_crypto_twofish_init() still accepts 16, 24 and 32. */
	#if MP_CRYPTO_TWOFISH_BITS == 128
		#define MP_CRYPTO_TWOFISH_KEY 16
	#elif MP_CRYPTO_TWOFISH_BITS == 192
		#define MP_CRYPTO_TWOFISH_KEY 24
	#elif MP_CRYPTO_TWOFISH_BITS == 256
		#define MP_CRYPTO_TWOFISH_KEY 32
	#else
		#error MP_CRYPTO_TWOFISH_BITS must be 128, 192 or 256
	#endif

	/**
	 * @brief Twofish context, owned by the caller
	 *
	 * Forty subkey words (8 whitening + 32 round) and the compact
	 * Reed-Solomon S-box key (at most four words). The key-dependent
	 * S-boxes are not expanded. With MP_CRYPTO_SCA each word is two
	 * Boolean shares and is refreshed on every block. One context is
	 * not safe to use from two tasks at once.
	 */
	typedef struct mp_crypto_twofish_s mp_crypto_twofish_t;

	struct mp_crypto_twofish_s {
		/** 2, 3 or 4 (key bits / 64); 0 before init and after free */
		unsigned int k64;
#ifdef MP_CRYPTO_SCA
		/** subkey i is sk[i][0] XOR sk[i][1] */
		uint32_t sk[40][2];
		/** S_i is s[i][0] XOR s[i][1]; S_i is the RS word of key bytes 8*i */
		uint32_t s[4][2];
#else
		/** K_0 .. K_39, little-endian words, submission order */
		uint32_t sk[40];
		/** S_0 .. S_{k-1}; unused entries stay 0 */
		uint32_t s[4];
#endif
	};

	/** @} */

	/**
	 * FALSE when a pointer is missing, keylen is not 16, 24 or 32, or
	 * (under MP_CRYPTO_SCA) the mask generator has no entropy. A rejected
	 * length or a NULL argument leaves an already started context as it
	 * was. An entropy failure wipes the context and does not start it.
	 */
	mp_ret_t mp_crypto_twofish_init(mp_crypto_twofish_t *ctx, const void *key, unsigned int keylen);
	/** MP_CRYPTO_TWOFISH_BLOCK bytes written, 0 when the cipher was not
	 *  started, a pointer is missing, inlen is not 16, or mask entropy is
	 *  missing. On 0, out is left unchanged. */
	unsigned int mp_crypto_twofish_update_block(mp_crypto_twofish_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** Decrypt one block. Same contract as mp_crypto_twofish_update_block(). */
	unsigned int mp_crypto_twofish_update_block_inv(mp_crypto_twofish_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** Wipes the context. Safe on NULL and on a cipher already freed. */
	void mp_crypto_twofish_free(mp_crypto_twofish_t *ctx);

#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>

	/**
	 * Encrypt one block on Boolean shares. rng is a generator the caller
	 * already started; this does not call mp_crypto_mask_start(). in1 may
	 * be NULL when the input is public: the block enters as (in0, 0) and
	 * is refreshed. out0 and out1 receive the ciphertext shares. The
	 * caller unmasks only when that block is public. Returns 16, or 0 when
	 * the context was not started, rng is NULL, or a pointer is missing.
	 * On 0, out0 and out1 are left unchanged. Subkeys and S are refreshed.
	 */
	unsigned int mp_crypto_twofish_block_shares(mp_crypto_twofish_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
	/** Decrypt one block on Boolean shares. Same contract as mp_crypto_twofish_block_shares(). */
	unsigned int mp_crypto_twofish_block_inv_shares(mp_crypto_twofish_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
#endif

#endif
#endif
