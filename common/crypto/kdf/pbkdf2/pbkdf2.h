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
#ifdef SUPPORT_COMMON_CRYPTO_KDF_PBKDF2

#ifndef _HAVE_MP_COMMON_PBKDF2_H
	#define _HAVE_MP_COMMON_PBKDF2_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonPbkdf2 PBKDF2
	 * @{
	 */

	/** longest output: 255 digests of the largest hash, matching HKDF */
	#define MP_CRYPTO_PBKDF2_SIZE_MAX (255u * MP_CRYPTO_HASH_SIZE_MAX)

	/**
	 * iterations times the number of hLen blocks. A board may raise or
	 * lower this. The default admits RFC 7914's 80000-iteration SHA-256
	 * vector (two blocks) and refuses RFC 6070's 16777216-iteration vector.
	 */
	#ifndef MP_CRYPTO_PBKDF2_WORK_MAX
		#define MP_CRYPTO_PBKDF2_WORK_MAX 10000000u
	#endif

	/** @} */

	/**
	 * PBKDF2 (RFC 8018). hash is SHA1, SHA256, SHA384 or SHA512 when that
	 * hash is in the build. Not mp_crypto_kdf(): that signature has no
	 * iteration count. An empty password and an empty salt are allowed.
	 * iterations is at least 1. dkLen 0 returns 0 and writes nothing.
	 * Returns dkLen, or 0 when hash is absent, a pointer is missing, the
	 * work exceeds MP_CRYPTO_PBKDF2_WORK_MAX, or, under MP_CRYPTO_SCA,
	 * when there is no entropy or the hash is not one of those four.
	 */
	unsigned int mp_crypto_pbkdf2(const char *hash, const void *password, unsigned int passwordlen, const void *salt, unsigned int saltlen, unsigned int iterations, uint8_t *out, unsigned int dkLen);

	/**
	 * Same PBKDF2 as mp_crypto_pbkdf2(), without the 255-digest cap.
	 * scrypt's first PBKDF2 writes p * 128 * r octets; RFC 7914
	 * section 12 with p=16 r=8 needs 16384. Still bounded by
	 * MP_CRYPTO_PBKDF2_WORK_MAX. mp_crypto_pbkdf2() keeps the 255 cap.
	 */
	unsigned int mp_crypto_pbkdf2_wide(const char *hash, const void *password, unsigned int passwordlen, const void *salt, unsigned int saltlen, unsigned int iterations, uint8_t *out, unsigned int dkLen);

	#ifdef MP_CRYPTO_SCA
		/**
		 * PBKDF2 on shares. salt1 NULL means salt0 is public. out1 NULL
		 * unmasks into out0: the derived key is public. Both out shares
		 * keep T shared, which scrypt needs so B is not opened between
		 * the two PBKDF2 calls. Same 255-digest cap as mp_crypto_pbkdf2().
		 */
		unsigned int mp_crypto_pbkdf2_shares(const char *hash, const void *password, unsigned int passwordlen, const uint8_t *salt0, const uint8_t *salt1, unsigned int saltlen, unsigned int iterations, uint8_t *out0, uint8_t *out1, unsigned int dkLen);
		/**
		 * Same as mp_crypto_pbkdf2_shares(), without the 255-digest cap.
		 * scrypt's first PBKDF2 writes p * 128 * r octets.
		 */
		unsigned int mp_crypto_pbkdf2_wide_shares(const char *hash, const void *password, unsigned int passwordlen, const uint8_t *salt0, const uint8_t *salt1, unsigned int saltlen, unsigned int iterations, uint8_t *out0, uint8_t *out1, unsigned int dkLen);
	#endif

#endif
#endif
