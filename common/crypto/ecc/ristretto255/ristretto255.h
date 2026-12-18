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
#ifdef SUPPORT_COMMON_CRYPTO_ECC_RISTRETTO255

#ifndef _HAVE_MP_COMMON_RISTRETTO255_H
	#define _HAVE_MP_COMMON_RISTRETTO255_H

	#include <stdint.h>
	#include <crypto/edwards25519.h>

	/**
	 * @defgroup mpCommonRistretto255
	 * @{
	 */

	#define MP_CRYPTO_RISTRETTO255_BYTES 32
	#define MP_CRYPTO_RISTRETTO255_SCALAR 32
	#define MP_CRYPTO_RISTRETTO255_UNIFORM 64

	/** Internal Edwards representative of one ristretto255 element. */
	typedef struct {
		mp_crypto_ed25519_ge p;
	} mp_crypto_ristretto255_t;

	/** @} */

	/**
	 * Decode a 32-byte canonical encoding. FALSE on a non-canonical integer,
	 * a negative s, a non-square, a negative t, or y = 0. out is wiped then.
	 */
	mp_ret_t mp_crypto_ristretto255_decode(mp_crypto_ristretto255_t *out, const uint8_t in[32]);
	/** Canonical 32-byte encoding of a decoded or derived element. */
	void mp_crypto_ristretto255_encode(uint8_t out[32], const mp_crypto_ristretto255_t *p);
	/** TRUE when a and b represent the same group element. */
	mp_bool_t mp_crypto_ristretto255_eq(const mp_crypto_ristretto255_t *a, const mp_crypto_ristretto255_t *b);
	void mp_crypto_ristretto255_add(mp_crypto_ristretto255_t *r, const mp_crypto_ristretto255_t *p, const mp_crypto_ristretto255_t *q);
	/**
	 * r = s * p. s is a 32-byte little-endian integer reduced mod L.
	 * Not clamped. FALSE writes nothing: missing pointer, or MP_CRYPTO_SCA
	 * with no mask entropy.
	 */
	mp_ret_t mp_crypto_ristretto255_scalarmult(mp_crypto_ristretto255_t *r, const uint8_t s[32], const mp_crypto_ristretto255_t *p);
	/** r = s * B, B the canonical generator. Same failure contract as scalarmult. */
	mp_ret_t mp_crypto_ristretto255_scalarmult_base(mp_crypto_ristretto255_t *r, const uint8_t s[32]);
	/** RFC 9496 element derivation from 64 bytes. Always succeeds. */
	void mp_crypto_ristretto255_from_uniform(mp_crypto_ristretto255_t *r, const uint8_t in[64]);
	/** Identity element. */
	void mp_crypto_ristretto255_identity(mp_crypto_ristretto255_t *r);

#endif
#endif
