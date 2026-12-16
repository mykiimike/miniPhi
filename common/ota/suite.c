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

#include "suite.h"

const char *mp_ota_sign_label(unsigned int id) {
	if(id == MP_OTA_SIGN_NONE)
		return("none");
	if(id == MP_OTA_SIGN_ED25519)
		return("Ed25519");
	if(id == MP_OTA_SIGN_ECDSA_P256)
		return("ECDSA P-256");
	if(id == MP_OTA_SIGN_ECDSA_P384)
		return("ECDSA P-384");
	if(id == MP_OTA_SIGN_LMS)
		return("LMS");
	if(id == MP_OTA_SIGN_MLDSA)
		return("ML-DSA");
	if(id == MP_OTA_SIGN_SLHDSA)
		return("SLH-DSA");
	return("unknown");
}

const char *mp_ota_cipher_label(unsigned int id) {
	if(id == MP_OTA_CIPHER_CHACHA20_POLY1305)
		return("ChaCha20-Poly1305");
	if(id == MP_OTA_CIPHER_AES128_GCM)
		return("AES-128-GCM");
	if(id == MP_OTA_CIPHER_AES256_GCM)
		return("AES-256-GCM");
	return("unknown");
}

const char *mp_ota_sign_name(void) {
	return(mp_ota_sign_label(MP_OTA_SIGN));
}

const char *mp_ota_sign_pq_name(void) {
	return(mp_ota_sign_label(MP_OTA_SIGN_PQ));
}

const char *mp_ota_cipher_name(void) {
	return(mp_ota_cipher_label(MP_OTA_CIPHER));
}

const char *mp_ota_digest_name(void) {
#if MP_OTA_SIGN == MP_OTA_SIGN_ECDSA_P384
	return("SHA-384");
#else
	return("SHA-256");
#endif
}

const char *mp_ota_mcu_name(void) {
#ifdef PHI_BUILD_MCU
	return(PHI_BUILD_MCU);
#else
	return("host");
#endif
}

const char *mp_ota_board_name(void) {
#ifdef PHI_BUILD_BOARD
	return(PHI_BUILD_BOARD);
#else
	return("none");
#endif
}

#endif
