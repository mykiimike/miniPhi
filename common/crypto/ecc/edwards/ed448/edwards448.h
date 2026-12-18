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
#ifdef SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED448

#ifndef _HAVE_MP_COMMON_EDWARDS448_H
	#define _HAVE_MP_COMMON_EDWARDS448_H

	#include <stdint.h>
	#ifdef MP_CRYPTO_SCA
		#include <crypto/mask.h>
	#endif

	/**
	 * @defgroup mpCommonEdwards448
	 * @{
	 */

	typedef struct {
		uint32_t v[14];
	} mp_crypto_ed448_fe;

	typedef struct {
		mp_crypto_ed448_fe x, y, z;
	} mp_crypto_ed448_ge;

	/** One operation. d, base and ready are filled once. */
	typedef struct mp_crypto_ed448_ws {
		mp_crypto_ed448_fe d;
		mp_crypto_ed448_ge base;
		int ready;
		mp_crypto_ed448_fe t[10];
		mp_crypto_ed448_fe powb, powr, powt;
		mp_crypto_ed448_ge acc, sum, bb, A, R, P, Q;
	} mp_crypto_ed448_ws;

	/** @} */

	/** A workspace for the whole signature. The caller wipes it before giving it back. */
	mp_crypto_lock_t mp_crypto_ed448_ws_take(mp_crypto_ed448_ws **out);
	void mp_crypto_ed448_ws_give(mp_crypto_ed448_ws *ws, mp_crypto_lock_t key);
	void mp_crypto_ed448_wipe(mp_crypto_ed448_ws *ws);
	/** Fills d and the base point the first time this workspace is used. */
	void mp_crypto_ed448_ready(mp_crypto_ed448_ws *ws);
	void mp_crypto_ed448_add(mp_crypto_ed448_ws *ws, mp_crypto_ed448_ge *r, const mp_crypto_ed448_ge *p, const mp_crypto_ed448_ge *q);
	void mp_crypto_ed448_double(mp_crypto_ed448_ws *ws, mp_crypto_ed448_ge *r, const mp_crypto_ed448_ge *p);
	/** Fixed 456-step ladder. s is 57 bytes, little-endian. */
	void mp_crypto_ed448_scalarmult(mp_crypto_ed448_ws *ws, mp_crypto_ed448_ge *r, const uint8_t s[57], const mp_crypto_ed448_ge *base);
	void mp_crypto_ed448_encode(mp_crypto_ed448_ws *ws, uint8_t out[57], const mp_crypto_ed448_ge *p);
	/** 1 on a canonical point, 0 otherwise. */
	int mp_crypto_ed448_decode(mp_crypto_ed448_ws *ws, mp_crypto_ed448_ge *r, const uint8_t in[57]);
	/** Full reduction mod L. out is 57 bytes. len is public and at most 128. */
	void mp_crypto_ed448_reduce(uint8_t out[57], const uint8_t *in, unsigned int len);
	/** (a*b + c) mod L. Each input is 57 bytes and already below 2^512. */
	void mp_crypto_ed448_muladd(uint8_t out[57], const uint8_t *a, const uint8_t *b, const uint8_t *c);
	/** 1 when s is strictly below L. */
	int mp_crypto_ed448_lt_L(const uint8_t s[57]);
	#ifndef MP_CRYPTO_SCA
		/**
		 * RFC 8032 Ed448 prune: clear the two least significant bits, clear
		 * the last octet, set the top bit of the second-to-last octet.
		 */
		void mp_crypto_ed448_prune(uint8_t s[57]);
	#endif
	#ifdef MP_CRYPTO_SCA
		void mp_crypto_ed448_add_mod(uint8_t out[57], const uint8_t *a, const uint8_t *b);
		/** out = a - b mod L. a and b stay separate shares. */
		void mp_crypto_ed448_sub_mod(uint8_t out[57], const uint8_t *a, const uint8_t *b);
		/**
		 * Boolean shares below 2^bits to additive shares mod L. bits is at
		 * most 448 so one b2a_wide call fits. FALSE leaves r0 and r1 unwritten.
		 */
		mp_ret_t mp_crypto_ed448_shares_mod(mp_crypto_mask_rng_t *rng, uint8_t r0[57], uint8_t r1[57], const uint8_t *b0, const uint8_t *b1, unsigned int nbytes, unsigned int bits);
		/**
		 * 114-byte Boolean shares of a SHAKE256 digest to additive shares mod L.
		 * Two 456-bit halves, each fully reduced. FALSE leaves r0 and r1 unwritten.
		 */
		mp_ret_t mp_crypto_ed448_shares_digest(mp_crypto_mask_rng_t *rng, uint8_t r0[57], uint8_t r1[57], const uint8_t b0[114], const uint8_t b1[114]);
		/** k*a0 and k*a1 mod L. k is public. */
		void mp_crypto_ed448_mul_shares(mp_crypto_mask_rng_t *rng, uint8_t p0[57], uint8_t p1[57], const uint8_t k[57], const uint8_t a0[57], const uint8_t a1[57]);
		/** s0*B + s1*B. r is not ws->R or ws->A. */
		void mp_crypto_ed448_sum_base(mp_crypto_ed448_ws *ws, mp_crypto_ed448_ge *r, mp_crypto_mask_rng_t *rng, const uint8_t s0[57], const uint8_t s1[57]);
		/** s0*P + s1*P. r is not ws->R or ws->A. P may be any point. */
		void mp_crypto_ed448_sum_point(mp_crypto_ed448_ws *ws, mp_crypto_ed448_ge *r, mp_crypto_mask_rng_t *rng, const uint8_t s0[57], const uint8_t s1[57], const mp_crypto_ed448_ge *p);
	#endif

	/* Field helpers for decaf448. Same fourteen-limb representation as the curve. */
	void mp_crypto_ed448_fe_0(mp_crypto_ed448_fe *o);
	void mp_crypto_ed448_fe_1(mp_crypto_ed448_fe *o);
	/** Load 56 bytes and reduce once modulo p. */
	void mp_crypto_ed448_fe_load(mp_crypto_ed448_fe *o, const uint8_t s[56]);
	void mp_crypto_ed448_fe_tobytes(uint8_t out[56], const mp_crypto_ed448_fe *a);
	void mp_crypto_ed448_fe_add(mp_crypto_ed448_fe *o, const mp_crypto_ed448_fe *a, const mp_crypto_ed448_fe *b);
	void mp_crypto_ed448_fe_sub(mp_crypto_ed448_fe *o, const mp_crypto_ed448_fe *a, const mp_crypto_ed448_fe *b);
	void mp_crypto_ed448_fe_mul(mp_crypto_ed448_fe *o, const mp_crypto_ed448_fe *a, const mp_crypto_ed448_fe *b);
	void mp_crypto_ed448_fe_sq(mp_crypto_ed448_fe *o, const mp_crypto_ed448_fe *a);
	void mp_crypto_ed448_fe_neg(mp_crypto_ed448_fe *o, const mp_crypto_ed448_fe *a);
	void mp_crypto_ed448_fe_inv(mp_crypto_ed448_ws *ws, mp_crypto_ed448_fe *o, const mp_crypto_ed448_fe *a);
	void mp_crypto_ed448_fe_pow(mp_crypto_ed448_ws *ws, mp_crypto_ed448_fe *o, const mp_crypto_ed448_fe *base, const uint8_t exp[56]);
	int mp_crypto_ed448_fe_eq(const mp_crypto_ed448_fe *a, const mp_crypto_ed448_fe *b);
	int mp_crypto_ed448_fe_is0(const mp_crypto_ed448_fe *a);
	/** 1 when the canonical representative is odd. */
	int mp_crypto_ed448_fe_isneg(const mp_crypto_ed448_fe *a);
	void mp_crypto_ed448_fe_cmov(mp_crypto_ed448_fe *d, const mp_crypto_ed448_fe *s, int bit);
	void mp_crypto_ed448_fe_abs(mp_crypto_ed448_fe *o, const mp_crypto_ed448_fe *a);
	/** 1 when the 56-byte little-endian integer is strictly below p. */
	int mp_crypto_ed448_lt_p(const uint8_t s[56]);
	void mp_crypto_ed448_ident(mp_crypto_ed448_ge *r);

#endif
#endif
