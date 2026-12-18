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

#ifdef SUPPORT_COMMON_CRYPTO_MODE_ASCON

#ifndef _HAVE_MP_COMMON_CRYPTO_ASCON_AEAD_H
	#define _HAVE_MP_COMMON_CRYPTO_ASCON_AEAD_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonAsconAead Ascon-AEAD128
	 * @ingroup mpCommon
	 * @brief Ascon-AEAD128 (NIST SP 800-232 section 4)
	 *
	 * Parameter set: 16-byte key, 16-byte nonce, rate 16 bytes, tag 16 bytes,
	 * IV 0x00001000808c0001, Ascon-p[12] then Ascon-p[8], little-endian.
	 * This is not Ascon-128 from the CAESAR submission (that rate was 8 bytes
	 * and the IV was big-endian).
	 *
	 * The published values are the ciphertext and the tag. taglen is the
	 * leftmost 4 to 16 bytes of the 16-byte tag (section 4.2.1). The length
	 * is an explicit argument. Decryption does not write plaintext unless
	 * that tag matches; a mismatch leaves pt untouched.
	 * Input buffers must stay unchanged throughout the call. Exact
	 * plaintext/ciphertext in-place operation is supported. Otherwise
	 * output buffers must not overlap input buffers or each other.
	 *
	 * Nonce masking (section 4.2.2) is mp_crypto_ascon_aead128_nmask_*.
	 * It takes a second 16-byte key. It is not implied by a 32-byte key on
	 * the primary calls. The masked nonce is not returned. That option drops
	 * context-commitment security.
	 *
	 * A call with more than 2^54 bytes of associated data or plaintext is
	 * refused. SP 800-232 also limits the total data under one key, including
	 * the nonce, to 2^54 bytes, and requires a unique nonce per key. This
	 * module does not count across calls and does not mint nonces.
	 *
	 * With MP_CRYPTO_SCA the key, the nonce-mask key, the plaintext input
	 * and the state are Boolean shares. The nonce and associated data
	 * are public. A seal opens only the ciphertext and requested tag bytes.
	 * Verification opens the accept bit. Plaintext is opened on a second
	 * pass, after that bit accepts. A missing mask generator fails the call
	 * and writes nothing.
	 * @{
	 */

	/** key */
	#define MP_CRYPTO_ASCON_AEAD128_KEY 16u
	/** nonce */
	#define MP_CRYPTO_ASCON_AEAD128_NONCE 16u
	/** full tag */
	#define MP_CRYPTO_ASCON_AEAD128_TAG 16u
	/** shortest truncated tag, bytes (32 bits, SP 800-232 R4) */
	#define MP_CRYPTO_ASCON_AEAD128_TAG_MIN 4u
	/** rate, bytes */
	#define MP_CRYPTO_ASCON_AEAD128_RATE 16u
	/** initial value, Table 14 */
	#define MP_CRYPTO_ASCON_AEAD128_IV UINT64_C(0x00001000808c0001)
	/** init and final rounds */
	#define MP_CRYPTO_ASCON_AEAD128_PA 12u
	/** associated-data and plaintext rounds */
	#define MP_CRYPTO_ASCON_AEAD128_PB 8u
	/** one call may not exceed this many bytes of AD or of plaintext */
	#define MP_CRYPTO_ASCON_AEAD128_MAX (UINT64_C(1) << 54)

	/**
	 * @brief Encrypt
	 * @param[in] key 16 bytes
	 * @param[in] keylen Must be 16. 32 is not nonce masking.
	 * @param[in] nonce 16 bytes
	 * @param[in] noncelen Must be 16
	 * @param[in] aad Associated data, or NULL when aadlen is 0
	 * @param[in] aadlen Bytes, at most MP_CRYPTO_ASCON_AEAD128_MAX
	 * @param[in] pt Plaintext, or NULL when ptlen is 0
	 * @param[in] ptlen Bytes, at most MP_CRYPTO_ASCON_AEAD128_MAX
	 * @param[out] ct Ciphertext, ptlen bytes, or NULL when ptlen is 0. May be pt.
	 * @param[out] tag Leftmost taglen bytes of the tag
	 * @param[in] taglen 4 to 16
	 * @return TRUE, or FALSE. A rejected argument or a missing mask generator
	 * leaves ct and tag untouched. A failure after some ciphertext bytes were
	 * stored wipes those bytes and does not write tag.
	 */
	mp_ret_t mp_crypto_ascon_aead128_encrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		uint8_t *ct, uint8_t *tag, unsigned int taglen);

	/**
	 * @brief Decrypt
	 *
	 * pt is written only when the tag matches. A mismatch, a rejected argument
	 * or a missing mask generator leaves pt untouched. A failure of the second
	 * pass after some plaintext bytes were stored wipes those bytes.
	 */
	mp_ret_t mp_crypto_ascon_aead128_decrypt(const void *key, unsigned int keylen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen,
		const void *tag, unsigned int taglen,
		uint8_t *pt);

	/**
	 * @brief Encrypt with nonce masking (SP 800-232 section 4.2.2)
	 *
	 * The nonce used inside is nonce xor nmask. nmask is a second 16-byte
	 * secret, not a longer primary key. keylen and nmasklen must both be 16.
	 */
	mp_ret_t mp_crypto_ascon_aead128_nmask_encrypt(const void *key, unsigned int keylen,
		const void *nmask, unsigned int nmasklen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *pt, uint64_t ptlen,
		uint8_t *ct, uint8_t *tag, unsigned int taglen);

	/** Decrypt with nonce masking. Same output rule as the primary decrypt. */
	mp_ret_t mp_crypto_ascon_aead128_nmask_decrypt(const void *key, unsigned int keylen,
		const void *nmask, unsigned int nmasklen,
		const void *nonce, unsigned int noncelen,
		const void *aad, uint64_t aadlen,
		const void *ct, uint64_t ctlen,
		const void *tag, unsigned int taglen,
		uint8_t *pt);

	/** @} */

#endif
#endif
