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
#ifdef SUPPORT_COMMON_CRYPTO_MAC_KMAC

#ifndef _HAVE_MP_COMMON_KMAC_H
	#define _HAVE_MP_COMMON_KMAC_H

	#include <stdint.h>
	#include <crypto/shake.h>
	#ifdef MP_CRYPTO_SCA
		#include <crypto/mask.h>
	#endif

	/**
	 * @defgroup mpCommonKmac KMAC
	 * @ingroup mpCommon
	 * @brief NIST SP 800-185 KMAC128, KMAC256 and the XOF variants
	 * @{
	 */

	/** Default KMAC128 tag used by the generic MAC dispatch, 32 bytes */
	#define MP_CRYPTO_KMAC128_SIZE 32

	/** Default KMAC256 tag used by the generic MAC dispatch, 64 bytes */
	#define MP_CRYPTO_KMAC256_SIZE 64

	/** cSHAKE128 / KMAC128 rate, 168 bytes */
	#define MP_CRYPTO_KMAC128_RATE 168

	/** cSHAKE256 / KMAC256 rate, 136 bytes */
	#define MP_CRYPTO_KMAC256_RATE 136

	typedef struct mp_crypto_kmac_s mp_crypto_kmac_t;

	/**
	 * Caller-owned KMAC context. Nothing is allocated.
	 * live is 1 after a successful init. After final or free the context
	 * is wiped and live is 0. A dead context accepts no further input.
	 *
	 * Under MP_CRYPTO_SCA the sponge stays two Boolean shares.
	 */
	struct mp_crypto_kmac_s {
		/** 1 when update and final may run */
		uint8_t live;
		/** 1 for KMACXOF: final encodes output length 0 */
		uint8_t xof;
		/** sponge rate in bytes, 168 or 136 */
		uint8_t rate;
	#ifdef MP_CRYPTO_SCA
		/** 1 when the shares hold the state */
		uint8_t masked;
		/** masked Keccak sponge */
		mp_crypto_mask_keccak_t mk;
	#else
		/** plain Keccak sponge */
		mp_crypto_keccak_t k;
	#endif
	};

	/**
	 * FALSE, context wiped, when ctx is NULL, key is NULL, keylen is 0,
	 * or S is NULL with a non-zero slen. An empty S is valid.
	 * Under MP_CRYPTO_SCA FALSE and the context wiped when the mask
	 * generator has no entropy. There is no plain fallback.
	 */
	mp_ret_t mp_crypto_kmac128_init(mp_crypto_kmac_t *ctx, const void *key, unsigned int keylen, const void *S, unsigned int slen);
	mp_ret_t mp_crypto_kmac256_init(mp_crypto_kmac_t *ctx, const void *key, unsigned int keylen, const void *S, unsigned int slen);
	mp_ret_t mp_crypto_kmacxof128_init(mp_crypto_kmac_t *ctx, const void *key, unsigned int keylen, const void *S, unsigned int slen);
	mp_ret_t mp_crypto_kmacxof256_init(mp_crypto_kmac_t *ctx, const void *key, unsigned int keylen, const void *S, unsigned int slen);
	/**
	 * Absorb public message bytes. Does nothing on a context that is not
	 * live. A missing data pointer with a non-zero size wipes the context.
	 * Under MP_CRYPTO_SCA a missing generator wipes the context so final
	 * writes no tag.
	 */
	void mp_crypto_kmac_update(mp_crypto_kmac_t *ctx, const void *data, unsigned int size);
	/**
	 * Writes taglen bytes and returns taglen. 0 and nothing written when
	 * the context is not live, tag is NULL, taglen is 0, or tag overlaps
	 * the context. Under MP_CRYPTO_SCA 0 and nothing written when the
	 * generator has no entropy. The context is wiped afterwards except
	 * when tag is missing or overlaps.
	 */
	unsigned int mp_crypto_kmac_final(mp_crypto_kmac_t *ctx, uint8_t *tag, unsigned int taglen);
	#ifdef MP_CRYPTO_SCA
		/**
		 * End the MAC into two shares. out0[i] ^ out1[i] is tag byte i.
		 * Both buffers are required, must not overlap each other, and must
		 * not overlap the context. This call does not recombine. 0 and
		 * nothing written on the same failures as final().
		 */
		unsigned int mp_crypto_kmac_final_shares(mp_crypto_kmac_t *ctx, uint8_t *out0, uint8_t *out1, unsigned int taglen);
	#endif
	/** Wipes a context that will not reach mp_crypto_kmac_final(). NULL is ignored. */
	void mp_crypto_kmac_free(mp_crypto_kmac_t *ctx);
	/**
	 * One shot. 0, tag left untouched, when the key is rejected, S is
	 * missing for a non-zero slen, data is missing for a non-zero size,
	 * tag is missing, taglen is 0, or the masked path has no entropy.
	 */
	unsigned int mp_crypto_kmac128(const void *key, unsigned int keylen, const void *data, unsigned int size, const void *S, unsigned int slen, uint8_t *tag, unsigned int taglen);
	unsigned int mp_crypto_kmac256(const void *key, unsigned int keylen, const void *data, unsigned int size, const void *S, unsigned int slen, uint8_t *tag, unsigned int taglen);
	unsigned int mp_crypto_kmacxof128(const void *key, unsigned int keylen, const void *data, unsigned int size, const void *S, unsigned int slen, uint8_t *tag, unsigned int taglen);
	unsigned int mp_crypto_kmacxof256(const void *key, unsigned int keylen, const void *data, unsigned int size, const void *S, unsigned int slen, uint8_t *tag, unsigned int taglen);

	/** @} */

#endif
#endif
