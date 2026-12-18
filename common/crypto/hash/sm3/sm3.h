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

#ifdef SUPPORT_COMMON_CRYPTO_HASH_SM3

#ifndef _HAVE_MP_COMMON_SM3_H
	#define _HAVE_MP_COMMON_SM3_H

	#include <stddef.h>
	#include <stdint.h>
	#ifdef MP_CRYPTO_SCA
		#include <crypto/mask.h>
	#endif

	/**
	 * @defgroup mpCommonSm3
	 * @{
	 */

	#define MP_CRYPTO_SM3_SIZE 32
	#define MP_CRYPTO_SM3_BLOCK 64
	/** largest message, in bytes, whose bit length fits the 64-bit SM3 field */
	#define MP_CRYPTO_SM3_MAX_BYTES ((uint64_t)0x1fffffffffffffffULL)

	typedef struct mp_crypto_sm3_s mp_crypto_sm3_t;

	#ifdef MP_CRYPTO_SCA
		/**
		 * Boolean shares of one SM3. h[0][i] ^ h[1][i] is chaining word i.
		 * buf[0][j] ^ buf[1][j] is pending byte j. len and pos are public.
		 * mp_crypto_sm3_mask_init leaves the IV as (word, 0). Refresh, or
		 * absorb under the same generator, before storing the state.
		 * The caller owns the generator. A FALSE return writes nothing and
		 * leaves this struct as it was.
		 */
		typedef struct mp_crypto_sm3_mask_s {
			uint32_t h[2][8];
			uint8_t buf[2][MP_CRYPTO_SM3_BLOCK];
			uint64_t len;
			unsigned int pos;
		} mp_crypto_sm3_mask_t;
	#endif

	/**
	 * Software SM3 (GB/T 32905-2016). The caller owns the context.
	 * init/update/final/the one-shot are public input. Under MP_CRYPTO_SCA
	 * a secret message uses init_secret, update_secret or update_shares.
	 * final() of a secret context recombines. final_shares() does not.
	 */
	struct mp_crypto_sm3_s {
		uint32_t state[8];
		/** bytes hashed so far, not counting a masked context (that length is mask.len) */
		uint64_t length;
		uint8_t block[MP_CRYPTO_SM3_BLOCK];
		uint8_t used;
		/**
		 * 1 after a rejected secret start, a length that does not fit, or a
		 * finished digest. Later calls return FALSE and write nothing.
		 * mp_crypto_sm3_init() clears it.
		 */
		uint8_t dead;
	#ifdef MP_CRYPTO_SCA
		/** 1 when mask holds the digest */
		uint8_t masked;
		mp_crypto_sm3_mask_t mask;
	#endif
	};

	/**
	 * Public digest. FALSE, nothing written, when ctx is NULL.
	 * Clears dead. Does not draw a mask.
	 */
	mp_ret_t mp_crypto_sm3_init(mp_crypto_sm3_t *ctx);
	/**
	 * FALSE, context unchanged, when ctx is dead, data is NULL and size is
	 * not 0, or data overlaps the context. TRUE on a zero size. A length
	 * past MP_CRYPTO_SM3_MAX_BYTES wipes the context, marks it dead, and
	 * returns FALSE. The bytes are public. A secret message uses
	 * mp_crypto_sm3_update_secret().
	 */
	mp_ret_t mp_crypto_sm3_update(mp_crypto_sm3_t *ctx, const void *data, unsigned int size);
	/**
	 * FALSE, digest untouched and the context still usable, when ctx is
	 * dead, digest is NULL, or digest overlaps the context. On success the
	 * context is wiped and stays dead. A masked context is recombined here
	 * because this buffer is the digest handed back to the caller. No
	 * entropy on that path returns FALSE and leaves the context as it is.
	 */
	mp_ret_t mp_crypto_sm3_final(mp_crypto_sm3_t *ctx, uint8_t digest[MP_CRYPTO_SM3_SIZE]);
	/**
	 * One public shot. FALSE, digest untouched, when digest is missing or
	 * data is missing for a non-zero size. update() refuses a running total
	 * past MP_CRYPTO_SM3_MAX_BYTES; one unsigned int cannot reach it.
	 */
	mp_ret_t mp_crypto_sm3(const void *data, unsigned int size, uint8_t digest[MP_CRYPTO_SM3_SIZE]);

	#ifdef MP_CRYPTO_SCA
		/**
		 * Unkeyed digest whose chaining value is shared from the start.
		 * The domain matches mp_crypto_sm3_init(). FALSE, context wiped and
		 * dead, when ctx is NULL or the generator has no entropy. There is
		 * no plain fallback.
		 */
		mp_ret_t mp_crypto_sm3_init_secret(mp_crypto_sm3_t *ctx);
		/**
		 * Secret message bytes on a masked context. Masked inside; data is
		 * not modified. FALSE, context unchanged, when the generator has no
		 * entropy or data overlaps the context. FALSE and the context is
		 * wiped when it is not masked or data is missing for a non-zero size.
		 */
		mp_ret_t mp_crypto_sm3_update_secret(mp_crypto_sm3_t *ctx, const void *data, unsigned int size);
		/**
		 * Both shares of a message on a masked context. in0 and in1 are
		 * required when size is not 0. FALSE, context unchanged, when the
		 * generator has no entropy or a share overlaps the context. FALSE
		 * and the context is wiped when it is not masked or a share pointer
		 * is missing. A missing half is not treated as a raw message.
		 */
		mp_ret_t mp_crypto_sm3_update_shares(mp_crypto_sm3_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size);
		/**
		 * End a masked digest into two shares. out0[i] ^ out1[i] is digest
		 * byte i. Both buffers are required and must not overlap; this call
		 * does not recombine. FALSE and nothing is written when the context
		 * is dead, the generator has no entropy, or either buffer overlaps
		 * the context: the context is left as it is. FALSE and the context
		 * is wiped when it is not masked, either buffer is missing, or the
		 * buffers overlap. On success the context is wiped and stays dead.
		 */
		mp_ret_t mp_crypto_sm3_final_shares(mp_crypto_sm3_t *ctx, uint8_t out0[MP_CRYPTO_SM3_SIZE], uint8_t out1[MP_CRYPTO_SM3_SIZE]);
		/**
		 * One shot of a secret message into two shares. Owns the generator.
		 * FALSE, outputs untouched, on a missing buffer, overlapping outputs,
		 * a missing message pointer, or no entropy. A running total past
		 * MP_CRYPTO_SM3_MAX_BYTES fails closed inside the update.
		 */
		mp_ret_t mp_crypto_sm3_secret(const void *data, unsigned int size, uint8_t out0[MP_CRYPTO_SM3_SIZE], uint8_t out1[MP_CRYPTO_SM3_SIZE]);

		/** Public IV as (word, 0). FALSE when ctx is NULL. */
		mp_ret_t mp_crypto_sm3_mask_init(mp_crypto_sm3_mask_t *ctx);
		/**
		 * Fresh shares of the chaining value and of the pending bytes.
		 * Call this before using a state that outlived the generator that
		 * produced it. FALSE when ctx or rng is NULL.
		 */
		mp_ret_t mp_crypto_sm3_mask_refresh(mp_crypto_sm3_mask_t *ctx, mp_crypto_mask_rng_t *rng);
		/**
		 * Absorb shares. in1 NULL means the bytes are public and enter as
		 * (byte, 0). FALSE, context unchanged, when a pointer is missing,
		 * a buffer overlaps the context, or the length would not fit.
		 * rng is the caller's generator and must already be started.
		 */
		mp_ret_t mp_crypto_sm3_mask_update(mp_crypto_sm3_mask_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len);
		/**
		 * 32 bytes as two shares, then the context is wiped. FALSE and
		 * nothing is written when a buffer is missing, the buffers overlap,
		 * or either buffer overlaps the context.
		 */
		mp_ret_t mp_crypto_sm3_mask_final(mp_crypto_sm3_mask_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t out0[MP_CRYPTO_SM3_SIZE], uint8_t out1[MP_CRYPTO_SM3_SIZE]);
	#endif

	/** @} */

#endif
#endif
