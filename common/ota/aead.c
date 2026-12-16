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

#if MP_OTA_CIPHER == MP_OTA_CIPHER_CHACHA20_POLY1305
	#include <crypto/chacha20_poly1305.h>
#elif MP_OTA_CIPHER == MP_OTA_CIPHER_AES128_GCM || MP_OTA_CIPHER == MP_OTA_CIPHER_AES256_GCM
	#include <crypto/aes.h>
	#include <crypto/cipher.h>
	#include <crypto/mode.h>
#endif

static int ready(const void *key, const void *nonce, const void *aad, unsigned int aadlen, unsigned int len, const void *buf, const void *tag) {
	if(!key || !nonce || !tag)
		return(0);
	if(aadlen && !aad)
		return(0);
	if(len && !buf)
		return(0);
	return(1);
}

#if MP_OTA_CIPHER == MP_OTA_CIPHER_AES128_GCM || MP_OTA_CIPHER == MP_OTA_CIPHER_AES256_GCM
static mp_ret_t aes_open(mp_crypto_cipher_t *cipher, const void *key) {
	const mp_crypto_cipher_algo_t *algo;

	/* mp_crypto_cipher_init refuses a key length other than the build's
	 * MP_CRYPTO_AES_KEY. OTA picks 16 or 32 on its own; aes_init accepts both. */
	algo = mp_crypto_cipher_find("AES");
	if(!algo)
		return(FALSE);
	memset(cipher, 0, sizeof(*cipher));
	if(mp_crypto_aes_init(&cipher->ctx.aes, key, MP_OTA_CIPHER_KEY) != TRUE) {
		mp_crypto_wipe(cipher, sizeof(*cipher));
		return(FALSE);
	}
	cipher->algo = algo;
	return(TRUE);
}
#endif

mp_ret_t mp_ota_aead_encrypt(const void *key, const void *nonce,
		const void *aad, unsigned int aadlen,
		const void *pt, unsigned int ptlen,
		uint8_t *ct, uint8_t *tag) {
	if(!ready(key, nonce, aad, aadlen, ptlen, pt, tag) || (ptlen && !ct))
		return(FALSE);
#if MP_OTA_CIPHER == MP_OTA_CIPHER_CHACHA20_POLY1305
	return(mp_crypto_chacha20_poly1305_encrypt(key, MP_OTA_CIPHER_KEY,
		nonce, MP_OTA_NONCE_LEN,
		aad, (uint64_t)aadlen,
		pt, (uint64_t)ptlen,
		ct, tag));
#elif MP_OTA_CIPHER == MP_OTA_CIPHER_AES128_GCM || MP_OTA_CIPHER == MP_OTA_CIPHER_AES256_GCM
	{
		mp_crypto_cipher_t cipher;
		mp_ret_t ok;

		if(aes_open(&cipher, key) != TRUE)
			return(FALSE);
		ok = mp_crypto_gcm_seal(&cipher, nonce, MP_OTA_NONCE_LEN,
			aad, (uint64_t)aadlen,
			pt, (uint64_t)ptlen,
			ct, tag);
		mp_crypto_cipher_free(&cipher);
		return(ok);
	}
#else
	#error "MP_OTA_CIPHER is not a known suite"
#endif
}

mp_ret_t mp_ota_aead_decrypt(const void *key, const void *nonce,
		const void *aad, unsigned int aadlen,
		const void *ct, unsigned int ctlen,
		const void *tag, uint8_t *pt) {
	mp_ret_t ok;

	if(!ready(key, nonce, aad, aadlen, ctlen, ct, tag) || (ctlen && !pt))
		return(FALSE);
#if MP_OTA_CIPHER == MP_OTA_CIPHER_CHACHA20_POLY1305
	ok = mp_crypto_chacha20_poly1305_decrypt(key, MP_OTA_CIPHER_KEY,
		nonce, MP_OTA_NONCE_LEN,
		aad, (uint64_t)aadlen,
		ct, (uint64_t)ctlen,
		tag, pt);
#elif MP_OTA_CIPHER == MP_OTA_CIPHER_AES128_GCM || MP_OTA_CIPHER == MP_OTA_CIPHER_AES256_GCM
	{
		mp_crypto_cipher_t cipher;

		if(aes_open(&cipher, key) != TRUE) {
			if(ctlen && pt)
				mp_crypto_wipe(pt, ctlen);
			return(FALSE);
		}
		ok = mp_crypto_gcm_open(&cipher, nonce, MP_OTA_NONCE_LEN,
			aad, (uint64_t)aadlen,
			ct, (uint64_t)ctlen,
			tag, pt);
		mp_crypto_cipher_free(&cipher);
	}
#else
	#error "MP_OTA_CIPHER is not a known suite"
#endif
	if(ok != TRUE && ctlen && pt)
		mp_crypto_wipe(pt, ctlen);
	return(ok);
}

#endif
