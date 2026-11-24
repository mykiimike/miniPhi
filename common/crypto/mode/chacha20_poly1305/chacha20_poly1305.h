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

#ifdef SUPPORT_COMMON_CRYPTO_MODE_CHACHA20_POLY1305

#ifndef _HAVE_MP_COMMON_CHACHA20_POLY1305_H
	#define _HAVE_MP_COMMON_CHACHA20_POLY1305_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonChacha20Poly1305 ChaCha20-Poly1305
	 * @ingroup mpCommon
	 * @brief ChaCha20-Poly1305 AEAD (RFC 8439)
	 *
	 * A (key, nonce) pair must never be repeated. This module does not
	 * mint nonces; the caller supplies 12 bytes and may fill them with
	 * mp_crypto_rng_bytes() when the build carries the RNG.
	 *
	 * Block 0 is the one-time Poly1305 key. Message blocks use counters
	 * 1 .. 2^32-1, 64 bytes each, so the plaintext limit is
	 * (2^32-1)*64 = 2^38-64 bytes. A longer length is refused before the
	 * buffer is read. The Poly1305 length words are 64-bit little-endian
	 * byte counts.
	 * @{
	 */

	/** key, 32 bytes */
	#define MP_CRYPTO_CHACHA20_POLY1305_KEY 32
	/** nonce, 12 bytes */
	#define MP_CRYPTO_CHACHA20_POLY1305_NONCE 12
	/** tag, 16 bytes */
	#define MP_CRYPTO_CHACHA20_POLY1305_TAG 16
	/** RFC 8439: (2^32-1) blocks of 64 bytes. One more byte would reuse block 0. */
	#define MP_CRYPTO_CHACHA20_POLY1305_MAX (((uint64_t)0xffffffffu) * 64u)

	/**
	 * @brief Encrypt and authenticate
	 *
	 * @param[in] key 32 bytes
	 * @param[in] nonce 12 bytes
	 * @param[in] aad Additional data, or NULL
	 * @param[in] aadlen AAD bytes (the length word is 64 bits)
	 * @param[in] pt Plaintext, or NULL
	 * @param[in] ptlen Plaintext bytes, at most MP_CRYPTO_CHACHA20_POLY1305_MAX
	 * @param[out] ct At least ptlen bytes
	 * @param[out] tag 16 bytes
	 * @return TRUE on success, FALSE when ptlen is over the limit or the
	 * cipher cannot start (no entropy under MP_CRYPTO_SCA)
	 */
	mp_ret_t mp_crypto_chacha20_poly1305_encrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		uint8_t *ct, uint8_t *tag);

	/**
	 * @brief Verify and decrypt
	 *
	 * @param[in] key 32 bytes
	 * @param[in] nonce 12 bytes
	 * @param[in] aad Additional data, or NULL
	 * @param[in] aadlen AAD bytes (the length word is 64 bits)
	 * @param[in] ct Ciphertext, or NULL
	 * @param[in] ctlen Ciphertext bytes, at most MP_CRYPTO_CHACHA20_POLY1305_MAX
	 * @param[in] tag 16 bytes
	 * @param[out] pt At least ctlen bytes (wiped on a tag mismatch)
	 * @return TRUE when the tag matches, FALSE otherwise. FALSE, and pt
	 * wiped when ctlen is not 0, when the cipher cannot start.
	 */
	mp_ret_t mp_crypto_chacha20_poly1305_decrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen,
		const void *tag,
		uint8_t *pt);

	/** @} */

#endif
#endif
