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

#ifdef SUPPORT_COMMON_CRYPTO_MAC_SIPHASH

#ifndef _HAVE_MP_COMMON_SIPHASH_H
	#define _HAVE_MP_COMMON_SIPHASH_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonSipHash SipHash-2-4
	 * @ingroup mpCommon
	 * @brief SipHash-2-4, 128-bit key, 64-bit tag
	 * @{
	 */

	/** SipHash-2-4 key, 16 bytes */
	#define MP_CRYPTO_SIPHASH_KEY 16

	/** SipHash-2-4 tag, 8 bytes */
	#define MP_CRYPTO_SIPHASH_SIZE 8

	/** SipHash message block, 8 bytes */
	#define MP_CRYPTO_SIPHASH_BLOCK 8

	/** Compression rounds. Fixed; this module is SipHash-2-4. */
	#define MP_CRYPTO_SIPHASH_CROUND 2

	/** Finalization rounds. Fixed; this module is SipHash-2-4. */
	#define MP_CRYPTO_SIPHASH_DROUND 4

	typedef struct mp_crypto_siphash_s mp_crypto_siphash_t;

	/**
	 * Caller-owned SipHash-2-4 context. Nothing is allocated.
	 * nbytes is the message length modulo 256: the specification places
	 * only that byte in the last block. dead is 1 after a rejected init,
	 * after final, and after free. A dead context accepts no further input.
	 */
	struct mp_crypto_siphash_s {
		/** plain state. Under MP_CRYPTO_SCA this stays zero; the shares hold it. */
		uint64_t v[4];
		/** plain partial block. Under MP_CRYPTO_SCA this stays zero. */
		uint8_t buf[MP_CRYPTO_SIPHASH_BLOCK];
		/** bytes in the partial block, 0..7 */
		uint8_t used;
		/** message length modulo 256 */
		uint8_t nbytes;
		/** 1 when update and final must refuse the context */
		uint8_t dead;
	#ifdef MP_CRYPTO_SCA
		/** 1 when sh_v holds the state */
		uint8_t masked;
		/** Boolean shares of the four state words */
		uint64_t sh_v[4][2];
		/** Boolean shares of the partial little-endian word */
		uint64_t sh_buf[2];
	#endif
	};

	/**
	 * FALSE, context wiped and dead, when ctx is NULL, keylen is not 16,
	 * or key is NULL. Under MP_CRYPTO_SCA the key is split a byte at a time.
	 * FALSE, context wiped and dead and holding no key, when the mask
	 * generator has no entropy. There is no plain fallback.
	 */
	mp_ret_t mp_crypto_siphash_init(mp_crypto_siphash_t *ctx, const void *key, unsigned int keylen);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Key already split into two Boolean shares, only read. Both
		 * pointers are required. A raw key uses mp_crypto_siphash_init().
		 * FALSE and the context is wiped when either share is missing or
		 * keylen is not 16.
		 */
		mp_ret_t mp_crypto_siphash_init_shares(mp_crypto_siphash_t *ctx, const uint8_t *key0, const uint8_t *key1, unsigned int keylen);
	#endif
	/**
	 * FALSE when the context is dead, or data is NULL and size is not 0.
	 * The context is left unchanged in those cases, including when a masked
	 * context has no entropy. TRUE otherwise, including size 0. The bytes
	 * are public. A secret message uses mp_crypto_siphash_update_secret().
	 */
	mp_ret_t mp_crypto_siphash_update(mp_crypto_siphash_t *ctx, const void *data, unsigned int size);
	#ifdef MP_CRYPTO_SCA
		/**
		 * Both shares of a message. in0 and in1 are required when size is
		 * not 0. FALSE, context unchanged, when the generator has no entropy.
		 * FALSE and the context is wiped when it is not masked or a share
		 * pointer is missing.
		 */
		mp_ret_t mp_crypto_siphash_update_shares(mp_crypto_siphash_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size);
		/** Secret message bytes. Masked inside; data is not modified. Same failure rule as update_shares. */
		mp_ret_t mp_crypto_siphash_update_secret(mp_crypto_siphash_t *ctx, const void *data, unsigned int size);
	#endif
	/**
	 * FALSE when the context is dead, tag is NULL, or tag overlaps the
	 * context; nothing is written and a live context stays usable. FALSE,
	 * tag untouched and context unchanged, when a masked context has no
	 * entropy. The tag of a successful masked call is recombined here
	 * because it is the MAC handed back to the caller. On success the
	 * context is wiped and stays dead.
	 */
	mp_ret_t mp_crypto_siphash_final(mp_crypto_siphash_t *ctx, uint8_t tag[MP_CRYPTO_SIPHASH_SIZE]);
	#ifdef MP_CRYPTO_SCA
		/**
		 * End the MAC into two shares. out0[i] ^ out1[i] is tag byte i.
		 * Both buffers are required, must not overlap each other, and must
		 * not overlap the context. This call does not recombine. FALSE and
		 * nothing is written when the context is dead or the generator has
		 * no entropy: the context is left as it is. FALSE and the context
		 * is wiped when it is not masked, either buffer is missing, or a
		 * buffer overlaps. On success the context is wiped and stays dead.
		 */
		mp_ret_t mp_crypto_siphash_final_shares(mp_crypto_siphash_t *ctx, uint8_t out0[MP_CRYPTO_SIPHASH_SIZE], uint8_t out1[MP_CRYPTO_SIPHASH_SIZE]);
	#endif
	/** Wipes the context and leaves it dead. Safe on a MAC already ended. NULL is ignored. */
	void mp_crypto_siphash_free(mp_crypto_siphash_t *ctx);
	/**
	 * One shot. FALSE, tag left untouched, when tag is missing, the key is
	 * rejected, data is missing for a non-zero size, or the masked path has
	 * no entropy.
	 */
	mp_ret_t mp_crypto_siphash(const void *key, unsigned int keylen, const void *data, unsigned int size, uint8_t tag[MP_CRYPTO_SIPHASH_SIZE]);

	/** @} */

#endif
#endif
