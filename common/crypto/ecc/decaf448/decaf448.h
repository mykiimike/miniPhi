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
#ifdef SUPPORT_COMMON_CRYPTO_ECC_DECAF448

#ifndef _HAVE_MP_COMMON_DECAF448_H
	#define _HAVE_MP_COMMON_DECAF448_H

	#include <stdint.h>
	#include <crypto/edwards448.h>

	/**
	 * @defgroup mpCommonDecaf448
	 * @{
	 */

	#define MP_CRYPTO_DECAF448_BYTES 56
	#define MP_CRYPTO_DECAF448_SCALAR 56
	#define MP_CRYPTO_DECAF448_UNIFORM 112

	/** Internal Edwards representative of one decaf448 element. */
	typedef struct {
		mp_crypto_ed448_ge p;
	} mp_crypto_decaf448_t;

	/** @} */

	/**
	 * Decode a 56-byte canonical encoding. FALSE on a non-canonical integer,
	 * a negative s, or a non-square. out is wiped then.
	 */
	mp_ret_t mp_crypto_decaf448_decode(mp_crypto_decaf448_t *out, const uint8_t in[56]);
	/** Canonical 56-byte encoding of a decoded or derived element. */
	void mp_crypto_decaf448_encode(uint8_t out[56], const mp_crypto_decaf448_t *p);
	/** TRUE when a and b represent the same group element. */
	mp_bool_t mp_crypto_decaf448_eq(const mp_crypto_decaf448_t *a, const mp_crypto_decaf448_t *b);
	void mp_crypto_decaf448_add(mp_crypto_decaf448_t *r, const mp_crypto_decaf448_t *p, const mp_crypto_decaf448_t *q);
	/**
	 * r = s * p. s is a 56-byte little-endian integer reduced mod L.
	 * Not clamped. FALSE writes nothing: missing pointer, or MP_CRYPTO_SCA
	 * with no mask entropy.
	 */
	mp_ret_t mp_crypto_decaf448_scalarmult(mp_crypto_decaf448_t *r, const uint8_t s[56], const mp_crypto_decaf448_t *p);
	/** r = s * B, B the canonical generator 2 times the Edwards448 base. Same failure contract as scalarmult. */
	mp_ret_t mp_crypto_decaf448_scalarmult_base(mp_crypto_decaf448_t *r, const uint8_t s[56]);
	/** RFC 9496 element derivation from 112 bytes. Always succeeds. */
	void mp_crypto_decaf448_from_uniform(mp_crypto_decaf448_t *r, const uint8_t in[112]);
	/** Identity element. */
	void mp_crypto_decaf448_identity(mp_crypto_decaf448_t *r);

#endif
#endif
