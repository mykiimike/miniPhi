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
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */
#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_CHACHA20

#ifndef _HAVE_MP_COMMON_CHACHA20_H
	#define _HAVE_MP_COMMON_CHACHA20_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonChacha20 ChaCha20
	 * @ingroup mpCommon
	 * @brief ChaCha20 stream cipher (RFC 8439)
	 * @{
	 */

	/** ChaCha20 keystream block (bytes) */
	#define MP_CRYPTO_CHACHA20_BLOCK 64

	/** ChaCha20 key (bytes) */
	#define MP_CRYPTO_CHACHA20_KEY 32

	/** ChaCha20 nonce (bytes), the RFC 8439 96-bit nonce */
	#define MP_CRYPTO_CHACHA20_NONCE 12

	typedef struct mp_crypto_chacha20_s mp_crypto_chacha20_t;

	/** ChaCha20 context, owned by the caller. A stream cipher: the
	 *  keystream is buffered so any length can be XORed.
	 *  With MP_CRYPTO_SCA the key and the buffered keystream are Boolean
	 *  shares. The keystream is recombined only while it is xored into
	 *  the caller's buffer. */
	struct mp_crypto_chacha20_s {
#ifdef MP_CRYPTO_SCA
		/** eight key words, each a Boolean share pair */
		uint32_t key[8][2];
#else
		/** 256-bit key */
		uint8_t key[MP_CRYPTO_CHACHA20_KEY];
#endif
		/** 96-bit nonce */
		uint8_t nonce[MP_CRYPTO_CHACHA20_NONCE];
		/** 32-bit block counter */
		uint32_t counter;
#ifdef MP_CRYPTO_SCA
		/** buffered keystream block, Boolean shares */
		uint32_t ks[16][2];
#else
		/** buffered keystream block */
		uint8_t ks[MP_CRYPTO_CHACHA20_BLOCK];
#endif
		/** bytes left in ks */
		unsigned int ksLeft;
		/** 1 once the block counter has been used at 2^32-1; the next block is refused */
		uint8_t stop;
#ifdef MP_CRYPTO_SCA
		/** 1 after init stored key shares. A failed init leaves this 0. */
		uint8_t ready;
#endif
	};

	/** FALSE when the key length is not 32. With MP_CRYPTO_SCA, also FALSE
	 *  when the mask generator has no entropy: the key is not stored. */
	mp_ret_t mp_crypto_chacha20_init(mp_crypto_chacha20_t *ctx, const void *key, unsigned int keylen);
	/** set the 96-bit nonce (call before the first update_block) */
	void mp_crypto_chacha20_set_nonce(mp_crypto_chacha20_t *ctx, const void *nonce, unsigned int noncelen);
	/** set the 32-bit block counter (1 for RFC 8439 data, 0 for the AEAD key block) */
	void mp_crypto_chacha20_set_counter(mp_crypto_chacha20_t *ctx, uint32_t counter);
	/** bytes written, or 0 when the 32-bit block counter would wrap or, with
	 *  MP_CRYPTO_SCA, when the mask generator has no entropy. out is then untouched */
	unsigned int mp_crypto_chacha20_update_block(mp_crypto_chacha20_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** bytes written, at most inlen; the same as update_block (stream cipher) */
	unsigned int mp_crypto_chacha20_update_block_inv(mp_crypto_chacha20_t *ctx, const void *in, unsigned int inlen, uint8_t *out);
	/** wipes the context; safe on a cipher already freed */
	void mp_crypto_chacha20_free(mp_crypto_chacha20_t *ctx);

	/** @} */

#endif
#endif
