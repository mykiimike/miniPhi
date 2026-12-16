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

/* Calls between the OTA sources. Not a firmware include. */

#ifndef _HAVE_OTA_PORT_H
	#define _HAVE_OTA_PORT_H

	#include "suite.h"

	/**
	 * Digest of the ciphertext. SHA-256 or SHA-384 in the first bytes of
	 * out; the rest of the 64-byte field is zero.
	 */
	mp_ret_t mp_ota_digest(const void *data, unsigned int len, uint8_t out[MP_OTA_DIGEST_LEN]);

	/** Classical key pair. LMS priv is an mp_crypto_lms_priv_t. */
	mp_ret_t mp_ota_sign_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);
	/** Second key pair. TRUE, writing nothing, when the suite has none. */
	mp_ret_t mp_ota_pq_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub);

	/**
	 * Sign the header. LMS priv is mutable and must already carry persist.
	 * @return TRUE when MP_OTA_SIGN_SIG bytes were written.
	 */
	mp_ret_t mp_ota_sign(void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/** @return YES when sig is a signature by pub on msg. */
	mp_bool_t mp_ota_sign_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

	/** Second signature. TRUE, writing nothing, when the suite has none. */
	mp_ret_t mp_ota_pq_sign(void *priv, const void *msg, unsigned int len, uint8_t *sig);
	/** Second check. YES when the suite has no second signature. */
	mp_bool_t mp_ota_pq_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

	/**
	 * Encrypt pt and write the tag. key is at least MP_OTA_CIPHER_KEY bytes.
	 * nonce is 12 bytes. aad is the header with digest and tag cleared.
	 */
	mp_ret_t mp_ota_aead_encrypt(const void *key, const void *nonce,
		const void *aad, unsigned int aadlen,
		const void *pt, unsigned int ptlen,
		uint8_t *ct, uint8_t *tag);

	/**
	 * Check the tag, then decrypt. On failure pt is wiped when ptlen is not 0.
	 */
	mp_ret_t mp_ota_aead_decrypt(const void *key, const void *nonce,
		const void *aad, unsigned int aadlen,
		const void *ct, unsigned int ctlen,
		const void *tag, uint8_t *pt);

#endif
