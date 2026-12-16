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
#include "envelope.h"

static const uint8_t seal_magic[8] = { 'M', 'P', 'O', 'T', 'A', 0, 0, 0 };

static mp_ret_t seal_deny(const char **why, const char *text) {
	if(why)
		*why = text;
	return(FALSE);
}

mp_ret_t mp_ota_sealed_size(uint32_t payload_size, uint32_t *total) {
	uint32_t head = (uint32_t)MP_OTA_HEADER_SIZE + (uint32_t)MP_OTA_SIG_SIZE;

	if(!total)
		return(FALSE);
	if(payload_size > 0xffffffffu - head)
		return(FALSE);
	*total = head + payload_size;
	return(TRUE);
}

mp_ret_t mp_ota_seal(const mp_ota_seal_in_t *in, void *out, unsigned int outcap, unsigned int *outlen, const char **why) {
	uint8_t header[MP_OTA_HEADER_SIZE];
	uint8_t aad[MP_OTA_HEADER_SIZE];
	uint8_t *raw;
	uint8_t *ct;
	uint8_t *sig;
	const void *pt;
	uint32_t total;
	const char *mcu;
	const char *board;

	if(why)
		*why = NULL;
	if(!in || !out || !outlen || !in->priv || !in->key || !in->nonce)
		return(seal_deny(why, "buffer"));
	if(in->payload_size && !in->payload)
		return(seal_deny(why, "buffer"));
	if(in->kind != MP_OTA_KIND_OPAQUE && in->kind != MP_OTA_KIND_XIP && in->kind != MP_OTA_KIND_SEGMENTS)
		return(seal_deny(why, "kind"));
	if(in->kind == MP_OTA_KIND_OPAQUE && (in->origin || in->entry))
		return(seal_deny(why, "kind"));
	if(MP_OTA_SIGN_PQ != MP_OTA_SIGN_NONE && !in->pq_priv)
		return(seal_deny(why, "pq signature"));
	if(mp_ota_sealed_size(in->payload_size, &total) != TRUE || total > outcap)
		return(seal_deny(why, "buffer"));
	mcu = in->mcu ? in->mcu : mp_ota_mcu_name();
	board = in->board ? in->board : mp_ota_board_name();
	raw = (uint8_t *)out;

	memset(header, 0, sizeof(header));
	memcpy(header + MP_OTA_OFF_MAGIC, seal_magic, sizeof(seal_magic));
	mp_ota_w16(header + MP_OTA_OFF_HEADER_VERSION, MP_OTA_HEADER_VERSION);
	mp_ota_w16(header + MP_OTA_OFF_HEADER_SIZE, MP_OTA_HEADER_SIZE);
	mp_ota_w16(header + MP_OTA_OFF_KIND, in->kind);
	mp_ota_w16(header + MP_OTA_OFF_SIGN, MP_OTA_SIGN);
	mp_ota_w16(header + MP_OTA_OFF_SIGN_PQ, MP_OTA_SIGN_PQ);
	mp_ota_w16(header + MP_OTA_OFF_CIPHER, MP_OTA_CIPHER);
	mp_ota_w32(header + MP_OTA_OFF_VERSION, (uint32_t)MP_OTA_VERSION);
	mp_ota_w32(header + MP_OTA_OFF_ORIGIN, in->origin);
	mp_ota_w32(header + MP_OTA_OFF_ENTRY, in->entry);
	mp_ota_w32(header + MP_OTA_OFF_PAYLOAD, in->payload_size);
	mp_ota_w32(header + MP_OTA_OFF_SIG, (uint32_t)MP_OTA_SIG_SIZE);
	if(!mp_ota_field_put(header + MP_OTA_OFF_MCU, MP_OTA_MCU_LEN, mcu))
		return(seal_deny(why, "mcu"));
	if(!mp_ota_field_put(header + MP_OTA_OFF_BOARD, MP_OTA_BOARD_LEN, board))
		return(seal_deny(why, "board"));
	memcpy(header + MP_OTA_OFF_NONCE, in->nonce, MP_OTA_NONCE_LEN);
	header[MP_OTA_OFF_SIG_KEY] = in->sig_key_id;
	header[MP_OTA_OFF_CIPHER_KEY] = in->cipher_key_id;

	/* Associated data is the header with the digest and the tag still zero. */
	memcpy(aad, header, sizeof(aad));
	sig = raw + MP_OTA_HEADER_SIZE;
	ct = sig + MP_OTA_SIG_SIZE;
	pt = in->payload_size ? in->payload : NULL;
	if(mp_ota_aead_encrypt(in->key, header + MP_OTA_OFF_NONCE, aad, MP_OTA_HEADER_SIZE,
			pt, in->payload_size, in->payload_size ? ct : NULL, header + MP_OTA_OFF_TAG) != TRUE) {
		mp_crypto_wipe(header, sizeof(header));
		mp_crypto_wipe(aad, sizeof(aad));
		mp_crypto_wipe(raw, total);
		return(seal_deny(why, "tag"));
	}
	if(mp_ota_digest(in->payload_size ? ct : NULL, in->payload_size, header + MP_OTA_OFF_DIGEST) != TRUE) {
		mp_crypto_wipe(header, sizeof(header));
		mp_crypto_wipe(aad, sizeof(aad));
		mp_crypto_wipe(raw, total);
		return(seal_deny(why, "digest"));
	}
	memcpy(raw, header, MP_OTA_HEADER_SIZE);
	/* The signature covers the header with the digest and the tag filled. */
	if(mp_ota_sign(in->priv, header, MP_OTA_HEADER_SIZE, sig) != TRUE) {
		mp_crypto_wipe(header, sizeof(header));
		mp_crypto_wipe(aad, sizeof(aad));
		mp_crypto_wipe(raw, total);
		return(seal_deny(why, "signature"));
	}
	if(mp_ota_pq_sign(in->pq_priv, header, MP_OTA_HEADER_SIZE, sig + MP_OTA_SIGN_SIG) != TRUE) {
		mp_crypto_wipe(header, sizeof(header));
		mp_crypto_wipe(aad, sizeof(aad));
		mp_crypto_wipe(raw, total);
		return(seal_deny(why, "pq signature"));
	}
	mp_crypto_wipe(aad, sizeof(aad));
	mp_crypto_wipe(header, sizeof(header));
	*outlen = (unsigned int)total;
	return(TRUE);
}

#endif
