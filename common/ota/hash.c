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

#include "need.h"
#include <mp.h>

#ifdef SUPPORT_COMMON_OTA

#include "port.h"

#if MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
	#include <crypto/sha384.h>
#else
	#include <crypto/sha256.h>
#endif

mp_ret_t mp_ota_digest(const void *data, unsigned int len, uint8_t out[MP_OTA_DIGEST_LEN]) {
	static const uint8_t empty = 0;

	if(!out)
		return(FALSE);
	if(len && !data)
		return(FALSE);
	memset(out, 0, MP_OTA_DIGEST_LEN);
	if(!len)
		data = &empty;
#if MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
	mp_crypto_sha384(data, len, out);
#else
	/* ML-DSA hashes the header on its own. The field is still SHA-256 of the ciphertext. */
	mp_crypto_sha256(data, len, out);
#endif
	return(TRUE);
}

#endif
