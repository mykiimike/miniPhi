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

#ifndef _HAVE_OTA_H
	#define _HAVE_OTA_H

	#include "envelope.h"

	/** Fields a successful check reports. Pointers are not kept. */
	typedef struct {
		uint16_t kind;
		uint32_t version;
		uint32_t origin;
		uint32_t entry;
		uint32_t payload_size;
		uint8_t sig_key_id;
		uint8_t cipher_key_id;
	} mp_ota_info_t;

	/**
	 * Check an envelope in memory and decrypt its payload.
	 * No flash and no kernel pointer: the caller owns every buffer.
	 * The digest and both signatures are checked before any plaintext is
	 * released. plain is wiped on failure.
	 * @param image Envelope bytes.
	 * @param imagelen Length of image. Must be exactly 256 + signature + payload.
	 * @param pub Classical public key.
	 * @param publen Length of pub. Must be the compiled public-key size.
	 * @param pq Second public key, or NULL when the suite has no second signature.
	 * @param pqlen Length of pq.
	 * @param key Cipher key. At least MP_OTA_CIPHER_KEY bytes.
	 * @param keylen Length of key.
	 * @param plain Buffer for the payload.
	 * @param plaincap Bytes available at plain.
	 * @param info Filled on success. May be NULL.
	 * @param why Set to a short reason on failure. May be NULL.
	 * @return TRUE when plain holds the payload.
	 */
	mp_ret_t mp_ota_check(const void *image, unsigned int imagelen,
		const void *pub, unsigned int publen,
		const void *pq, unsigned int pqlen,
		const void *key, unsigned int keylen,
		void *plain, unsigned int plaincap,
		mp_ota_info_t *info, const char **why);

#endif
