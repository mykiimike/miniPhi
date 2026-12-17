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
#ifdef SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519

#ifndef _HAVE_MP_COMMON_EDWARDS25519_H
	#define _HAVE_MP_COMMON_EDWARDS25519_H

	#include <stdint.h>
	#ifdef MP_CRYPTO_SCA
		#include <crypto/mask.h>
	#endif

	/**
	 * @defgroup mpCommonEdwards25519
	 * @{
	 */

	typedef int64_t mp_crypto_ed25519_fe[16];

	typedef struct {
		mp_crypto_ed25519_fe x, y, z, t;
	} mp_crypto_ed25519_ge;

	/** One operation. d, base and ready are filled once. said is the fuse notice. */
	typedef struct mp_crypto_ed25519_ws {
		mp_crypto_ed25519_fe d, d2, sqrtm1;
		mp_crypto_ed25519_ge base;
		int ready;
		mp_crypto_ed25519_fe t[8];
		mp_crypto_ed25519_fe u[4];
		mp_crypto_ed25519_fe powb, powr, powt;
		mp_crypto_ed25519_ge acc, sum, bb, A, R;
		mp_bool_t said;
	} mp_crypto_ed25519_ws;

	/** @} */

	/** A workspace for the whole signature. The caller wipes it before giving it back. */
	mp_crypto_lock_t mp_crypto_ed25519_ws_take(mp_crypto_ed25519_ws **out);
	void mp_crypto_ed25519_ws_give(mp_crypto_ed25519_ws *ws, mp_crypto_lock_t key);
	void mp_crypto_ed25519_wipe(mp_crypto_ed25519_ws *ws);
	/** Fills d and the base point the first time this workspace is used. */
	void mp_crypto_ed25519_ready(mp_crypto_ed25519_ws *ws);
	void mp_crypto_ed25519_add(mp_crypto_ed25519_ws *ws, mp_crypto_ed25519_ge *r, const mp_crypto_ed25519_ge *p, const mp_crypto_ed25519_ge *q);
	void mp_crypto_ed25519_scalarmult(mp_crypto_ed25519_ws *ws, mp_crypto_ed25519_ge *r, const uint8_t s[32], const mp_crypto_ed25519_ge *base);
	void mp_crypto_ed25519_encode(mp_crypto_ed25519_ws *ws, uint8_t out[32], const mp_crypto_ed25519_ge *p);
	/** 1 on a canonical point, 0 otherwise. */
	int mp_crypto_ed25519_decode(mp_crypto_ed25519_ws *ws, mp_crypto_ed25519_ge *r, const uint8_t in[32]);
	void mp_crypto_ed25519_reduce(uint8_t out[32], const uint8_t *in, unsigned int len);
	void mp_crypto_ed25519_muladd(uint8_t out[32], const uint8_t *a, const uint8_t *b, const uint8_t *c);
	/** 1 when s is strictly below L. */
	int mp_crypto_ed25519_lt_L(const uint8_t s[32]);
	#ifndef MP_CRYPTO_SCA
		/** RFC 8032 clamp: clear the low 3 bits, clear bit 255, set bit 254. */
		void mp_crypto_ed25519_clamp(uint8_t s[32]);
	#endif
	#ifdef MP_CRYPTO_SCA
		void mp_crypto_ed25519_add_mod(uint8_t out[32], const uint8_t *a, const uint8_t *b);
		/** out = a - b mod L. a and b stay separate shares. */
		void mp_crypto_ed25519_sub_mod(uint8_t out[32], const uint8_t *a, const uint8_t *b);
		/**
		 * Boolean shares below 2^bits to additive shares mod L. FALSE leaves
		 * r0 and r1 unwritten. The caller owns rng.
		 */
		mp_ret_t mp_crypto_ed25519_shares_mod(mp_crypto_mask_rng_t *rng, uint8_t r0[32], uint8_t r1[32], const uint8_t *b0, const uint8_t *b1, unsigned int nbytes, unsigned int bits);
		/** k*a0 and k*a1 mod L. k is public. */
		void mp_crypto_ed25519_mul_shares(mp_crypto_mask_rng_t *rng, uint8_t p0[32], uint8_t p1[32], const uint8_t k[32], const uint8_t a0[32], const uint8_t a1[32]);
		/** s0*B + s1*B. r is not ws->R or ws->A. */
		void mp_crypto_ed25519_sum_base(mp_crypto_ed25519_ws *ws, mp_crypto_ed25519_ge *r, mp_crypto_mask_rng_t *rng, const uint8_t s0[32], const uint8_t s1[32]);
		/** s0*P + s1*P. r is not ws->R or ws->A. P may be any point. */
		void mp_crypto_ed25519_sum_point(mp_crypto_ed25519_ws *ws, mp_crypto_ed25519_ge *r, mp_crypto_mask_rng_t *rng, const uint8_t s0[32], const uint8_t s1[32], const mp_crypto_ed25519_ge *p);
	#endif

	/* Field helpers for ristretto255. Same sixteen-limb representation as the curve. */
	void mp_crypto_ed25519_fe_0(mp_crypto_ed25519_fe o);
	void mp_crypto_ed25519_fe_1(mp_crypto_ed25519_fe o);
	/** RFC 7748 load: mask bit 255, no reduction modulo p. */
	void mp_crypto_ed25519_fe_frombytes(mp_crypto_ed25519_fe o, const uint8_t s[32]);
	/** Load 32 bytes with no mask. */
	void mp_crypto_ed25519_fe_load(mp_crypto_ed25519_fe o, const uint8_t s[32]);
	void mp_crypto_ed25519_fe_tobytes(uint8_t out[32], const mp_crypto_ed25519_fe a);
	void mp_crypto_ed25519_fe_add(mp_crypto_ed25519_fe o, const mp_crypto_ed25519_fe a, const mp_crypto_ed25519_fe b);
	void mp_crypto_ed25519_fe_sub(mp_crypto_ed25519_fe o, const mp_crypto_ed25519_fe a, const mp_crypto_ed25519_fe b);
	void mp_crypto_ed25519_fe_mul(mp_crypto_ed25519_fe o, const mp_crypto_ed25519_fe a, const mp_crypto_ed25519_fe b);
	void mp_crypto_ed25519_fe_sq(mp_crypto_ed25519_fe o, const mp_crypto_ed25519_fe a);
	void mp_crypto_ed25519_fe_neg(mp_crypto_ed25519_ws *ws, mp_crypto_ed25519_fe o, const mp_crypto_ed25519_fe a);
	void mp_crypto_ed25519_fe_pow(mp_crypto_ed25519_ws *ws, mp_crypto_ed25519_fe o, const mp_crypto_ed25519_fe base, const uint8_t exp[32]);
	int mp_crypto_ed25519_fe_eq(const mp_crypto_ed25519_fe a, const mp_crypto_ed25519_fe b);
	int mp_crypto_ed25519_fe_is0(const mp_crypto_ed25519_fe a);
	/** 1 when the canonical representative is odd. */
	int mp_crypto_ed25519_fe_isneg(const mp_crypto_ed25519_fe a);
	void mp_crypto_ed25519_fe_cmov(mp_crypto_ed25519_fe d, const mp_crypto_ed25519_fe s, int bit);
	void mp_crypto_ed25519_fe_abs(mp_crypto_ed25519_ws *ws, mp_crypto_ed25519_fe o, const mp_crypto_ed25519_fe a);
	/** 1 when the 32-byte little-endian integer is strictly below p. */
	int mp_crypto_ed25519_lt_p(const uint8_t s[32]);
	void mp_crypto_ed25519_ident(mp_crypto_ed25519_ge *r);

#endif
#endif
