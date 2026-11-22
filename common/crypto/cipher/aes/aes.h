/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_AES

#ifndef _HAVE_MP_COMMON_AES_H
	#define _HAVE_MP_COMMON_AES_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonAes
	 * @{
	 */

	/** AES block size (bytes) */
	#define MP_CRYPTO_AES_BLOCK 16

	/* AES-128: 16, AES-192: 24, AES-256: 32 */
	#if MP_CRYPTO_AES_BITS == 128
		#define MP_CRYPTO_AES_KEY 16
	#elif MP_CRYPTO_AES_BITS == 192
		#define MP_CRYPTO_AES_KEY 24
	#elif MP_CRYPTO_AES_BITS == 256
		#define MP_CRYPTO_AES_KEY 32
	#else
		#error MP_CRYPTO_AES_BITS must be 128, 192 or 256
	#endif

	/* the arch header defines mp_arch_aes_t, the state of one hardware cipher */
	#ifdef MP_ARCH_AES
		#include <arch/aes.h>
	#endif

	/**
	 * @brief AES context, owned by the caller
	 *
	 * The round-key array is sized for the largest key (AES-256, 14 rounds
	 * plus one), so a smaller key wastes the tail. The software version
	 * below always builds.
	 *
	 * With MP_CRYPTO_SCA the schedule is stored as two Boolean shares, so
	 * the context grows by one extra copy of the schedule plus
	 * blockShare[2][16]. A mode that must keep a block masked across calls
	 * (GCM's hash subkey and GHASH accumulator) borrows blockShare; AES
	 * itself does not read it. Round keys are refreshed at every block.
	 */
	typedef struct mp_crypto_aes_s mp_crypto_aes_t;

	struct mp_crypto_aes_s {
		/** number of rounds for this key (10, 12 or 14) */
		unsigned int rounds;
		/** key length in bytes (16, 24 or 32) */
		unsigned int keylen;
#ifdef MP_CRYPTO_SCA
		/** round keys as shares: word w is roundKeys[w][0] ^ roundKeys[w][1] */
		uint32_t roundKeys[(14 + 1) * 4][2];
		/**
		 * Second shares a mode keeps across calls. [0] is GCM's H, [1] is
		 * the GHASH accumulator. Wiped by mp_crypto_aes_free().
		 */
		uint8_t blockShare[2][MP_CRYPTO_AES_BLOCK];
#else
		/** round keys, the schedule of the chosen key */
		uint32_t roundKeys[(14 + 1) * 4];
#endif

	#ifdef MP_ARCH_AES
		mp_bool_t onHardware;
		mp_arch_aes_t hw;
	#endif
	};

	/** @} */

	/** FALSE when the key length is not 16, 24 or 32 */
	mp_ret_t mp_crypto_aes_init(mp_crypto_aes_t *ctx, const void *key, unsigned int keylen);
	/** MP_CRYPTO_AES_BLOCK bytes written, 0 when the cipher was not started or inlen is not 16 */
	unsigned int mp_crypto_aes_update_block(mp_crypto_aes_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** MP_CRYPTO_AES_BLOCK bytes written, 0 when the cipher was not started or inlen is not 16;
	 *  the inverse cipher is used by the modes that need to decrypt (CBC, GCM) */
	unsigned int mp_crypto_aes_update_block_inv(mp_crypto_aes_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** wipes the context; safe on a cipher already freed */
	void mp_crypto_aes_free(mp_crypto_aes_t *ctx);

#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>

	/**
	 * Encrypt one block on Boolean shares. rng is a generator the caller
	 * already started; this does not call mp_crypto_mask_start(). in1 may
	 * be NULL when the input is public: the block enters as (in0, 0) and
	 * is refreshed. out0 and out1 receive the ciphertext shares. The
	 * caller unmasks only when that block is public. Returns 16, or 0 when
	 * the context was not started or rng is NULL. Round keys are refreshed.
	 */
	unsigned int mp_crypto_aes_block_shares(mp_crypto_aes_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);
	/** Decrypt one block on Boolean shares. Same contract as mp_crypto_aes_block_shares(). */
	unsigned int mp_crypto_aes_block_inv_shares(mp_crypto_aes_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1);

	/**
	 * Unmasked AES, encryption only, for a key the protocol publishes
	 * (FrodoKEM's seedA). The engine runs whenever the arch has one.
	 * Never give it a secret key.
	 */
	typedef struct mp_crypto_aes_public_s mp_crypto_aes_public_t;

	struct mp_crypto_aes_public_s {
		unsigned int rounds;
		unsigned int keylen;
		uint32_t roundKeys[(14 + 1) * 4];
	#ifdef MP_ARCH_AES
		mp_bool_t onHardware;
		mp_arch_aes_t hw;
	#endif
	};

	mp_ret_t mp_crypto_aes_public_init(mp_crypto_aes_public_t *ctx, const void *key, unsigned int keylen);
	unsigned int mp_crypto_aes_public_update_block(mp_crypto_aes_public_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	void mp_crypto_aes_public_free(mp_crypto_aes_public_t *ctx);
#else
	/* without masking the plain context already serves a public key */
	typedef mp_crypto_aes_t mp_crypto_aes_public_t;
	#define mp_crypto_aes_public_init mp_crypto_aes_init
	#define mp_crypto_aes_public_update_block mp_crypto_aes_update_block
	#define mp_crypto_aes_public_free mp_crypto_aes_free
#endif

	#if defined(SUPPORT_COMMON_CRYPTO_SELFTEST) && defined(MP_ARCH_AES)
		/** software schedule for the self-test; does not call the accelerator */
		mp_ret_t mp_crypto_aes_soft_init(mp_crypto_aes_t *ctx, const void *key, unsigned int keylen);
	#endif

	/* an arch with an AES accelerator provides these; init returns NO when
	 * the block is busy or off, and the context then runs in software */
	#ifdef MP_ARCH_AES
		mp_bool_t mp_arch_aes_init(mp_arch_aes_t *hw, const void *key, unsigned int keylen);
		mp_bool_t mp_arch_aes_update_block(mp_arch_aes_t *hw, const void *in, unsigned int inlen, uint8_t *out);
		mp_bool_t mp_arch_aes_update_block_inv(mp_arch_aes_t *hw, const void *in, unsigned int inlen, uint8_t *out);
	#endif

#endif
#endif
