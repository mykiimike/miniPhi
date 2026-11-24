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

#ifdef SUPPORT_COMMON_CRYPTO_MODE_CCM

#ifndef _HAVE_MP_COMMON_CCM_H
	#define _HAVE_MP_COMMON_CCM_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonCcm CCM
	 * @ingroup mpCommon
	 * @brief AES-CCM AEAD (RFC 3610 / NIST SP 800-38C)
	 *
	 * A (key, nonce) pair must never be repeated. This module does not
	 * mint nonces; the caller supplies 7..13 bytes and may fill them with
	 * mp_crypto_rng_bytes() when the build carries the RNG.
	 *
	 * The payload length must fit in L = 15-nlen octets (L is 2..8). A
	 * longer value is refused before the buffer is read. Associated data
	 * uses the two-octet length form only, so aadlen must be below
	 * 0xFF00 (65280). Longer AAD is refused, not truncated.
	 *
	 * The CBC-MAC covers the plaintext. open() CTR-decrypts into a
	 * 16-byte scratch for that MAC and writes the output only after the
	 * tag matches. A mismatch zeros the output (the plaintext was not
	 * stored there first); so does a failure during that computation or
	 * the second pass. Rejected arguments leave the output untouched.
	 * When the output aliases the ciphertext, a mismatch zeros it too.
	 * @{
	 */

	/** largest tag CCM writes, 16 bytes */
	#define MP_CRYPTO_CCM_TAG_MAX 16

	/** two-octet AAD length form: aadlen must be strictly below this */
	#define MP_CRYPTO_CCM_AAD_MAX 0xFF00u

	/**
	 * @brief Encrypt and authenticate
	 *
	 * @param[in] aes AES cipher started with the key (mp_crypto_cipher_init)
	 * @param[in] nonce 7..13 bytes, unique for this key. Not generated here.
	 * @param[in] nlen Nonce bytes
	 * @param[in] aad Additional data, or NULL
	 * @param[in] aadlen AAD bytes, below MP_CRYPTO_CCM_AAD_MAX
	 * @param[in] pt Plaintext, or NULL
	 * @param[in] ptlen Plaintext bytes; must fit in L = 15-nlen octets
	 * @param[out] ct At least ptlen bytes
	 * @param[out] tag T bytes
	 * @param[in] T Tag size, one of 4,6,8,10,12,14,16
	 * @return TRUE on success, FALSE when a length does not fit
	 */
	mp_ret_t mp_crypto_ccm_seal(mp_crypto_cipher_t *aes,
		const void *nonce, unsigned int nlen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		uint8_t *ct, uint8_t *tag, unsigned int T);

	/**
	 * @brief Verify and decrypt
	 *
	 * The MAC is over the plaintext. Pass 1 CTR-decrypts into a 16-byte
	 * scratch and does not write pt (so pt may alias ct). Pass 2 writes
	 * pt only when the tag matches. A mismatch zeros pt. A failure while
	 * computing the tag, or while pass 2 is writing, also zeros pt.
	 * Rejected arguments, including a length that does not fit, return
	 * FALSE before the buffers are read.
	 *
	 * @param[in] aes AES cipher started with the key
	 * @param[in] nonce 7..13 bytes, unique for this key. Not generated here.
	 * @param[in] nlen Nonce bytes
	 * @param[in] aad Additional data, or NULL
	 * @param[in] aadlen AAD bytes, below MP_CRYPTO_CCM_AAD_MAX
	 * @param[in] ct Ciphertext, or NULL
	 * @param[in] ctlen Ciphertext bytes; must fit in L = 15-nlen octets
	 * @param[in] tag T bytes
	 * @param[in] T Tag size
	 * @param[out] pt At least ctlen bytes. Plaintext only if the tag
	 * matches; zeroed on a mismatch or a failed tag computation.
	 * @return TRUE when the tag matches, FALSE otherwise
	 */
	mp_ret_t mp_crypto_ccm_open(mp_crypto_cipher_t *aes,
		const void *nonce, unsigned int nlen,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen,
		const void *tag, unsigned int T,
		uint8_t *pt);

	/** @} */

#endif
#endif
