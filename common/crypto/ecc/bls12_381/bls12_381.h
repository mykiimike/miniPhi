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
#ifdef SUPPORT_COMMON_CRYPTO_ECC_BLS12_381

#ifndef _HAVE_MP_COMMON_BLS12_381_H
	#define _HAVE_MP_COMMON_BLS12_381_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonBls12381
	 * @{
	 */

	/** Field element, 381 bits in 48 octets, big-endian. */
	#define MP_CRYPTO_BLS12_381_FP 48
	/** Scalar, 32 octets, big-endian, in 0 .. r-1. */
	#define MP_CRYPTO_BLS12_381_SCALAR 32
	#define MP_CRYPTO_BLS12_381_G1_COMPRESSED 48
	#define MP_CRYPTO_BLS12_381_G1_UNCOMPRESSED 96
	#define MP_CRYPTO_BLS12_381_G2_COMPRESSED 96
	#define MP_CRYPTO_BLS12_381_G2_UNCOMPRESSED 192
	/** GT is twelve field elements, tower order e0 .. e11. */
	#define MP_CRYPTO_BLS12_381_GT 576
	#ifndef MP_CRYPTO_BLS12_381_SLOTS
		#define MP_CRYPTO_BLS12_381_SLOTS 1
	#endif

	/** @} */

	/**
	 * BLS12-381 G1, G2 and the optimal ate pairing.
	 * Encodings follow the CFRG / Zcash serialization: the top three bits
	 * of the first octet are the compression, infinity and y-sign flags.
	 * A field element that is not strictly below p is rejected.
	 * Hash-to-curve is not in this module.
	 */

	/** Compressed generator of G1. Writes nothing if out is missing. */
	void mp_crypto_bls12_381_g1_generator(uint8_t *out);
	/** Compressed generator of G2. Writes nothing if out is missing. */
	void mp_crypto_bls12_381_g2_generator(uint8_t *out);

	/**
	 * Decode a compressed (48) or uncompressed (96) G1 point.
	 * On YES, x and y receive the affine coordinates when they are not NULL,
	 * and *inf is YES for the point at infinity. Off-curve points, a
	 * non-canonical coordinate, a flag that does not match the length, and
	 * a compressed encoding whose x is not a square are rejected.
	 * Subgroup membership is mp_crypto_bls12_381_g1_subgroup().
	 */
	mp_bool_t mp_crypto_bls12_381_g1_decode(const uint8_t *in, unsigned int len, uint8_t *x, uint8_t *y, mp_bool_t *inf);
	mp_bool_t mp_crypto_bls12_381_g2_decode(const uint8_t *in, unsigned int len, uint8_t *x, uint8_t *y, mp_bool_t *inf);

	/**
	 * Encode affine G1. len is 48 (compressed) or 96 (uncompressed).
	 * inf YES writes the infinity encoding and ignores x and y.
	 */
	mp_bool_t mp_crypto_bls12_381_g1_encode(uint8_t *out, unsigned int len, const uint8_t *x, const uint8_t *y, mp_bool_t inf);
	mp_bool_t mp_crypto_bls12_381_g2_encode(uint8_t *out, unsigned int len, const uint8_t *x, const uint8_t *y, mp_bool_t inf);

	/** YES when the encoding is a curve point, including infinity. */
	mp_bool_t mp_crypto_bls12_381_g1_on_curve(const uint8_t *in, unsigned int len);
	mp_bool_t mp_crypto_bls12_381_g2_on_curve(const uint8_t *in, unsigned int len);
	/** YES when the point is on the curve and [r]P is infinity. */
	mp_bool_t mp_crypto_bls12_381_g1_subgroup(const uint8_t *in, unsigned int len);
	mp_bool_t mp_crypto_bls12_381_g2_subgroup(const uint8_t *in, unsigned int len);

	/** out is compressed. a and b may be compressed or uncompressed. */
	mp_bool_t mp_crypto_bls12_381_g1_add(uint8_t *out, const uint8_t *a, unsigned int alen, const uint8_t *b, unsigned int blen);
	mp_bool_t mp_crypto_bls12_381_g2_add(uint8_t *out, const uint8_t *a, unsigned int alen, const uint8_t *b, unsigned int blen);

	/**
	 * out = k * P, compressed. k is 32 octets, reduced only by rejection:
	 * k >= r is refused. k = 0 writes infinity. P is public.
	 */
	mp_bool_t mp_crypto_bls12_381_g1_mul_public(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen);
	mp_bool_t mp_crypto_bls12_381_g2_mul_public(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen);
	/**
	 * Same product as mul_public. With MP_CRYPTO_SCA the scalar is
	 * k + m*r and the base is scaled by a fresh field element. Missing
	 * mask entropy returns NO and writes nothing.
	 */
	mp_bool_t mp_crypto_bls12_381_g1_mul_secret(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen);
	mp_bool_t mp_crypto_bls12_381_g2_mul_secret(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen);

	/**
	 * Optimal ate pairing e(P, Q). P and Q must decode and lie in the
	 * prime-order subgroups. Infinity on either side writes 1 in GT.
	 * gt is 576 octets, twelve big-endian field elements in tower order.
	 * FALSE, gt untouched, when a point is rejected.
	 */
	mp_bool_t mp_crypto_bls12_381_pairing(uint8_t *gt, const uint8_t *p, unsigned int plen, const uint8_t *q, unsigned int qlen);

#endif
#endif
