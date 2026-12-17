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
#ifdef SUPPORT_COMMON_CRYPTO_ECC_WEIERSTRASS

#ifndef _HAVE_MP_COMMON_WEIERSTRASS_H
	#define _HAVE_MP_COMMON_WEIERSTRASS_H

	#include <stdint.h>

	/**
	 * @defgroup mpCommonWeierstrass
	 * @{
	 */

	/**
	 * Largest field this slice carries, in 32-bit limbs. P-256 is 8 and
	 * P-384 is 12. Selecting ECDSA P-521 raises the cap to 17: a product
	 * is 34 words, which is exactly the bignum scratch without RSA.
	 * Brainpool P-512 is 16 limbs; a 32-word product fits that same
	 * scratch. P-256 and P-384 keep the 12-limb workspace when neither
	 * P-521 nor Brainpool P-512 is built.
	 */
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521)
		#define MP_CRYPTO_WEIERSTRASS_LIMBS 17
	#elif defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1)
		#define MP_CRYPTO_WEIERSTRASS_LIMBS 16
	#else
		#define MP_CRYPTO_WEIERSTRASS_LIMBS 12
	#endif
	/** SEC1 public-key check. The only flag this slice accepts. */
	#define MP_CRYPTO_WEIERSTRASS_PUB 1u
	/** Workspaces. A caller waits when every one is held on another core. */
	#ifndef MP_CRYPTO_WEIERSTRASS_SLOTS
		#define MP_CRYPTO_WEIERSTRASS_SLOTS 1
	#endif

	typedef struct mp_crypto_weierstrass_curve_s {
		const uint32_t *p;
		const uint32_t *n;
		const uint32_t *b;
		const uint32_t *gx;
		const uint32_t *gy;
		int words;
		int bits;
		int bytes;
		/** Little-endian field element, curve->words limbs. NULL means a = -3. */
		const uint32_t *a;
	} mp_crypto_weierstrass_curve_t;

	/** @} */

	/**
	 * NIST P-256, secp256k1, P-384, P-521 when that signature is selected,
	 * and RFC 5639 brainpoolP256r1, brainpoolP384r1 and brainpoolP512r1
	 * when the matching ECDSA module is selected. Short Weierstrass,
	 * cofactor 1. a is -3 unless the curve sets a (secp256k1 stores eight
	 * zero limbs; each Brainpool curve stores its own a). Limbs are
	 * little-endian. The curves are public. P-521 is 521 bits in 66
	 * octets: the top limb is short.
	 */
	const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_p256(void);
	const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_secp256k1(void);
	const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_p384(void);
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521)
		const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_p521(void);
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP256R1)
		const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_brainpoolp256r1(void);
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP384R1)
		const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_brainpoolp384r1(void);
	#endif
	#if defined(SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_BRAINPOOLP512R1)
		const mp_crypto_weierstrass_curve_t *mp_crypto_weierstrass_brainpoolp512r1(void);
	#endif
	/** Generator as two big-endian field elements. Writes nothing if curve or a buffer is missing. */
	void mp_crypto_weierstrass_base(const mp_crypto_weierstrass_curve_t *curve, uint8_t *x, uint8_t *y);
	/**
	 * SEC1 3.2.2.1 for a cofactor-1 curve, raw coordinates: both integers are
	 * in [0, p) and y^2 = x^3 + a*x + b, with a = -3 when curve->a is NULL.
	 * A coordinate that is not shorter than
	 * the field is not reduced before the compare, so p itself is rejected.
	 * n*Q = O is not computed: every non-identity point of these curves has
	 * order n. The YES/NO result is public. MP_CRYPTO_WEIERSTRASS_SLOTS
	 * workspaces run at once; a caller waits instead of failing.
	 */
	mp_bool_t mp_crypto_weierstrass_affine_ok(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *x, const uint8_t *y);
	/**
	 * SEC1 octet string. flags must be MP_CRYPTO_WEIERSTRASS_PUB. Accepts only
	 * uncompressed 0x04 || X || Y of the field width. Rejects the point at
	 * infinity (0x00), compressed and hybrid forms, a short or long buffer,
	 * a non-canonical coordinate, and a point off the curve. On YES, x and y
	 * receive the coordinates when they are not NULL.
	 */
	mp_bool_t mp_crypto_weierstrass_sec1_ok(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *buf, unsigned int len, unsigned int flags, uint8_t *x, uint8_t *y);
	/** 1 when k is curve->bytes long in value and 0 < k < n. k is that width. */
	mp_bool_t mp_crypto_weierstrass_scalar_ok(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *k);
	/**
	 * out = k * (x, y). k is big-endian, at most two field elements, and is
	 * reduced mod n. FALSE, and the outputs stay untouched, when the point
	 * is rejected, k reduces to 0, or the sum is the point at infinity.
	 * The ladder walks every bit of the field octet string. That equals
	 * curve->bits for P-256 and P-384. P-521 is 528 steps: the top seven
	 * bits of a canonical encoding are zero. k and the point are public:
	 * verification uses this. A secret scalar is mp_crypto_weierstrass_mul_secret().
	 */
	mp_bool_t mp_crypto_weierstrass_mul_public(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *k, unsigned int klen, const uint8_t *x, const uint8_t *y, uint8_t *outx, uint8_t *outy);
	/**
	 * Same point as mp_crypto_weierstrass_mul_public(). Without MP_CRYPTO_SCA
	 * that is the function that runs. With MP_CRYPTO_SCA the scalar is
	 * k + m*n for a fresh nonzero 32-bit m, on a base scaled by a fresh
	 * nonzero field element, and a missing mask generator returns FALSE
	 * without writing. The plain ladder is not used on this entry.
	 */
	mp_bool_t mp_crypto_weierstrass_mul_secret(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *k, unsigned int klen, const uint8_t *x, const uint8_t *y, uint8_t *outx, uint8_t *outy);
	#ifdef MP_CRYPTO_SCA
		#include <crypto/mask.h>
		/**
		 * out = (k0+k1)*G. Each share is little-endian, curve->words limbs,
		 * already in 0..n-1. The caller owns rng and has started it; this
		 * does not call mp_crypto_mask_start and does not recombine the
		 * shares. Each ladder is share+m*n on a freshly scaled generator.
		 * FALSE, outputs untouched, when rng is missing or the sum is infinity.
		 */
		mp_bool_t mp_crypto_weierstrass_base_shares(const mp_crypto_weierstrass_curve_t *curve, const uint32_t *k0, const uint32_t *k1, mp_crypto_mask_rng_t *rng, uint8_t *outx, uint8_t *outy);
	#endif
	/**
	 * out = u1*G + u2*Q. Q is checked with mp_crypto_weierstrass_affine_ok().
	 * FALSE when Q is rejected or the sum is the point at infinity. u1 and u2
	 * are public (an ECDSA verify). Outputs stay untouched on failure.
	 */
	mp_bool_t mp_crypto_weierstrass_lincomb(const mp_crypto_weierstrass_curve_t *curve, const uint8_t *u1, unsigned int u1len, const uint8_t *u2, unsigned int u2len, const uint8_t *qx, const uint8_t *qy, uint8_t *outx, uint8_t *outy);

#endif
#endif
