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

		/**
		 * 1 when the context must not be used. Set when the key is rejected
		 * and after a successful final. update and final then return FALSE
		 * and leave the digest untouched. mp_crypto_blake2s_init() clears it.
		 */
		uint8_t dead;

	#ifdef MP_CRYPTO_SCA
		/** keyed mode: chaining value, Boolean shares */
		uint32_t sh_state[8][2];
		/** keyed mode: pending block, Boolean shares. The key block lives here. */
		uint32_t sh_block[16][2];
		/** 1 when sh_state and sh_block hold the keyed digest */
		uint8_t keyed;
	#endif

	#ifdef MP_ARCH_BLAKE2S
		mp_bool_t onHardware;
		mp_arch_blake2s_t hw;
	#endif
	};

	/** @} */

	void mp_crypto_blake2s_init(mp_crypto_blake2s_t *ctx);
	/**
	 * keylen 0 is the unkeyed digest (key may be NULL). A NULL key with a
	 * non-zero length, or a length above MP_CRYPTO_BLAKE2S_KEY, is refused:
	 * the context is wiped and dead, and this returns FALSE. Also FALSE when
	 * MP_CRYPTO_SCA is on, a key is set, and the mask generator has no
	 * entropy: the context then holds no key.
	 */
	mp_ret_t mp_crypto_blake2s_init_key(mp_crypto_blake2s_t *ctx, const void *key, unsigned int keylen);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Key already split into two Boolean shares, only read. Both pointers
		 * are required when keylen is not 0. A raw key uses
		 * mp_crypto_blake2s_init_key(). keylen 0 is the unkeyed digest.
		 */
		mp_ret_t mp_crypto_blake2s_init_key_shares(mp_crypto_blake2s_t *ctx, const uint8_t *key0, const uint8_t *key1, unsigned int keylen);
	#endif
	/**
	 * FALSE when the context is dead, data is NULL and size is not 0, or a
	 * keyed context has no entropy. The context is left unchanged in those
	 * cases. TRUE otherwise. The bytes are public. A secret message uses
	 * mp_crypto_blake2s_update_secret().
	 */
	mp_ret_t mp_crypto_blake2s_update(mp_crypto_blake2s_t *ctx, const void *data, unsigned int size);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Both shares of a message on a keyed context. in0 and in1 are required
		 * when size is not 0. FALSE, context unchanged, when the generator has
		 * no entropy. FALSE and the context is wiped when it is not keyed or
		 * a share pointer is missing.
		 */
		mp_ret_t mp_crypto_blake2s_update_shares(mp_crypto_blake2s_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size);
		/** Secret message bytes. Masked inside; data is not modified. Same failure rule as update_shares. */
		mp_ret_t mp_crypto_blake2s_update_secret(mp_crypto_blake2s_t *ctx, const void *data, unsigned int size);
	#endif
	/**
	 * FALSE when the context is dead, digest is NULL, or a keyed context has
	 * no entropy; digest is then left untouched. A missing digest leaves the
	 * context usable. The digest of a successful keyed call is recombined
	 * here because it is the MAC handed back to the caller. TRUE otherwise.
	 * On success the context is wiped and stays dead, so a later update or
	 * final returns FALSE and does not write another digest.
	 */
	mp_ret_t mp_crypto_blake2s_final(mp_crypto_blake2s_t *ctx, uint8_t digest[MP_CRYPTO_BLAKE2S_SIZE]);
	#ifdef MP_CRYPTO_SCA
		/**
		 * End a keyed digest into two shares. out0[i] ^ out1[i] is digest byte i.
		 * Both buffers are required and must not overlap; this call does not
		 * recombine. FALSE and nothing is written when the context is dead or
		 * the generator has no entropy: the context is left as it is. FALSE
		 * and the context is wiped when it is not keyed, either buffer is
		 * missing, or the buffers overlap. On success the context is wiped
		 * and stays dead.
		 */
		mp_ret_t mp_crypto_blake2s_final_shares(mp_crypto_blake2s_t *ctx, uint8_t out0[MP_CRYPTO_BLAKE2S_SIZE], uint8_t out1[MP_CRYPTO_BLAKE2S_SIZE]);
	#endif
	/**
	 * One shot. FALSE, digest left untouched, when digest is missing, data is
	 * missing for a non-zero size, or the 64-bit length would wrap.
	 */
	mp_ret_t mp_crypto_blake2s(const void *data, unsigned int size, uint8_t digest[MP_CRYPTO_BLAKE2S_SIZE]);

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
