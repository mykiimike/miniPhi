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
#ifdef SUPPORT_COMMON_CRYPTO_KDF_SCRYPT

#ifndef _HAVE_MP_COMMON_SCRYPT_H
	#define _HAVE_MP_COMMON_SCRYPT_H

	#include <stddef.h>
	#include <stdint.h>

	/**
	 * @defgroup mpCommonScrypt scrypt
	 * @{
	 */

	/**
	 * Maximum of 128 * r * N, the V array of one ROMix. A board may
	 * raise or lower this. The default is 32 MiB: RFC 7914 section 12
	 * vectors with N=16, N=1024 and N=16384 fit, and N=1048576 r=8
	 * (1 GiB) does not. Nothing is allocated; the caller owns the
	 * workspace. 128 * r * N, 128 * r * p and N * r * p must also fit
	 * in uint32_t.
	 */
	#ifndef MP_CRYPTO_SCRYPT_MEM_MAX
		#define MP_CRYPTO_SCRYPT_MEM_MAX (32u * 1024u * 1024u)
	#endif

	/**
	 * Maximum of N * r * p. Each unit is one 128 r-octet ROMix step
	 * counted as N * r, times p. The default 1048576 admits the first
	 * three RFC 7914 section 12 vectors.
	 */
	#ifndef MP_CRYPTO_SCRYPT_WORK_MAX
		#define MP_CRYPTO_SCRYPT_WORK_MAX 1048576u
	#endif

	/** PBKDF2-HMAC-SHA-256 inside scrypt is one iteration; dkLen of the
	 * second call is at most 255 SHA-256 digests, matching PBKDF2. */
	#define MP_CRYPTO_SCRYPT_DKLEN_MAX (255u * 32u)

	/** @} */

	/**
	 * Bytes and alignment for one run. bytes includes 7 bytes of slack
	 * so any pointer of that size can hold an 8-aligned region.
	 * Without MP_CRYPTO_SCA that region is B (p blocks of 128 r octets),
	 * V (N blocks of 128 r octets) and one BlockMix scratch of 128 r
	 * octets. With MP_CRYPTO_SCA, B, V and the scratch are two shares.
	 * FALSE, and *bytes / *align untouched, when N is not a power of 2
	 * greater than 1, r or p is 0, a product overflows uint32_t, V
	 * exceeds MP_CRYPTO_SCRYPT_MEM_MAX, N * r * p exceeds
	 * MP_CRYPTO_SCRYPT_WORK_MAX, or a size does not fit in size_t.
	 * dkLen is not part of the workspace: the derived key is the
	 * caller's buffer. Does not write the workspace.
	 */
	mp_ret_t mp_crypto_scrypt_workspace(uint32_t N, uint32_t r, uint32_t p, size_t *bytes, size_t *align);

	/**
	 * scrypt (RFC 7914). PBKDF2-HMAC-SHA-256, then ROMix of Salsa20/8
	 * BlockMix, then PBKDF2-HMAC-SHA-256 again. Not mp_crypto_kdf():
	 * that signature has no N, r or p. An empty password and an empty
	 * salt are allowed. N must be a power of 2 greater than 1. r and p
	 * are at least 1. dkLen 0 returns 0 and writes nothing.
	 * Returns dkLen, or 0 when a pointer is missing, the workspace is
	 * too small, a parameter is refused, buffers overlap, or, under
	 * MP_CRYPTO_SCA, when there is no entropy. On 0 the output is
	 * untouched. The workspace is wiped.
	 *
	 * With MP_CRYPTO_SCA the password stays masked inside PBKDF2.
	 * The first B is written as two shares. ROMix stays in shares.
	 * Integerify does not open the V index: every V block is read and
	 * a masked equality selects the RFC block. After ROMix, B stays in
	 * shares as the salt of the second PBKDF2. The derived key is the
	 * published result. No entropy returns 0 and writes nothing. There
	 * is no plain fallback.
	 */
	unsigned int mp_crypto_scrypt(const void *password, unsigned int passwordlen,
		const void *salt, unsigned int saltlen, uint32_t N, uint32_t r, uint32_t p,
		void *workspace, size_t workspace_len, uint8_t *out, unsigned int dkLen);

#endif
#endif
