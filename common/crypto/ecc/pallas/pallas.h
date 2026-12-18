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
#ifdef SUPPORT_COMMON_CRYPTO_ECC_PALLAS

#ifndef _HAVE_MP_COMMON_PALLAS_H
	#define _HAVE_MP_COMMON_PALLAS_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonPallas
	 * @{
	 */

	/** Field, scalar and compressed point width. */
	#define MP_CRYPTO_PALLAS_BYTES 32

	/** @} */

	/**
	 * Pallas generator (-1, 2) as two 32-byte little-endian field elements.
	 * Writes nothing if a buffer is missing.
	 */
	void mp_crypto_pallas_base(uint8_t *x, uint8_t *y);

	/**
	 * Zcash repr_P: 32 bytes, x in the low 255 bits little-endian, y mod 2
	 * in bit 255. Identity is 32 zero bytes. On YES, inf is YES for the
	 * identity (x and y then zero) or NO with canonical affine coordinates.
	 * Rejects a non-canonical x (the 255-bit integer is not below p), a
	 * non-square x^3+5, and the unused (x = 0, sign = 1) encoding.
	 * Outputs stay untouched on NO.
	 */
	mp_bool_t mp_crypto_pallas_decode(const uint8_t in[MP_CRYPTO_PALLAS_BYTES], uint8_t *x, uint8_t *y, mp_bool_t *inf);

	/**
	 * Inverse of mp_crypto_pallas_decode. Identity writes 32 zero bytes.
	 * An affine point must be canonical and on the curve. out stays
	 * untouched on NO.
	 */
	mp_bool_t mp_crypto_pallas_encode(uint8_t out[MP_CRYPTO_PALLAS_BYTES], const uint8_t *x, const uint8_t *y, mp_bool_t inf);

	/**
	 * Affine on-curve check. Both integers must be strictly below p and
	 * satisfy y^2 = x^3 + 5. The identity is not an affine point.
	 */
	mp_bool_t mp_crypto_pallas_on_curve(const uint8_t *x, const uint8_t *y);

	/**
	 * Cofactor 1: the identity is in the subgroup, and every affine point
	 * that is on the curve has order n. inf YES ignores x and y.
	 */
	mp_bool_t mp_crypto_pallas_in_subgroup(const uint8_t *x, const uint8_t *y, mp_bool_t inf);

	/** 1 when k is a 32-byte little-endian integer strictly below n. Zero is accepted. */
	mp_bool_t mp_crypto_pallas_scalar_ok(const uint8_t k[MP_CRYPTO_PALLAS_BYTES]);

	/**
	 * (rx, ry, rinf) = P + Q. Each input is the identity or a canonical
	 * on-curve affine point. Outputs stay untouched on NO. r may alias
	 * neither input buffer pair.
	 */
	mp_bool_t mp_crypto_pallas_add(uint8_t *rx, uint8_t *ry, mp_bool_t *rinf, const uint8_t *px, const uint8_t *py, mp_bool_t pinf, const uint8_t *qx, const uint8_t *qy, mp_bool_t qinf);

	/**
	 * out = k * P. k is 32-byte little-endian and must be strictly below n.
	 * P is the identity or a canonical on-curve point. k = 0 or P identity
	 * yields the identity. Public: verification uses this. A secret scalar
	 * is mp_crypto_pallas_mul_secret().
	 */
	mp_bool_t mp_crypto_pallas_mul(const uint8_t k[MP_CRYPTO_PALLAS_BYTES], const uint8_t *x, const uint8_t *y, mp_bool_t inf, uint8_t *outx, uint8_t *outy, mp_bool_t *outinf);

	/**
	 * Same point as mp_crypto_pallas_mul(). Without MP_CRYPTO_SCA that is
	 * the function that runs. With MP_CRYPTO_SCA the scalar is k + m*n for
	 * a fresh nonzero 32-bit m, on a base scaled by a fresh nonzero field
	 * element, and a missing mask generator returns NO without writing.
	 */
	mp_bool_t mp_crypto_pallas_mul_secret(const uint8_t k[MP_CRYPTO_PALLAS_BYTES], const uint8_t *x, const uint8_t *y, mp_bool_t inf, uint8_t *outx, uint8_t *outy, mp_bool_t *outinf);

	/** out = k * G. Same scalar rules as mp_crypto_pallas_mul(). */
	mp_bool_t mp_crypto_pallas_base_mul(const uint8_t k[MP_CRYPTO_PALLAS_BYTES], uint8_t *outx, uint8_t *outy, mp_bool_t *outinf);

	/** Secret-scalar form of mp_crypto_pallas_base_mul(). */
	mp_bool_t mp_crypto_pallas_base_mul_secret(const uint8_t k[MP_CRYPTO_PALLAS_BYTES], uint8_t *outx, uint8_t *outy, mp_bool_t *outinf);

#endif
#endif
