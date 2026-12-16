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

#ifndef _HAVE_OTA_FORMAT_H
	#define _HAVE_OTA_FORMAT_H

	#include <stdint.h>
	#include <string.h>

	/**
	 * @defgroup mpCommonOta OTA envelope
	 * @{
	 */

	/** Classical signature, and the optional second signature. */
	#define MP_OTA_SIGN_NONE 0
	#define MP_OTA_SIGN_ED25519 1
	#define MP_OTA_SIGN_ECDSA_P256 2
	#define MP_OTA_SIGN_ECDSA_P384 3
	#define MP_OTA_SIGN_LMS 4
	#define MP_OTA_SIGN_MLDSA 5
	#define MP_OTA_SIGN_SLHDSA 6

	/** Payload AEAD. */
	#define MP_OTA_CIPHER_CHACHA20_POLY1305 1
	#define MP_OTA_CIPHER_AES128_GCM 2
	#define MP_OTA_CIPHER_AES256_GCM 3

	/** What the payload bytes are. */
	#define MP_OTA_KIND_OPAQUE 0
	#define MP_OTA_KIND_XIP 1
	#define MP_OTA_KIND_SEGMENTS 2

	#ifdef __has_include
		#if __has_include(<autoconf.h>)
			#include <autoconf.h>
		#endif
	#endif

	#ifndef MP_OTA_SIGN
		#define MP_OTA_SIGN MP_OTA_SIGN_ED25519
	#endif
	#ifndef MP_OTA_SIGN_PQ
		#define MP_OTA_SIGN_PQ MP_OTA_SIGN_NONE
	#endif
	#ifndef MP_OTA_CIPHER
		#define MP_OTA_CIPHER MP_OTA_CIPHER_CHACHA20_POLY1305
	#endif
	#ifndef MP_OTA_VERSION
		#define MP_OTA_VERSION 1
	#endif

	#define MP_OTA_HEADER_VERSION 1
	#define MP_OTA_HEADER_SIZE 256
	#define MP_OTA_MCU_LEN 16
	#define MP_OTA_BOARD_LEN 32
	#define MP_OTA_DIGEST_LEN 64
	#define MP_OTA_NONCE_LEN 12
	#define MP_OTA_TAG_LEN 16
	#define MP_OTA_RESERVED_LEN 74

	#define MP_OTA_OFF_MAGIC 0x000
	#define MP_OTA_OFF_HEADER_VERSION 0x008
	#define MP_OTA_OFF_HEADER_SIZE 0x00A
	#define MP_OTA_OFF_KIND 0x00C
	#define MP_OTA_OFF_SIGN 0x00E
	#define MP_OTA_OFF_SIGN_PQ 0x010
	#define MP_OTA_OFF_CIPHER 0x012
	#define MP_OTA_OFF_VERSION 0x014
	#define MP_OTA_OFF_ORIGIN 0x018
	#define MP_OTA_OFF_ENTRY 0x01C
	#define MP_OTA_OFF_PAYLOAD 0x020
	#define MP_OTA_OFF_SIG 0x024
	#define MP_OTA_OFF_MCU 0x028
	#define MP_OTA_OFF_BOARD 0x038
	#define MP_OTA_OFF_DIGEST 0x058
	#define MP_OTA_OFF_NONCE 0x098
	#define MP_OTA_OFF_TAG 0x0A4
	#define MP_OTA_OFF_SIG_KEY 0x0B4
	#define MP_OTA_OFF_CIPHER_KEY 0x0B5
	#define MP_OTA_OFF_RESERVED 0x0B6

	/** @} */

	typedef char mp_ota_header_fits[(MP_OTA_OFF_RESERVED + MP_OTA_RESERVED_LEN) == MP_OTA_HEADER_SIZE ? 1 : -1];

	/** @param p Two little-endian bytes. @return The value. */
	static inline uint16_t mp_ota_r16(const uint8_t *p) {
		return((uint16_t)p[0] | ((uint16_t)p[1] << 8));
	}

	/** @param p Four little-endian bytes. @return The value. */
	static inline uint32_t mp_ota_r32(const uint8_t *p) {
		return((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
	}

	/** @param p Destination. @param v Value written little-endian. */
	static inline void mp_ota_w16(uint8_t *p, uint16_t v) {
		p[0] = (uint8_t)v;
		p[1] = (uint8_t)(v >> 8);
	}

	/** @param p Destination. @param v Value written little-endian. */
	static inline void mp_ota_w32(uint8_t *p, uint32_t v) {
		p[0] = (uint8_t)v;
		p[1] = (uint8_t)(v >> 8);
		p[2] = (uint8_t)(v >> 16);
		p[3] = (uint8_t)(v >> 24);
	}

	/**
	 * ASCII, zero padded, with a NUL inside the field.
	 * @param dst Field.
	 * @param cap Field size.
	 * @param s Text. NULL is an empty string.
	 * @return TRUE when s fits with a NUL.
	 */
	static inline int mp_ota_field_put(uint8_t *dst, unsigned int cap, const char *s) {
		unsigned int n = 0;

		if(!s)
			s = "";
		while(s[n]) {
			if(n + 1 >= cap)
				return(0);
			n++;
		}
		memset(dst, 0, cap);
		if(n)
			memcpy(dst, s, n);
		return(1);
	}

	/**
	 * @param field Stored field.
	 * @param cap Field size.
	 * @param s Expected text.
	 * @return 1 when field is s, zero padded.
	 */
	static inline int mp_ota_field_eq(const uint8_t *field, unsigned int cap, const char *s) {
		unsigned int n = 0;
		unsigned int i;

		if(!s)
			s = "";
		while(s[n])
			n++;
		if(n + 1 > cap)
			return(0);
		for(i = 0; i < n; i++)
			if(field[i] != (uint8_t)s[i])
				return(0);
		for(; i < cap; i++)
			if(field[i])
				return(0);
		return(1);
	}

#endif
