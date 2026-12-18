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
#ifdef SUPPORT_COMMON_CRYPTO_MAC_CMAC

#ifndef _HAVE_MP_COMMON_CMAC_H
	#define _HAVE_MP_COMMON_CMAC_H

	#include <stdint.h>
	#include <crypto/aes.h>
	#ifdef MP_CRYPTO_SCA
		#include <crypto/mask.h>
	#endif

	/**
	 * @defgroup mpCommonCmac AES-CMAC
	 * @ingroup mpCommon
	 * @brief AES-CMAC (NIST SP 800-38B, RFC 4493), 16-byte tag
	 * @{
	 */

	/** AES-CMAC tag, 16 bytes */
	#define MP_CRYPTO_CMAC_SIZE 16

	/** AES-CMAC block, 16 bytes */
	#define MP_CRYPTO_CMAC_BLOCK 16

	typedef struct mp_crypto_cmac_s mp_crypto_cmac_t;

	/**
	 * Caller-owned AES-CMAC context. Nothing is allocated.
	 * live is 1 after a successful init. After final or free the context
	 * is wiped and live is 0. A dead context accepts no further input.
	 *
	 * Under MP_CRYPTO_SCA the CBC state and the subkeys K1 and K2 stay
	 * two Boolean shares. The plain x, k1 and k2 arrays hold share 0.
	 */
	struct mp_crypto_cmac_s {
		/** AES schedule of the caller key */
		mp_crypto_aes_t aes;
		/** CBC chaining value. Under MP_CRYPTO_SCA this is share 0. */
		uint8_t x[MP_CRYPTO_CMAC_BLOCK];
		/** subkey K1. Under MP_CRYPTO_SCA this is share 0. */
		uint8_t k1[MP_CRYPTO_CMAC_BLOCK];
		/** subkey K2. Under MP_CRYPTO_SCA this is share 0. */
		uint8_t k2[MP_CRYPTO_CMAC_BLOCK];
		/** pending public message bytes, 0..16 */
		uint8_t buf[MP_CRYPTO_CMAC_BLOCK];
		/** bytes in buf */
		uint8_t used;
		/** 1 when update and final may run */
		uint8_t live;
	#ifdef MP_CRYPTO_SCA
		/** 1 when the shares hold the state */
		uint8_t masked;
		/** share 1 of the CBC chaining value */
		uint8_t x1[MP_CRYPTO_CMAC_BLOCK];
		/** share 1 of K1 */
		uint8_t k11[MP_CRYPTO_CMAC_BLOCK];
		/** share 1 of K2 */
		uint8_t k21[MP_CRYPTO_CMAC_BLOCK];
	#endif
	};

	/**
	 * FALSE, context wiped, when ctx is NULL, key is NULL, or keylen is
	 * not 16, 24 or 32 (the lengths mp_crypto_aes_init accepts).
	 * Under MP_CRYPTO_SCA FALSE and the context wiped when the mask
	 * generator has no entropy. There is no plain fallback.
	 */
	mp_ret_t mp_crypto_cmac_init(mp_crypto_cmac_t *ctx, const void *key, unsigned int keylen);
	/**
	 * Absorb public message bytes. Does nothing on a context that is not
	 * live. A missing data pointer with a non-zero size wipes the context.
	 * Under MP_CRYPTO_SCA a missing generator wipes the context so final
	 * writes no tag.
	 */
	void mp_crypto_cmac_update(mp_crypto_cmac_t *ctx, const void *data, unsigned int size);
	/**
	 * Writes the 16-byte tag and returns 16. 0 and nothing written when
	 * the context is not live, tag is NULL, or tag overlaps the context.
	 * Under MP_CRYPTO_SCA 0 and nothing written when the generator has
	 * no entropy. The context is wiped afterwards except when tag is
	 * missing or overlaps.
	 */
	unsigned int mp_crypto_cmac_final(mp_crypto_cmac_t *ctx, uint8_t *tag);
	/** Wipes a context that will not reach mp_crypto_cmac_final(). NULL is ignored. */
	void mp_crypto_cmac_free(mp_crypto_cmac_t *ctx);
	/**
	 * One shot. 0, tag left untouched, when the key is rejected, data is
	 * missing for a non-zero size, tag is missing, or the masked path has
	 * no entropy.
	 */
	unsigned int mp_crypto_cmac(const void *key, unsigned int keylen, const void *data, unsigned int size, uint8_t *tag);

	/** @} */

#endif
#endif
