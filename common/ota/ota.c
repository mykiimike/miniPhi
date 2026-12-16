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
#include "ota.h"

static const uint8_t check_magic[8] = { 'M', 'P', 'O', 'T', 'A', 0, 0, 0 };

static mp_ret_t check_deny(const char **why, const char *text, void *plain, unsigned int n) {
	if(why)
		*why = text;
	if(plain && n)
		mp_crypto_wipe(plain, n);
	return(FALSE);
}

static int check_zeros(const uint8_t *p, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		if(p[i])
			return(0);
	return(1);
}

mp_ret_t mp_ota_check(const void *image, unsigned int imagelen,
		const void *pub, unsigned int publen,
		const void *pq, unsigned int pqlen,
		const void *key, unsigned int keylen,
		void *plain, unsigned int plaincap,
		mp_ota_info_t *info, const char **why) {
	const uint8_t *raw;
	uint8_t aad[MP_OTA_HEADER_SIZE];
	uint8_t digest[MP_OTA_DIGEST_LEN];
	uint16_t kind;
	uint32_t version;
	uint32_t origin;
	uint32_t entry;
	uint32_t payload_size;
	uint32_t sig_size;
	uint32_t total;
	const uint8_t *sig;
	const uint8_t *ct;
	mp_bool_t classical;
	mp_bool_t second;
	const void *ctptr;
	uint8_t *ptptr;

	if(why)
		*why = NULL;
	if(!image || !pub || !key || !plain)
		return(check_deny(why, "buffer", plain, plain ? plaincap : 0));
	raw = (const uint8_t *)image;
	if(imagelen < MP_OTA_HEADER_SIZE)
		return(check_deny(why, "truncated", plain, plaincap));
	if(memcmp(raw + MP_OTA_OFF_MAGIC, check_magic, sizeof(check_magic)) != 0)
		return(check_deny(why, "bad magic", plain, plaincap));
	if(mp_ota_r16(raw + MP_OTA_OFF_HEADER_VERSION) != MP_OTA_HEADER_VERSION)
		return(check_deny(why, "header version", plain, plaincap));
	if(mp_ota_r16(raw + MP_OTA_OFF_HEADER_SIZE) != MP_OTA_HEADER_SIZE)
		return(check_deny(why, "header size", plain, plaincap));
	if(!check_zeros(raw + MP_OTA_OFF_RESERVED, MP_OTA_RESERVED_LEN))
		return(check_deny(why, "reserved", plain, plaincap));
	if(mp_ota_r16(raw + MP_OTA_OFF_SIGN) != MP_OTA_SIGN ||
			mp_ota_r16(raw + MP_OTA_OFF_SIGN_PQ) != MP_OTA_SIGN_PQ ||
			mp_ota_r16(raw + MP_OTA_OFF_CIPHER) != MP_OTA_CIPHER)
		return(check_deny(why, "suite", plain, plaincap));
	version = mp_ota_r32(raw + MP_OTA_OFF_VERSION);
	if(version != (uint32_t)MP_OTA_VERSION)
		return(check_deny(why, "version", plain, plaincap));
	if(!mp_ota_field_eq(raw + MP_OTA_OFF_MCU, MP_OTA_MCU_LEN, mp_ota_mcu_name()))
		return(check_deny(why, "mcu", plain, plaincap));
	if(!mp_ota_field_eq(raw + MP_OTA_OFF_BOARD, MP_OTA_BOARD_LEN, mp_ota_board_name()))
		return(check_deny(why, "board", plain, plaincap));
	kind = mp_ota_r16(raw + MP_OTA_OFF_KIND);
	origin = mp_ota_r32(raw + MP_OTA_OFF_ORIGIN);
	entry = mp_ota_r32(raw + MP_OTA_OFF_ENTRY);
	payload_size = mp_ota_r32(raw + MP_OTA_OFF_PAYLOAD);
	sig_size = mp_ota_r32(raw + MP_OTA_OFF_SIG);
	if(kind != MP_OTA_KIND_OPAQUE && kind != MP_OTA_KIND_XIP && kind != MP_OTA_KIND_SEGMENTS)
		return(check_deny(why, "kind", plain, plaincap));
	if(kind == MP_OTA_KIND_OPAQUE && (origin || entry))
		return(check_deny(why, "kind", plain, plaincap));
	if(sig_size != (uint32_t)MP_OTA_SIG_SIZE)
		return(check_deny(why, "sig_size", plain, plaincap));
	if(publen != MP_OTA_SIGN_PUB)
		return(check_deny(why, "public key", plain, plaincap));
	if(MP_OTA_SIGN_PQ == MP_OTA_SIGN_NONE) {
		if(pqlen || pq)
			return(check_deny(why, "pq public key", plain, plaincap));
	}
	else if(!pq || pqlen != MP_OTA_PQ_PUB)
		return(check_deny(why, "pq public key", plain, plaincap));
	if(keylen < MP_OTA_CIPHER_KEY)
		return(check_deny(why, "key", plain, plaincap));
	if(mp_ota_sealed_size(payload_size, &total) != TRUE)
		return(check_deny(why, "length", plain, plaincap));
	if(imagelen != (unsigned int)total)
		return(check_deny(why, imagelen < total ? "truncated" : "trailing bytes", plain, plaincap));
	if(plaincap < payload_size)
		return(check_deny(why, "buffer", plain, plaincap));

	sig = raw + MP_OTA_HEADER_SIZE;
	ct = sig + MP_OTA_SIG_SIZE;
	ctptr = payload_size ? ct : NULL;
	if(mp_ota_digest(ctptr, payload_size, digest) != TRUE)
		return(check_deny(why, "digest", plain, plaincap));
	if(mp_ct_memneq(digest, raw + MP_OTA_OFF_DIGEST, MP_OTA_DIGEST_LEN))
		return(check_deny(why, "digest", plain, plaincap));
	mp_crypto_wipe(digest, sizeof(digest));

	classical = mp_ota_sign_verify(pub, raw, MP_OTA_HEADER_SIZE, sig, MP_OTA_SIGN_SIG);
	second = mp_ota_pq_verify(pq, raw, MP_OTA_HEADER_SIZE, sig + MP_OTA_SIGN_SIG, MP_OTA_PQ_SIG);
	if(classical != YES || second != YES) {
		mp_crypto_wipe(plain, plaincap);
		if(why)
			*why = classical != YES ? "signature" : "pq signature";
		return(FALSE);
	}

	memcpy(aad, raw, MP_OTA_HEADER_SIZE);
	memset(aad + MP_OTA_OFF_DIGEST, 0, MP_OTA_DIGEST_LEN);
	memset(aad + MP_OTA_OFF_TAG, 0, MP_OTA_TAG_LEN);
	ptptr = payload_size ? (uint8_t *)plain : NULL;
	if(mp_ota_aead_decrypt(key, raw + MP_OTA_OFF_NONCE, aad, MP_OTA_HEADER_SIZE,
			ctptr, payload_size, raw + MP_OTA_OFF_TAG, ptptr) != TRUE) {
		mp_crypto_wipe(aad, sizeof(aad));
		return(check_deny(why, "tag", plain, plaincap));
	}
	mp_crypto_wipe(aad, sizeof(aad));
	if(info) {
		info->kind = kind;
		info->version = version;
		info->origin = origin;
		info->entry = entry;
		info->payload_size = payload_size;
		info->sig_key_id = raw[MP_OTA_OFF_SIG_KEY];
		info->cipher_key_id = raw[MP_OTA_OFF_CIPHER_KEY];
	}
	return(TRUE);
}

#endif
