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
#ifdef SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S

#ifndef _HAVE_MP_COMMON_BLAKE2S_H
	#define _HAVE_MP_COMMON_BLAKE2S_H

	#include <stdint.h>

	/* the arch header defines mp_arch_blake2s_t, the state of one hardware digest */
	#ifdef MP_ARCH_BLAKE2S
		#include <arch/blake2s.h>
	#endif

	/**
	 * @defgroup mpCommonBlake2s
	 * @{
	 */

	#define MP_CRYPTO_BLAKE2S_SIZE 32
	#define MP_CRYPTO_BLAKE2S_BLOCK 64
	#define MP_CRYPTO_BLAKE2S_KEY 32

	typedef struct mp_crypto_blake2s_s mp_crypto_blake2s_t;

	struct mp_crypto_blake2s_s {
		uint32_t state[8];

		/** bytes compressed so far, not counting what is still in block */
		uint64_t count;

		uint8_t block[MP_CRYPTO_BLAKE2S_BLOCK];
		uint8_t used;

	#ifdef MP_CRYPTO_SCA
		/** keyed mode: chaining value, Boolean shares */
		uint32_t sh_state[8][2];
		/** keyed mode: pending block, Boolean shares. The key block lives here. */
		uint32_t sh_block[16][2];
		/** 1 when sh_state and sh_block hold the keyed digest */
		uint8_t keyed;
		/** 1 when init_key failed closed; update and final then fail */
		uint8_t dead;
	#endif

	#ifdef MP_ARCH_BLAKE2S
		mp_bool_t onHardware;
		mp_arch_blake2s_t hw;
	#endif
	};

	/** @} */

	void mp_crypto_blake2s_init(mp_crypto_blake2s_t *ctx);
	/**
	 * key NULL or keylen 0 is the unkeyed digest; a longer key is cut at
	 * MP_CRYPTO_BLAKE2S_KEY. FALSE when MP_CRYPTO_SCA is on, a key is set,
	 * and the mask generator has no entropy: the context then holds no key.
	 * TRUE otherwise, including every call with MP_CRYPTO_SCA off.
	 */
	mp_ret_t mp_crypto_blake2s_init_key(mp_crypto_blake2s_t *ctx, const void *key, unsigned int keylen);
	/**
	 * FALSE when a keyed context has no entropy or init_key already failed.
	 * The context is left unchanged on an entropy failure. TRUE otherwise.
	 */
	mp_ret_t mp_crypto_blake2s_update(mp_crypto_blake2s_t *ctx, const void *data, unsigned int size);
	/**
	 * FALSE when a keyed context has no entropy or init_key already failed;
	 * digest is then left untouched. The digest of a successful keyed call
	 * is recombined here because it is the value handed back to the caller.
	 * TRUE otherwise. The context is wiped on success.
	 */
	mp_ret_t mp_crypto_blake2s_final(mp_crypto_blake2s_t *ctx, uint8_t digest[MP_CRYPTO_BLAKE2S_SIZE]);
	void mp_crypto_blake2s(const void *data, unsigned int size, uint8_t digest[MP_CRYPTO_BLAKE2S_SIZE]);

	#if defined(SUPPORT_COMMON_CRYPTO_SELFTEST) && defined(MP_ARCH_BLAKE2S)
		/** software digest for the self-test; the accelerator stays off */
		void mp_crypto_blake2s_soft_init(mp_crypto_blake2s_t *ctx);
	#endif

	/* an arch with a BLAKE2S accelerator provides these; init returns NO when the block is busy or off, and the context then runs in software. Keyed digests do not call them */
	#ifdef MP_ARCH_BLAKE2S
		mp_bool_t mp_arch_blake2s_init(mp_arch_blake2s_t *hw);
		void mp_arch_blake2s_update(mp_arch_blake2s_t *hw, const uint8_t *data, unsigned int size);
		void mp_arch_blake2s_final(mp_arch_blake2s_t *hw, uint8_t digest[MP_CRYPTO_BLAKE2S_SIZE]);
	#endif

#endif
#endif
