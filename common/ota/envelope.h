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

#ifndef _HAVE_OTA_ENVELOPE_H
	#define _HAVE_OTA_ENVELOPE_H

	#include "suite.h"

	/**
	 * What mp_ota_seal writes into an envelope.
	 * priv is the classical private key. For LMS it is an
	 * mp_crypto_lms_priv_t and sign burns a leaf through its persist callback.
	 * pq_priv is NULL when the suite has no second signature.
	 * key is the cipher key, at least MP_OTA_CIPHER_KEY bytes; the trust file
	 * keeps 32 and AES-128 uses the first 16.
	 * nonce is 12 bytes and must not be reused with key.
	 * mcu and board NULL mean the compiled names.
	 */
	typedef struct {
		const void *payload;
		uint32_t payload_size;
		uint16_t kind;
		uint32_t origin;
		uint32_t entry;
		const char *mcu;
		const char *board;
		uint8_t sig_key_id;
		uint8_t cipher_key_id;
		void *priv;
		void *pq_priv;
		const void *key;
		const uint8_t *nonce;
	} mp_ota_seal_in_t;

	/**
	 * Build an envelope in out.
	 * The signature covers the 256 header bytes after the digest and the tag
	 * are filled. The AEAD associated data is that header with both cleared.
	 * @param in Plaintext and keys.
	 * @param out Buffer of at least 256 + signature + payload bytes.
	 * @param outcap Bytes available at out.
	 * @param outlen Set to the envelope length.
	 * @param why Set to a short reason on failure. May be NULL.
	 * @return TRUE when out holds a complete envelope.
	 */
	mp_ret_t mp_ota_seal(const mp_ota_seal_in_t *in, void *out, unsigned int outcap, unsigned int *outlen, const char **why);

	/**
	 * File length of an envelope with this payload.
	 * @param payload_size Plaintext bytes.
	 * @param total Set to 256 + signature + payload.
	 * @return FALSE when the sum does not fit in 32 bits.
	 */
	mp_ret_t mp_ota_sealed_size(uint32_t payload_size, uint32_t *total);

#endif
