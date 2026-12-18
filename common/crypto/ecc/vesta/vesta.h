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
#ifdef SUPPORT_COMMON_CRYPTO_ECC_VESTA

#ifndef _HAVE_MP_COMMON_VESTA_H
	#define _HAVE_MP_COMMON_VESTA_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonVesta
	 * @{
	 */

	/** Field, scalar and compressed-point width, in octets. */
	#define MP_CRYPTO_VESTA_BYTES 32
	/** Workspaces. A caller waits when every one is held on another core. */
	#ifndef MP_CRYPTO_VESTA_SLOTS
		#define MP_CRYPTO_VESTA_SLOTS 1
	#endif

	/** @} */

	/**
	 * Vesta (Pasta): y^2 = x^3 + 5 over
	 * p = 0x40000000000000000000000000000000224698fc0994a8dd8c46eb2100000001,
	 * prime order n =
	 * 0x40000000000000000000000000000000224698fc094cf91b992d30ed00000001,
	 * cofactor 1, a = 0, b = 5. Pallas is the cycle partner: each curve's
	 * base field is the other's scalar field. Affine coordinates and
	 * scalars are 32-byte little-endian integers. The identity is the
	 * fake affine pair (0, 0). The compressed encoding is the Zcash /
	 * pasta_curves GroupEncoding: little-endian x with bit 255 set to
	 * the parity of y; the identity encodes as 32 zero bytes.
	 */

	/** Generator G = (-1, 2) as two little-endian field elements. Writes nothing if a buffer is missing. */
	void mp_crypto_vesta_base(uint8_t *x, uint8_t *y);
	/**
	 * Compressed 32-byte Pasta encoding. Identity is 32 zero bytes.
	 * FALSE, and out untouched, when (x, y) is not the identity and not
	 * a canonical on-curve point.
	 */
	mp_bool_t mp_crypto_vesta_encode(uint8_t *out, const uint8_t *x, const uint8_t *y);
	/**
	 * Inverse of mp_crypto_vesta_encode. Recovers y from x^3 + 5 and the
	 * stored sign. Rejects a non-canonical x, x = 0 with the sign bit
	 * set, and an x whose x^3 + 5 is not a square. Identity writes
	 * (0, 0). FALSE leaves x and y untouched.
	 */
	mp_bool_t mp_crypto_vesta_decode(uint8_t *x, uint8_t *y, const uint8_t *in);
	/**
	 * YES when (x, y) is the identity (0, 0) or both coordinates are
	 * strictly below p and y^2 = x^3 + 5. A coordinate that is not
	 * shorter than the field is not reduced before the compare, so p
	 * itself is rejected. The YES/NO result is public.
	 */
	mp_bool_t mp_crypto_vesta_on_curve(const uint8_t *x, const uint8_t *y);
	/**
	 * YES when the point is on the curve and n * P is the identity.
	 * Cofactor 1 makes that the same set as on_curve; the multiplication
	 * is the explicit check. Identity is in the subgroup.
	 */
	mp_bool_t mp_crypto_vesta_subgroup(const uint8_t *x, const uint8_t *y);
	/** 1 when k is 32 bytes and k < n. Zero is accepted: 0 * P is the identity. */
	mp_bool_t mp_crypto_vesta_scalar_ok(const uint8_t *k);
	/**
	 * (ox, oy) = P + Q. Each input is the identity or a canonical
	 * on-curve point. FALSE, outputs untouched, when a point is rejected.
	 */
	mp_bool_t mp_crypto_vesta_add(uint8_t *ox, uint8_t *oy, const uint8_t *px, const uint8_t *py, const uint8_t *qx, const uint8_t *qy);
	/**
	 * (ox, oy) = k * (x, y). k is 32-byte little-endian and must be
	 * strictly below n. The ladder walks every bit of the 32-byte
	 * encoding. k and the point are public. A secret scalar is
	 * mp_crypto_vesta_mul().
	 */
	mp_bool_t mp_crypto_vesta_mul_public(uint8_t *ox, uint8_t *oy, const uint8_t *k, const uint8_t *x, const uint8_t *y);
	/**
	 * Same point as mp_crypto_vesta_mul_public(). Without MP_CRYPTO_SCA
	 * that is the function that runs. With MP_CRYPTO_SCA the scalar is
	 * k + m*n for a fresh nonzero 32-bit m, on a base scaled by a fresh
	 * nonzero field element, and a missing mask generator returns FALSE
	 * without writing. The plain ladder is not used on this entry.
	 */
	mp_bool_t mp_crypto_vesta_mul(uint8_t *ox, uint8_t *oy, const uint8_t *k, const uint8_t *x, const uint8_t *y);
	/** (ox, oy) = k * G. Same scalar rules and SCA path as mp_crypto_vesta_mul(). */
	mp_bool_t mp_crypto_vesta_base_mul(uint8_t *ox, uint8_t *oy, const uint8_t *k);

#endif
#endif
