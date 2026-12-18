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

#include <mp.h>

#if defined(SUPPORT_COMMON_CRYPTO_PERMUTATION_ASCON) && !defined(_MP_COMMON_CRYPTO_ASCONP_C)
#define _MP_COMMON_CRYPTO_ASCONP_C

#include "asconp.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonAsconP Ascon permutation

@ingroup mpCommon

@brief Ascon-p[n] (NIST SP 800-232 section 3)

Round i of an n-round permutation adds const[16-n+i] into the low byte of
word 2, applies the bitsliced 5-bit S-box, then Sigma. The clear function
is a public state. The shared function never recombines a word: AND goes
through mp_crypto_mask_and64, NOT flips share 0, and each linear step
finishes share 0 before a scrub and share 1. One share of word 2 is the
probe for the round.

@{
*/

/* Table 5, const[0] .. const[15]. Ascon-p[n] uses the last n of these. */
static const uint8_t _ascon_rc[MP_CRYPTO_ASCON_ROUNDS_MAX] = {
	0x3c, 0x2d, 0x1e, 0x0f, 0xf0, 0xe1, 0xd2, 0xc3,
	0xb4, 0xa5, 0x96, 0x87, 0x78, 0x69, 0x5a, 0x4b
};

/* (i + 1) mod 5, without a divide. */
static const unsigned int _ascon_next[5] = { 1u, 2u, 3u, 4u, 0u };

static uint64_t _ascon_w(uint64_t x) {
	return(mp_ct_barrier64(x));
}

/* n is 1..63. A shift of 0 or 64 is not used by Sigma. */
static uint64_t _ascon_rotr(uint64_t x, unsigned int n) {
	return(_ascon_w((x >> n) | (x << (64u - n))));
}

uint64_t mp_crypto_ascon_le(const uint8_t *p, unsigned int n) {
	uint64_t w = 0;
	unsigned int i;

	if(n > 8u)
		n = 8u;
	if(!p)
		return(0);
	for(i = 0; i < n; i++)
		w |= (uint64_t)p[i] << (i << 3);
	return(w);
}

void mp_crypto_ascon_le_put(uint8_t *p, unsigned int n, uint64_t w) {
	unsigned int i;

	if(!p)
		return;
	if(n > 8u)
		n = 8u;
	for(i = 0; i < n; i++)
		p[i] = (uint8_t)(w >> (i << 3));
}

static void _ascon_linear(uint64_t x[MP_CRYPTO_ASCON_WORDS]) {
	x[0] = _ascon_w(x[0] ^ _ascon_rotr(x[0], 19) ^ _ascon_rotr(x[0], 28));
	x[1] = _ascon_w(x[1] ^ _ascon_rotr(x[1], 61) ^ _ascon_rotr(x[1], 39));
	x[2] = _ascon_w(x[2] ^ _ascon_rotr(x[2], 1) ^ _ascon_rotr(x[2], 6));
	x[3] = _ascon_w(x[3] ^ _ascon_rotr(x[3], 10) ^ _ascon_rotr(x[3], 17));
	x[4] = _ascon_w(x[4] ^ _ascon_rotr(x[4], 7) ^ _ascon_rotr(x[4], 41));
}

static void _ascon_round(uint64_t s[MP_CRYPTO_ASCON_WORDS], uint8_t rc) {
	uint64_t x0, x1, x2, x3, x4;
	uint64_t t0, t1, t2, t3, t4;

	x0 = s[0];
	x1 = s[1];
	x2 = _ascon_w(s[2] ^ (uint64_t)rc);
	x3 = s[3];
	x4 = s[4];
	x0 = _ascon_w(x0 ^ x4);
	x4 = _ascon_w(x4 ^ x3);
	x2 = _ascon_w(x2 ^ x1);
	t0 = _ascon_w(~x0 & x1);
	t1 = _ascon_w(~x1 & x2);
	t2 = _ascon_w(~x2 & x3);
	t3 = _ascon_w(~x3 & x4);
	t4 = _ascon_w(~x4 & x0);
	x0 = _ascon_w(x0 ^ t1);
	x1 = _ascon_w(x1 ^ t2);
	x2 = _ascon_w(x2 ^ t3);
	x3 = _ascon_w(x3 ^ t4);
	x4 = _ascon_w(x4 ^ t0);
	x1 = _ascon_w(x1 ^ x0);
	x0 = _ascon_w(x0 ^ x4);
	x3 = _ascon_w(x3 ^ x2);
	x2 = _ascon_w(~x2);
	s[0] = x0;
	s[1] = x1;
	s[2] = x2;
	s[3] = x3;
	s[4] = x4;
	_ascon_linear(s);
	mp_crypto_wipe(&t0, sizeof(t0));
	mp_crypto_wipe(&t1, sizeof(t1));
	mp_crypto_wipe(&t2, sizeof(t2));
	mp_crypto_wipe(&t3, sizeof(t3));
	mp_crypto_wipe(&t4, sizeof(t4));
	mp_crypto_wipe(&x0, sizeof(x0));
	mp_crypto_wipe(&x1, sizeof(x1));
	mp_crypto_wipe(&x2, sizeof(x2));
	mp_crypto_wipe(&x3, sizeof(x3));
	mp_crypto_wipe(&x4, sizeof(x4));
}

mp_ret_t mp_crypto_ascon_permute(uint64_t s[MP_CRYPTO_ASCON_WORDS], unsigned int rounds) {
	unsigned int i;

	if(!s || rounds < MP_CRYPTO_ASCON_ROUNDS_MIN || rounds > MP_CRYPTO_ASCON_ROUNDS_MAX)
		return(FALSE);
	for(i = 0; i < rounds; i++)
		_ascon_round(s, _ascon_rc[MP_CRYPTO_ASCON_ROUNDS_MAX - rounds + i]);
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA

static void _ascon_linear_shares(mp_crypto_mask_rng_t *rng, uint64_t s[MP_CRYPTO_ASCON_WORDS][2]) {
	uint64_t x[MP_CRYPTO_ASCON_WORDS];
	unsigned int i, sh;

	for(sh = 0; sh < 2u; sh++) {
		for(i = 0; i < MP_CRYPTO_ASCON_WORDS; i++)
			x[i] = s[i][sh];
		_ascon_linear(x);
		for(i = 0; i < MP_CRYPTO_ASCON_WORDS; i++)
			s[i][sh] = x[i];
		mp_crypto_wipe(x, sizeof(x));
		if(sh == 0u)
			mp_crypto_mask_scrub(rng);
	}
}

/* Bitsliced S-box. NOT flips share 0. Each AND refreshes both operands:
 * and64 refreshes the second, and the first is refreshed here. */
static void _ascon_sbox_shares(mp_crypto_mask_rng_t *rng, uint64_t s[MP_CRYPTO_ASCON_WORDS][2]) {
	uint64_t n[MP_CRYPTO_ASCON_WORDS][2];
	uint64_t t[MP_CRYPTO_ASCON_WORDS][2];
	uint64_t y[2];
	unsigned int i, sh;

	for(sh = 0; sh < 2u; sh++) {
		s[0][sh] = _ascon_w(s[0][sh] ^ s[4][sh]);
		s[4][sh] = _ascon_w(s[4][sh] ^ s[3][sh]);
		s[2][sh] = _ascon_w(s[2][sh] ^ s[1][sh]);
		if(sh == 0u)
			mp_crypto_mask_scrub(rng);
	}
	for(i = 0; i < MP_CRYPTO_ASCON_WORDS; i++) {
		n[i][0] = _ascon_w(~s[i][0]);
		n[i][1] = s[i][1];
		mp_crypto_mask_refresh64(rng, n[i]);
	}
	for(i = 0; i < MP_CRYPTO_ASCON_WORDS; i++) {
		unsigned int j = _ascon_next[i];

		y[0] = s[j][0];
		y[1] = s[j][1];
		mp_crypto_mask_and64(rng, t[i], n[i], y);
		mp_crypto_wipe(y, sizeof(y));
	}
	for(sh = 0; sh < 2u; sh++) {
		s[0][sh] = _ascon_w(s[0][sh] ^ t[1][sh]);
		s[1][sh] = _ascon_w(s[1][sh] ^ t[2][sh]);
		s[2][sh] = _ascon_w(s[2][sh] ^ t[3][sh]);
		s[3][sh] = _ascon_w(s[3][sh] ^ t[4][sh]);
		s[4][sh] = _ascon_w(s[4][sh] ^ t[0][sh]);
		if(sh == 0u)
			mp_crypto_mask_scrub(rng);
	}
	for(sh = 0; sh < 2u; sh++) {
		s[1][sh] = _ascon_w(s[1][sh] ^ s[0][sh]);
		s[0][sh] = _ascon_w(s[0][sh] ^ s[4][sh]);
		s[3][sh] = _ascon_w(s[3][sh] ^ s[2][sh]);
		if(sh == 0u)
			mp_crypto_mask_scrub(rng);
	}
	s[2][0] = _ascon_w(~s[2][0]);
	mp_crypto_wipe(n, sizeof(n));
	mp_crypto_wipe(t, sizeof(t));
}

static void _ascon_round_shares(mp_crypto_mask_rng_t *rng, uint64_t s[MP_CRYPTO_ASCON_WORDS][2], uint8_t rc) {
	s[2][0] = _ascon_w(s[2][0] ^ (uint64_t)rc);
	_ascon_sbox_shares(rng, s);
	_ascon_linear_shares(rng, s);
	/* Share 0 only. The next probe must not be share 1 of this word. */
	MP_CRYPTO_MASK_PROBE((uint32_t)s[2][0]);
	MP_CRYPTO_MASK_PROBE((uint32_t)(s[2][0] >> 32));
}

mp_ret_t mp_crypto_ascon_permute_shares(mp_crypto_mask_rng_t *rng, uint64_t s[MP_CRYPTO_ASCON_WORDS][2], unsigned int rounds) {
	unsigned int i;

	if(!rng || !s || rounds < MP_CRYPTO_ASCON_ROUNDS_MIN || rounds > MP_CRYPTO_ASCON_ROUNDS_MAX)
		return(FALSE);
	for(i = 0; i < rounds; i++)
		_ascon_round_shares(rng, s, _ascon_rc[MP_CRYPTO_ASCON_ROUNDS_MAX - rounds + i]);
	return(TRUE);
}

#endif

/** @} */

#endif
