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
#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_MODE_ISAP

#ifndef _HAVE_MP_COMMON_CRYPTO_ISAP_H
	#define _HAVE_MP_COMMON_CRYPTO_ISAP_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonIsap ISAP
	 * @ingroup mpCommon
	 * @brief ISAP v2.0 authenticated encryption (NIST LWC finalist)
	 *
	 * Primary recommendation ISAP-A-128a: Ascon-p, 16-byte key, 16-byte nonce,
	 * 16-byte tag, hash rate 8 bytes, re-keying rate 1 bit, rounds
	 * sH=12, sB=1, sE=6, sK=12. ISAP-A-128 is the same mode with
	 * sB=sE=sK=12. The Ascon state is big-endian on the wire, as in the
	 * ISAP specification. This is not Ascon-AEAD128.
	 *
	 * The published values are the ciphertext and the 16-byte tag.
	 * Decryption writes plaintext only after the tag matches; a mismatch
	 * leaves pt untouched. Input buffers must stay unchanged throughout
	 * the call. Exact plaintext/ciphertext in-place operation is supported.
	 * Otherwise output buffers must not overlap input buffers or each other.
	 *
	 * The caller keeps the nonce unique per key. This module does not mint
	 * nonces.
	 *
	 * With MP_CRYPTO_SCA the long-term key and the secret state stay
	 * Boolean shares through mp_crypto_ascon_permute_shares. A seal opens
	 * the ciphertext and the tag. Verification opens the accept bit.
	 * Plaintext is opened only on the second pass, after the tag matches.
	 * A missing mask generator fails the call and writes nothing.
	 * @{
	 */

	/** key */
	#define MP_CRYPTO_ISAP_KEY 16u
	/** nonce */
	#define MP_CRYPTO_ISAP_NONCE 16u
	/** tag */
	#define MP_CRYPTO_ISAP_TAG 16u
	/** hash and encryption rate, bytes */
	#define MP_CRYPTO_ISAP_RATE 8u
	/** ISAP-A-128a rounds */
	#define MP_CRYPTO_ISAP_A128A_SH 12u
	#define MP_CRYPTO_ISAP_A128A_SB 1u
	#define MP_CRYPTO_ISAP_A128A_SE 6u
	#define MP_CRYPTO_ISAP_A128A_SK 12u
	/** ISAP-A-128 rounds */
	#define MP_CRYPTO_ISAP_A128_SH 12u
	#define MP_CRYPTO_ISAP_A128_SB 12u
	#define MP_CRYPTO_ISAP_A128_SE 12u
	#define MP_CRYPTO_ISAP_A128_SK 12u

	/**
	 * @brief Encrypt with ISAP-A-128a
	 * @param[in] key 16 bytes
	 * @param[in] keylen Must be 16
	 * @param[in] nonce 16 bytes
	 * @param[in] noncelen Must be 16
	 * @param[in] aad Associated data, or NULL when aadlen is 0
	 * @param[in] aadlen Bytes
	 * @param[in] pt Plaintext, or NULL when ptlen is 0
	 * @param[in] ptlen Bytes
	 * @param[out] ct Ciphertext, ptlen bytes, or NULL when ptlen is 0. May be pt.
	 * @param[out] tag 16-byte tag
	 * @param[in] taglen Must be 16
	 * @return TRUE, or FALSE. A rejected argument or a missing mask generator
	 * leaves ct and tag untouched. A failure after some ciphertext bytes were
	 * stored wipes those bytes and does not write tag.
	 */
	mp_ret_t mp_crypto_isap_aead_encrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		uint8_t *ct, uint8_t *tag, unsigned int taglen);

	/**
	 * @brief Decrypt with ISAP-A-128a
	 *
	 * pt is written only when the tag matches. A mismatch, a rejected argument
	 * or a missing mask generator leaves pt untouched. A failure of the second
	 * pass after some plaintext bytes were stored wipes those bytes.
	 */
	mp_ret_t mp_crypto_isap_aead_decrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen,
		const void *tag, unsigned int taglen,
		uint8_t *pt);

	/** Encrypt with ISAP-A-128. Same argument rules as ISAP-A-128a. */
	mp_ret_t mp_crypto_isap_a128_encrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		uint8_t *ct, uint8_t *tag, unsigned int taglen);

	/** Decrypt with ISAP-A-128. Same output rule as ISAP-A-128a. */
	mp_ret_t mp_crypto_isap_a128_decrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen,
		const void *tag, unsigned int taglen,
		uint8_t *pt);

	/** @} */

#endif
#endif
