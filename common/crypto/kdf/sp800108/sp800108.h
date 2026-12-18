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
#ifdef SUPPORT_COMMON_CRYPTO_KDF_SP800108

#ifndef _HAVE_MP_COMMON_SP800108_H
	#define _HAVE_MP_COMMON_SP800108_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonSp800108 SP 800-108
	 * @{
	 */

	/** counter mode, NIST SP 800-108r1 section 4.1 */
	#define MP_CRYPTO_SP800108_COUNTER 1u
	/** feedback mode, NIST SP 800-108r1 section 4.2 */
	#define MP_CRYPTO_SP800108_FEEDBACK 2u
	/** double-pipeline mode, NIST SP 800-108r1 section 4.3 */
	#define MP_CRYPTO_SP800108_PIPELINE 3u

	/**
	 * Insert the 0x00 separator between Label and Context.
	 * NIST SP 800-108r1: "One or more of these fixed input data fields
	 * may be omitted unless required for certain purposes."
	 */
	#define MP_CRYPTO_SP800108_SEP 1u
	/**
	 * Append [L]_2, the requested length in bits as four octets, most
	 * significant first. L in the call is bytes; the encoding is 8*L.
	 */
	#define MP_CRYPTO_SP800108_LEN 2u
	/** Label || 0x00 || Context || [L]_2, the fixed input of sections 4.1 to 4.3 */
	#define MP_CRYPTO_SP800108_SPEC (MP_CRYPTO_SP800108_SEP | MP_CRYPTO_SP800108_LEN)

	/** longest output: 255 PRF blocks of the largest HMAC digest */
	#define MP_CRYPTO_SP800108_SIZE_MAX (255u * MP_CRYPTO_HASH_SIZE_MAX)

	/** @} */

	/**
	 * NIST SP 800-108r1 KDF. Not mp_crypto_kdf(): that signature has no
	 * mode, PRF, label, or counter width.
	 *
	 * prf is "HMAC-SHA256", and "HMAC-SHA1", "HMAC-SHA384" or
	 * "HMAC-SHA512" when that hash is in the build, and "CMAC" when
	 * CRYPTO_MAC_CMAC is in the build. mode is COUNTER, FEEDBACK or
	 * PIPELINE. r is the counter width in bits: 8, 16, 24 or 32.
	 * Counter mode requires a counter. Feedback and pipeline take r 0
	 * to omit the counter.
	 *
	 * flags MP_CRYPTO_SP800108_SPEC builds the fixed input
	 * Label || 0x00 || Context || [L]_2. An empty label and an empty
	 * context are allowed. flags 0 takes Label || Context as an already
	 * encoded fixed input, which is how NIST CAVP supplies
	 * FixedInputData.
	 *
	 * The KDK is a cryptographic key: an empty key is refused. L 0
	 * returns 0 and writes nothing. L is bytes, at most 255 PRF blocks.
	 * Counter mode also refuses n > 2^r - 1. Returns L, or 0 when a
	 * pointer is missing, the PRF is absent, the work does not fit, or,
	 * under MP_CRYPTO_SCA, when there is no entropy or the PRF is one
	 * HMAC refuses.
	 */
	unsigned int mp_crypto_sp800108(const char *prf, unsigned int mode, unsigned int r, unsigned int flags, const void *kdk, unsigned int kdklen, const void *label, unsigned int labellen, const void *context, unsigned int contextlen, const void *iv, unsigned int ivlen, uint8_t *out, unsigned int L);

#endif
#endif
