/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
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
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA       *
 *                                                                         *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_TWOFISH

#include "twofish.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonTwofish Twofish

@ingroup mpCommon

@brief Twofish block cipher (AES submission), one block at a time

128-bit block, 16 Feistel rounds, keys of 128, 192 and 256 bits.
Little-endian words, input whitening and output whitening, as submitted
by Schneier, Kelsey, Whiting, Wagner, Hall and Ferguson. The caller owns
the context. There is no accelerator.

q0 and q1 are the submission permutations. Each is built from four 4-bit
boxes. Those boxes are Boolean circuits (the algebraic normal form below),
not a 16-byte or 256-byte table, and the key is not expanded into four
256-byte S-boxes. The context keeps the 40 subkey words and the compact
Reed-Solomon vector S. Every block evaluates q0/q1 with those key bytes.

MDS uses GF(2^8)/(x^8+x^6+x^5+x^3+1). The polynomial is 0x169; xtime
reduces with 0x69. Reed-Solomon uses GF(2^8)/(x^8+x^6+x^3+x^2+1),
polynomial 0x14d, xtime reduction 0x4d. The high bit of a field element
is secret, so the reduction is a mask. The matrix sum is XOR once the
products exist.

With MP_CRYPTO_SCA the same circuit runs on Boolean shares. A missing
mask entropy fails the operation; the plain circuit is not used. The 16
rounds depend on each other, so they are not shuffled.

@{
*/

#ifdef MP_CRYPTO_SCA
#define _TF_RNG mp_crypto_mask_rng_t *rng,
#define _TF_PASS rng,
#define _TF_AND(rng, z, a, b) mp_crypto_mask_and((rng), (z), (a), (b))
#define _TF_ADD(rng, z, a, b) mp_crypto_mask_add((rng), (z), (a), (b))
#else
#define _TF_RNG
#define _TF_PASS
#define _TF_AND(rng, z, a, b) do { (z)[0] = (a)[0] & (b)[0]; (z)[1] = 0; } while(0)
#define _TF_ADD(rng, z, a, b) do { (z)[0] = (a)[0] + (b)[0]; (z)[1] = 0; } while(0)
#endif

/* Low 8 bits of 0x169 and 0x14d. Bit 8 of the polynomial is the bit xtime shifts out. */
#define _TF_MDS_RED 0x69u
#define _TF_RS_RED 0x4du

/* Public ANF of one 4-bit box. Bit m of coeff[out] is the coefficient of
 * monomial m (bit i of m is input bit i; m = 0 is the constant 1). The
 * index is the monomial number, not the secret nibble. q0 then q1, and
 * within each the submission order t0, t1, t2, t3. */
static const uint16_t _tf_anf_q0[4][4] = {
	{ 0x608e, 0x46dc, 0x0814, 0x65d7 },
	{ 0x337c, 0x1853, 0x78d5, 0x6211 },
	{ 0x5753, 0x592d, 0x4714, 0x24bd },
	{ 0x5069, 0x6086, 0x3151, 0x56b3 },
};
static const uint16_t _tf_anf_q1[4][4] = {
	{ 0x0d14, 0x7c23, 0x5098, 0x329e },
	{ 0x4537, 0x6dae, 0x577a, 0x3482 },
	{ 0x5874, 0x56ec, 0x57b1, 0x24ea },
	{ 0x3571, 0x14df, 0x6d7c, 0x2de5 },
};

static const uint8_t _tf_mds_tab[4][4] = {
	{ 0x01, 0xef, 0x5b, 0x5b },
	{ 0x5b, 0xef, 0xef, 0x01 },
	{ 0xef, 0x5b, 0x01, 0xef },
	{ 0xef, 0x01, 0xef, 0x5b },
};
static const uint8_t _tf_rs_tab[4][8] = {
	{ 0x01, 0xa4, 0x55, 0x87, 0x5a, 0x58, 0xdb, 0x9e },
	{ 0xa4, 0x56, 0x82, 0xf3, 0x1e, 0xc6, 0x68, 0xe5 },
	{ 0x02, 0xa1, 0xfc, 0xc1, 0x47, 0xae, 0x3d, 0x19 },
	{ 0xa4, 0x55, 0x87, 0x5a, 0x58, 0xdb, 0x9e, 0x03 },
};

/* Pairs, then triples, then the degree-4 monomial. Each entry's factors are earlier. */
static const unsigned _tf_mono[11] = {
	3u, 5u, 6u, 9u, 10u, 12u, 7u, 11u, 13u, 14u, 15u
};

static int _tf_started(const mp_crypto_twofish_t *ctx) {
	return(ctx && (ctx->k64 == 2u || ctx->k64 == 3u || ctx->k64 == 4u));
}

static unsigned _tf_k_of(unsigned int keylen) {
	switch(keylen) {
	case 16u: return(2u);
	case 24u: return(3u);
	case 32u: return(4u);
	default: return(0u);
	}
}

static uint32_t _tf_load(const uint8_t *p) {
	return((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void _tf_store(uint8_t *p, uint32_t w) {
	p[0] = (uint8_t)w;
	p[1] = (uint8_t)(w >> 8);
	p[2] = (uint8_t)(w >> 16);
	p[3] = (uint8_t)(w >> 24);
}

static void _tf_sk_get(uint32_t w[2], const mp_crypto_twofish_t *ctx, unsigned i) {
#ifdef MP_CRYPTO_SCA
	w[0] = ctx->sk[i][0];
	w[1] = ctx->sk[i][1];
#else
	w[0] = ctx->sk[i];
	w[1] = 0;
#endif
}

static void _tf_sk_set(mp_crypto_twofish_t *ctx, unsigned i, const uint32_t w[2]) {
#ifdef MP_CRYPTO_SCA
	ctx->sk[i][0] = w[0];
	ctx->sk[i][1] = w[1];
#else
	ctx->sk[i] = w[0];
	(void)w[1];
#endif
}

static void _tf_s_get(uint32_t w[2], const mp_crypto_twofish_t *ctx, unsigned i) {
#ifdef MP_CRYPTO_SCA
	w[0] = ctx->s[i][0];
	w[1] = ctx->s[i][1];
#else
	w[0] = ctx->s[i];
	w[1] = 0;
#endif
}

static void _tf_s_set(mp_crypto_twofish_t *ctx, unsigned i, const uint32_t w[2]) {
#ifdef MP_CRYPTO_SCA
	ctx->s[i][0] = w[0];
	ctx->s[i][1] = w[1];
#else
	ctx->s[i] = w[0];
	(void)w[1];
#endif
}

static void _tf_rol(uint32_t y[2], const uint32_t x[2], unsigned n) {
	y[0] = (x[0] << n) | (x[0] >> (32u - n));
	y[1] = (x[1] << n) | (x[1] >> (32u - n));
}

static void _tf_ror1(uint32_t y[2], const uint32_t x[2]) {
	y[0] = (x[0] >> 1) | (x[0] << 31);
	y[1] = (x[1] >> 1) | (x[1] << 31);
}

/* A shared 0/1 bit selects x or zero. Non-SCA uses mp_ct_mask. SCA ANDs. */
static void _tf_select(_TF_RNG uint32_t z[2], const uint32_t x[2], const uint32_t bit[2]) {
#ifdef MP_CRYPTO_SCA
	uint32_t m[2];
	unsigned s;

	for(s = 0; s < 2u; s++) {
		uint32_t h = bit[s] & 1u;

		h |= h << 1;
		h |= h << 2;
		h |= h << 4;
		h |= h << 8;
		h |= h << 16;
		m[s] = h;
	}
	mp_crypto_mask_and(rng, z, x, m);
	mp_crypto_wipe(m, sizeof(m));
#else
	z[0] = x[0] & mp_ct_mask(bit[0]);
	z[1] = 0;
#endif
}

static void _tf_nibble(_TF_RNG uint32_t y[4][2], const uint32_t x[4][2], const uint16_t coeff[4]) {
	uint32_t p[16][2];
	unsigned m, o, s, n;

	for(m = 0; m < 16u; m++) {
		p[m][0] = 0;
		p[m][1] = 0;
	}
	p[0][0] = 1u;
	for(n = 0; n < 4u; n++) {
		p[1u << n][0] = x[n][0] & 1u;
		p[1u << n][1] = x[n][1] & 1u;
	}
	for(n = 0; n < 11u; n++) {
		unsigned low;

		m = _tf_mono[n];
		low = m & (0u - m);
		_TF_AND(rng, p[m], p[low], p[m ^ low]);
	}
	for(o = 0; o < 4u; o++) {
		y[o][0] = 0;
		y[o][1] = 0;
		for(m = 0; m < 16u; m++) {
			if((coeff[o] >> m) & 1u) {
				for(s = 0; s < 2u; s++)
					y[o][s] ^= p[m][s] & 1u;
			}
		}
	}
	mp_crypto_wipe(p, sizeof(p));
}

/* which is 0 for q0 and 1 for q1. It is the public byte lane, not a secret. */
static void _tf_q(_TF_RNG uint32_t y[2], const uint32_t x[2], int which) {
	const uint16_t (*anf)[4] = which ? _tf_anf_q1 : _tf_anf_q0;
	uint32_t hi[4][2], lo[4][2], t[4][2], u[4][2];
	unsigned i, s;

	for(i = 0; i < 4u; i++) {
		for(s = 0; s < 2u; s++) {
			lo[i][s] = (x[s] >> i) & 1u;
			hi[i][s] = (x[s] >> (i + 4u)) & 1u;
		}
	}
	for(i = 0; i < 4u; i++) {
		for(s = 0; s < 2u; s++)
			t[i][s] = hi[i][s] ^ lo[i][s];
	}
	for(i = 0; i < 4u; i++) {
		for(s = 0; s < 2u; s++) {
			uint32_t ror = lo[(i + 1u) & 3u][s];
			uint32_t m8 = (i == 3u) ? hi[0][s] : 0u;

			u[i][s] = hi[i][s] ^ ror ^ m8;
		}
	}
	_tf_nibble(_TF_PASS hi, t, anf[0]);
	_tf_nibble(_TF_PASS lo, u, anf[1]);
	for(i = 0; i < 4u; i++) {
		for(s = 0; s < 2u; s++)
			t[i][s] = hi[i][s] ^ lo[i][s];
	}
	for(i = 0; i < 4u; i++) {
		for(s = 0; s < 2u; s++) {
			uint32_t ror = lo[(i + 1u) & 3u][s];
			uint32_t m8 = (i == 3u) ? hi[0][s] : 0u;

			u[i][s] = hi[i][s] ^ ror ^ m8;
		}
	}
	_tf_nibble(_TF_PASS hi, t, anf[2]);
	_tf_nibble(_TF_PASS lo, u, anf[3]);
	y[0] = 0;
	y[1] = 0;
	for(i = 0; i < 4u; i++) {
		for(s = 0; s < 2u; s++) {
			y[s] |= (hi[i][s] & 1u) << i;
			y[s] |= (lo[i][s] & 1u) << (i + 4u);
		}
	}
	mp_crypto_wipe(hi, sizeof(hi));
	mp_crypto_wipe(lo, sizeof(lo));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(u, sizeof(u));
}

static void _tf_xtime(_TF_RNG uint32_t y[2], const uint32_t a[2], uint32_t red) {
	uint32_t bit[2], poly[2], prod[2];
	unsigned s;

	bit[0] = (a[0] >> 7) & 1u;
	bit[1] = (a[1] >> 7) & 1u;
	poly[0] = red;
	poly[1] = 0;
	_tf_select(_TF_PASS prod, poly, bit);
	for(s = 0; s < 2u; s++)
		y[s] = ((a[s] << 1) & 0xfeu) ^ (prod[s] & 0xffu);
	mp_crypto_wipe(bit, sizeof(bit));
	mp_crypto_wipe(poly, sizeof(poly));
	mp_crypto_wipe(prod, sizeof(prod));
}

static void _tf_gfmul(_TF_RNG uint32_t z[2], const uint32_t a[2], const uint32_t b[2], uint32_t red) {
	uint32_t r[2], x[2], bit[2], prod[2], nxt[2];
	unsigned i, s;

	r[0] = 0;
	r[1] = 0;
	x[0] = a[0] & 0xffu;
	x[1] = a[1] & 0xffu;
	for(i = 0; i < 8u; i++) {
		bit[0] = (b[0] >> i) & 1u;
		bit[1] = (b[1] >> i) & 1u;
		_tf_select(_TF_PASS prod, x, bit);
		for(s = 0; s < 2u; s++)
			r[s] ^= prod[s] & 0xffu;
		_tf_xtime(_TF_PASS nxt, x, red);
		x[0] = nxt[0];
		x[1] = nxt[1];
	}
	z[0] = r[0] & 0xffu;
	z[1] = r[1] & 0xffu;
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(bit, sizeof(bit));
	mp_crypto_wipe(prod, sizeof(prod));
	mp_crypto_wipe(nxt, sizeof(nxt));
}

static void _tf_mds(_TF_RNG uint32_t z[2], const uint32_t y[4][2]) {
	uint32_t acc[4][2], poly[2], prod[2];
	unsigned r, c, s;

	poly[0] = poly[1] = 0;
	prod[0] = prod[1] = 0;
	for(r = 0; r < 4u; r++) {
		acc[r][0] = 0;
		acc[r][1] = 0;
		for(c = 0; c < 4u; c++) {
			if(_tf_mds_tab[r][c] == 0x01u) {
				for(s = 0; s < 2u; s++)
					acc[r][s] ^= y[c][s] & 0xffu;
			}
			else {
				poly[0] = _tf_mds_tab[r][c];
				poly[1] = 0;
				_tf_gfmul(_TF_PASS prod, y[c], poly, _TF_MDS_RED);
				for(s = 0; s < 2u; s++)
					acc[r][s] ^= prod[s];
			}
		}
	}
	for(s = 0; s < 2u; s++)
		z[s] = (acc[0][s] & 0xffu)
			| ((acc[1][s] & 0xffu) << 8)
			| ((acc[2][s] & 0xffu) << 16)
			| ((acc[3][s] & 0xffu) << 24);
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(poly, sizeof(poly));
	mp_crypto_wipe(prod, sizeof(prod));
}

static void _tf_rs(_TF_RNG uint32_t z[2], const uint32_t b[8][2]) {
	uint32_t acc[4][2], poly[2], prod[2];
	unsigned r, c, s;

	poly[0] = poly[1] = 0;
	prod[0] = prod[1] = 0;
	for(r = 0; r < 4u; r++) {
		acc[r][0] = 0;
		acc[r][1] = 0;
		for(c = 0; c < 8u; c++) {
			if(_tf_rs_tab[r][c] == 0x01u) {
				for(s = 0; s < 2u; s++)
					acc[r][s] ^= b[c][s] & 0xffu;
			}
			else {
				poly[0] = _tf_rs_tab[r][c];
				poly[1] = 0;
				_tf_gfmul(_TF_PASS prod, b[c], poly, _TF_RS_RED);
				for(s = 0; s < 2u; s++)
					acc[r][s] ^= prod[s];
			}
		}
	}
	for(s = 0; s < 2u; s++)
		z[s] = (acc[0][s] & 0xffu)
			| ((acc[1][s] & 0xffu) << 8)
			| ((acc[2][s] & 0xffu) << 16)
			| ((acc[3][s] & 0xffu) << 24);
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(poly, sizeof(poly));
	mp_crypto_wipe(prod, sizeof(prod));
}

static void _tf_qxor(_TF_RNG uint32_t y[2], const uint32_t x[2], const uint32_t L[2], unsigned lane, int which) {
	uint32_t t[2], kb[2];
	unsigned sh = lane << 3;

	_tf_q(_TF_PASS t, x, which);
	kb[0] = (L[0] >> sh) & 0xffu;
	kb[1] = (L[1] >> sh) & 0xffu;
	y[0] = t[0] ^ kb[0];
	y[1] = t[1] ^ kb[1];
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(kb, sizeof(kb));
}

/* h(X, L). L[0] is the word closest to the MDS; L[k-1] is the first layer. */
static void _tf_h(_TF_RNG uint32_t z[2], const uint32_t x[2], const uint32_t L[][2], unsigned k) {
	uint32_t y[4][2], t[2], u[2];
	unsigned j, s;
	static const int qk4[4] = { 1, 0, 0, 1 };
	static const int qk3[4] = { 1, 1, 0, 0 };

	for(j = 0; j < 4u; j++) {
		unsigned sh = j << 3;

		for(s = 0; s < 2u; s++)
			y[j][s] = (x[s] >> sh) & 0xffu;
	}
	if(k == 4u) {
		for(j = 0; j < 4u; j++)
			_tf_qxor(_TF_PASS y[j], y[j], L[3], j, qk4[j]);
	}
	if(k >= 3u) {
		for(j = 0; j < 4u; j++)
			_tf_qxor(_TF_PASS y[j], y[j], L[2], j, qk3[j]);
	}
	/* byte 0: q1(q0(q0(y) ^ L1) ^ L0). The other bytes follow section 4.3.2. */
	_tf_q(_TF_PASS t, y[0], 0);
	t[0] ^= (L[1][0]) & 0xffu;
	t[1] ^= (L[1][1]) & 0xffu;
	_tf_q(_TF_PASS u, t, 0);
	u[0] ^= (L[0][0]) & 0xffu;
	u[1] ^= (L[0][1]) & 0xffu;
	_tf_q(_TF_PASS y[0], u, 1);

	_tf_q(_TF_PASS t, y[1], 1);
	t[0] ^= (L[1][0] >> 8) & 0xffu;
	t[1] ^= (L[1][1] >> 8) & 0xffu;
	_tf_q(_TF_PASS u, t, 0);
	u[0] ^= (L[0][0] >> 8) & 0xffu;
	u[1] ^= (L[0][1] >> 8) & 0xffu;
	_tf_q(_TF_PASS y[1], u, 0);

	_tf_q(_TF_PASS t, y[2], 0);
	t[0] ^= (L[1][0] >> 16) & 0xffu;
	t[1] ^= (L[1][1] >> 16) & 0xffu;
	_tf_q(_TF_PASS u, t, 1);
	u[0] ^= (L[0][0] >> 16) & 0xffu;
	u[1] ^= (L[0][1] >> 16) & 0xffu;
	_tf_q(_TF_PASS y[2], u, 1);

	_tf_q(_TF_PASS t, y[3], 1);
	t[0] ^= (L[1][0] >> 24) & 0xffu;
	t[1] ^= (L[1][1] >> 24) & 0xffu;
	_tf_q(_TF_PASS u, t, 1);
	u[0] ^= (L[0][0] >> 24) & 0xffu;
	u[1] ^= (L[0][1] >> 24) & 0xffu;
	_tf_q(_TF_PASS y[3], u, 0);

	_tf_mds(_TF_PASS z, y);
#ifdef MP_CRYPTO_SCA
	MP_CRYPTO_MASK_PROBE(z[0]);
#endif
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(u, sizeof(u));
}

/* g(X) = h(X, S) with S listed in reverse, so L[0] = S_{k-1}. */
static void _tf_g(_TF_RNG const mp_crypto_twofish_t *ctx, const uint32_t x[2], uint32_t z[2]) {
	uint32_t L[4][2];
	unsigned i, k = ctx->k64;

	for(i = 0; i < 4u; i++) {
		L[i][0] = 0;
		L[i][1] = 0;
	}
	for(i = 0; i < k; i++)
		_tf_s_get(L[i], ctx, k - 1u - i);
	_tf_h(_TF_PASS z, x, L, k);
	mp_crypto_wipe(L, sizeof(L));
}

static uint32_t _tf_rep(unsigned b) {
	uint32_t v = b & 0xffu;

	return(v | (v << 8) | (v << 16) | (v << 24));
}

static void _tf_bytes8(uint32_t b[8][2], const uint32_t lo[2], const uint32_t hi[2]) {
	unsigned c, s;

	for(c = 0; c < 4u; c++) {
		unsigned sh = c << 3;

		for(s = 0; s < 2u; s++) {
			b[c][s] = (lo[s] >> sh) & 0xffu;
			b[c + 4u][s] = (hi[s] >> sh) & 0xffu;
		}
	}
}

#ifdef MP_CRYPTO_SCA
static void _tf_refresh_all(mp_crypto_mask_rng_t *rng, mp_crypto_twofish_t *ctx) {
	unsigned i;

	for(i = 0; i < 40u; i++)
		mp_crypto_mask_refresh(rng, ctx->sk[i]);
	for(i = 0; i < 4u; i++)
		mp_crypto_mask_refresh(rng, ctx->s[i]);
	MP_CRYPTO_MASK_PROBE(ctx->sk[0][0]);
}

static void _tf_pub_in(mp_crypto_mask_rng_t *rng, uint32_t x[2], uint32_t word) {
	x[0] = word;
	x[1] = 0;
	mp_crypto_mask_refresh(rng, x);
}
#else
static void _tf_pub_in(uint32_t x[2], uint32_t word) {
	x[0] = word;
	x[1] = 0;
}
#endif

static void _tf_schedule(_TF_RNG mp_crypto_twofish_t *ctx, const uint8_t *key, unsigned k) {
	uint32_t M[8][2], Me[4][2], Mo[4][2], b[8][2], w[2], x[2];
	uint32_t A[2], B[2], Bh[2], sum[2], dbl[2], Kodd[2];
	unsigned i, s, n;

	n = k << 1;
	for(i = 0; i < 4u; i++) {
		Me[i][0] = Me[i][1] = 0;
		Mo[i][0] = Mo[i][1] = 0;
	}
	for(i = 0; i < 8u; i++) {
		M[i][0] = 0;
		M[i][1] = 0;
	}
	for(i = 0; i < n; i++) {
		M[i][0] = _tf_load(key + (i << 2));
		M[i][1] = 0;
#ifdef MP_CRYPTO_SCA
		mp_crypto_mask_refresh(rng, M[i]);
#endif
	}
	for(i = 0; i < k; i++) {
		_tf_bytes8(b, M[i << 1], M[(i << 1) + 1u]);
		_tf_rs(_TF_PASS w, b);
		_tf_s_set(ctx, i, w);
		for(s = 0; s < 2u; s++) {
			Me[i][s] = M[i << 1][s];
			Mo[i][s] = M[(i << 1) + 1u][s];
		}
	}
	for(i = 0; i < 20u; i++) {
		_tf_pub_in(_TF_PASS x, _tf_rep(i << 1));
		_tf_h(_TF_PASS A, x, Me, k);
		_tf_pub_in(_TF_PASS x, _tf_rep((i << 1) + 1u));
		_tf_h(_TF_PASS Bh, x, Mo, k);
		_tf_rol(B, Bh, 8u);
		_TF_ADD(rng, sum, A, B);
		_tf_sk_set(ctx, i << 1, sum);
		dbl[0] = B[0] << 1;
		dbl[1] = B[1] << 1;
		_TF_ADD(rng, sum, A, dbl);
		_tf_rol(Kodd, sum, 9u);
		_tf_sk_set(ctx, (i << 1) + 1u, Kodd);
	}
#ifdef MP_CRYPTO_SCA
	_tf_refresh_all(rng, ctx);
#endif
	mp_crypto_wipe(M, sizeof(M));
	mp_crypto_wipe(Me, sizeof(Me));
	mp_crypto_wipe(Mo, sizeof(Mo));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(A, sizeof(A));
	mp_crypto_wipe(B, sizeof(B));
	mp_crypto_wipe(Bh, sizeof(Bh));
	mp_crypto_wipe(sum, sizeof(sum));
	mp_crypto_wipe(dbl, sizeof(dbl));
	mp_crypto_wipe(Kodd, sizeof(Kodd));
}

static void _tf_f(_TF_RNG const mp_crypto_twofish_t *ctx, const uint32_t R0[2], const uint32_t R1[2], unsigned r, uint32_t F0[2], uint32_t F1[2]) {
	uint32_t T0[2], T1[2], rot[2], K[2], sum[2], dbl[2];

	_tf_g(_TF_PASS ctx, R0, T0);
	_tf_rol(rot, R1, 8u);
	_tf_g(_TF_PASS ctx, rot, T1);
	_tf_sk_get(K, ctx, 8u + (r << 1));
	_TF_ADD(rng, sum, T0, T1);
	_TF_ADD(rng, F0, sum, K);
	_tf_sk_get(K, ctx, 9u + (r << 1));
	dbl[0] = T1[0] << 1;
	dbl[1] = T1[1] << 1;
	_TF_ADD(rng, sum, T0, dbl);
	_TF_ADD(rng, F1, sum, K);
#ifdef MP_CRYPTO_SCA
	MP_CRYPTO_MASK_PROBE(F0[0]);
#endif
	mp_crypto_wipe(T0, sizeof(T0));
	mp_crypto_wipe(T1, sizeof(T1));
	mp_crypto_wipe(rot, sizeof(rot));
	mp_crypto_wipe(K, sizeof(K));
	mp_crypto_wipe(sum, sizeof(sum));
	mp_crypto_wipe(dbl, sizeof(dbl));
}

static void _tf_xorw(uint32_t z[2], const uint32_t a[2], const uint32_t b[2]) {
	z[0] = a[0] ^ b[0];
	z[1] = a[1] ^ b[1];
}

static void _tf_block(_TF_RNG mp_crypto_twofish_t *ctx, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1, int inv) {
	uint32_t R[4][2], F0[2], F1[2], K[2], n0[2], n1[2], n2[2], n3[2], tmp[2];
	unsigned i, s, r;

#ifdef MP_CRYPTO_SCA
	_tf_refresh_all(rng, ctx);
#endif
	for(i = 0; i < 4u; i++) {
		R[i][0] = _tf_load(in0 + (i << 2));
		R[i][1] = in1 ? _tf_load(in1 + (i << 2)) : 0u;
#ifdef MP_CRYPTO_SCA
		mp_crypto_mask_refresh(rng, R[i]);
#endif
	}
	if(!inv) {
		for(i = 0; i < 4u; i++) {
			_tf_sk_get(K, ctx, i);
			_tf_xorw(R[i], R[i], K);
		}
		for(r = 0; r < 16u; r++) {
			_tf_f(_TF_PASS ctx, R[0], R[1], r, F0, F1);
			for(s = 0; s < 2u; s++) {
				n2[s] = R[0][s];
				n3[s] = R[1][s];
				tmp[s] = R[2][s] ^ F0[s];
			}
			_tf_ror1(n0, tmp);
			_tf_rol(n1, R[3], 1u);
			for(s = 0; s < 2u; s++)
				n1[s] ^= F1[s];
			for(s = 0; s < 2u; s++) {
				R[0][s] = n0[s];
				R[1][s] = n1[s];
				R[2][s] = n2[s];
				R[3][s] = n3[s];
			}
#ifdef MP_CRYPTO_SCA
			MP_CRYPTO_MASK_PROBE(R[0][0]);
#endif
		}
		_tf_sk_get(K, ctx, 4u);
		_tf_xorw(n0, R[2], K);
		_tf_sk_get(K, ctx, 5u);
		_tf_xorw(n1, R[3], K);
		_tf_sk_get(K, ctx, 6u);
		_tf_xorw(n2, R[0], K);
		_tf_sk_get(K, ctx, 7u);
		_tf_xorw(n3, R[1], K);
	}
	else {
		_tf_sk_get(K, ctx, 6u);
		_tf_xorw(n0, R[2], K);
		_tf_sk_get(K, ctx, 7u);
		_tf_xorw(n1, R[3], K);
		_tf_sk_get(K, ctx, 4u);
		_tf_xorw(n2, R[0], K);
		_tf_sk_get(K, ctx, 5u);
		_tf_xorw(n3, R[1], K);
		for(s = 0; s < 2u; s++) {
			R[0][s] = n0[s];
			R[1][s] = n1[s];
			R[2][s] = n2[s];
			R[3][s] = n3[s];
		}
		for(r = 15u; r < 16u; r--) {
			_tf_f(_TF_PASS ctx, R[2], R[3], r, F0, F1);
			for(s = 0; s < 2u; s++) {
				n0[s] = R[2][s];
				n1[s] = R[3][s];
				tmp[s] = R[1][s] ^ F1[s];
			}
			_tf_rol(n2, R[0], 1u);
			for(s = 0; s < 2u; s++)
				n2[s] ^= F0[s];
			_tf_ror1(n3, tmp);
			for(s = 0; s < 2u; s++) {
				R[0][s] = n0[s];
				R[1][s] = n1[s];
				R[2][s] = n2[s];
				R[3][s] = n3[s];
			}
#ifdef MP_CRYPTO_SCA
			MP_CRYPTO_MASK_PROBE(R[0][0]);
#endif
		}
		for(i = 0; i < 4u; i++) {
			_tf_sk_get(K, ctx, i);
			_tf_xorw(R[i], R[i], K);
		}
		for(s = 0; s < 2u; s++) {
			n0[s] = R[0][s];
			n1[s] = R[1][s];
			n2[s] = R[2][s];
			n3[s] = R[3][s];
		}
	}
#ifdef MP_CRYPTO_SCA
	MP_CRYPTO_MASK_PROBE(n0[0]);
#endif
	_tf_store(out0, n0[0]);
	_tf_store(out0 + 4, n1[0]);
	_tf_store(out0 + 8, n2[0]);
	_tf_store(out0 + 12, n3[0]);
	if(out1) {
		_tf_store(out1, n0[1]);
		_tf_store(out1 + 4, n1[1]);
		_tf_store(out1 + 8, n2[1]);
		_tf_store(out1 + 12, n3[1]);
	}
	mp_crypto_wipe(R, sizeof(R));
	mp_crypto_wipe(F0, sizeof(F0));
	mp_crypto_wipe(F1, sizeof(F1));
	mp_crypto_wipe(K, sizeof(K));
	mp_crypto_wipe(n0, sizeof(n0));
	mp_crypto_wipe(n1, sizeof(n1));
	mp_crypto_wipe(n2, sizeof(n2));
	mp_crypto_wipe(n3, sizeof(n3));
	mp_crypto_wipe(tmp, sizeof(tmp));
}

/**
 * @brief Start a Twofish context
 *
 * @param[in] ctx Uninitialised context, or one already started
 * @param[in] key Key bytes (16, 24 or 32)
 * @param[in] keylen Length of key
 * @return TRUE when the key length is 16, 24 or 32. Under MP_CRYPTO_SCA,
 * FALSE when the mask generator has no entropy; the context is then wiped.
 * A rejected length leaves the context as it was.
 */
mp_ret_t mp_crypto_twofish_init(mp_crypto_twofish_t *ctx, const void *key, unsigned int keylen) {
	uint8_t raw[32];
	unsigned k, i;

	k = _tf_k_of(keylen);
	if(!ctx || !key || !k)
		return(FALSE);
	for(i = 0; i < keylen; i++)
		raw[i] = ((const uint8_t *)key)[i];
	for(; i < 32u; i++)
		raw[i] = 0;
	mp_crypto_wipe(ctx, sizeof(*ctx));
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;

		if(mp_crypto_mask_start(&rng) != TRUE) {
			mp_crypto_wipe(raw, sizeof(raw));
			mp_crypto_wipe(ctx, sizeof(*ctx));
			return(FALSE);
		}
		_tf_schedule(&rng, ctx, raw, k);
		mp_crypto_mask_stop(&rng);
	}
#else
	_tf_schedule(ctx, raw, k);
#endif
	ctx->k64 = k;
	mp_crypto_wipe(raw, sizeof(raw));
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA
unsigned int mp_crypto_twofish_block_shares(mp_crypto_twofish_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	if(!_tf_started(ctx) || !rng || !in0 || !out0 || !out1)
		return(0);
	_tf_block(rng, ctx, in0, in1, out0, out1, 0);
	return(MP_CRYPTO_TWOFISH_BLOCK);
}

unsigned int mp_crypto_twofish_block_inv_shares(mp_crypto_twofish_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, uint8_t *out0, uint8_t *out1) {
	if(!_tf_started(ctx) || !rng || !in0 || !out0 || !out1)
		return(0);
	_tf_block(rng, ctx, in0, in1, out0, out1, 1);
	return(MP_CRYPTO_TWOFISH_BLOCK);
}

static unsigned int _tf_pub(mp_crypto_twofish_t *ctx, const void *in, uint8_t *out, int inv) {
	uint8_t raw[MP_CRYPTO_TWOFISH_BLOCK], o0[MP_CRYPTO_TWOFISH_BLOCK], o1[MP_CRYPTO_TWOFISH_BLOCK];
	mp_crypto_mask_rng_t rng;
	unsigned int n, i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	for(i = 0; i < MP_CRYPTO_TWOFISH_BLOCK; i++)
		raw[i] = ((const uint8_t *)in)[i];
	n = inv ? mp_crypto_twofish_block_inv_shares(ctx, &rng, raw, NULL, o0, o1)
		: mp_crypto_twofish_block_shares(ctx, &rng, raw, NULL, o0, o1);
	if(n == MP_CRYPTO_TWOFISH_BLOCK) {
		/* One share of the published block. The XOR below is the
		 * ciphertext or plaintext the API returns. */
		MP_CRYPTO_MASK_PROBE((uint32_t)o0[0] | ((uint32_t)o0[1] << 8) | ((uint32_t)o0[2] << 16) | ((uint32_t)o0[3] << 24));
		for(i = 0; i < MP_CRYPTO_TWOFISH_BLOCK; i++)
			out[i] = (uint8_t)(o0[i] ^ o1[i]);
	}
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	mp_crypto_mask_stop(&rng);
	return(n);
}
#endif

/**
 * @brief Encrypt one block
 *
 * @param[in] ctx Started context
 * @param[in] in 16 bytes
 * @param[in] inlen Must be 16
 * @param[out] out 16 bytes, written only on success. May alias in.
 * @return 16, or 0 when the context was not started, inlen is not 16, or
 * the mask generator has no entropy. On 0, out is left unchanged.
 */
unsigned int mp_crypto_twofish_update_block(mp_crypto_twofish_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!_tf_started(ctx) || !in || !out || inlen != MP_CRYPTO_TWOFISH_BLOCK)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_tf_pub(ctx, in, out, 0));
#else
	{
		uint8_t raw[MP_CRYPTO_TWOFISH_BLOCK], buf[MP_CRYPTO_TWOFISH_BLOCK];
		unsigned i;

		for(i = 0; i < MP_CRYPTO_TWOFISH_BLOCK; i++)
			raw[i] = ((const uint8_t *)in)[i];
		_tf_block(ctx, raw, NULL, buf, NULL, 0);
		for(i = 0; i < MP_CRYPTO_TWOFISH_BLOCK; i++)
			out[i] = buf[i];
		mp_crypto_wipe(raw, sizeof(raw));
		mp_crypto_wipe(buf, sizeof(buf));
		return(MP_CRYPTO_TWOFISH_BLOCK);
	}
#endif
}

/**
 * @brief Decrypt one block
 *
 * @param[in] ctx Started context
 * @param[in] in 16 bytes
 * @param[in] inlen Must be 16
 * @param[out] out 16 bytes, written only on success. May alias in.
 * @return 16, or 0 when the context was not started, inlen is not 16, or
 * the mask generator has no entropy. On 0, out is left unchanged.
 */
unsigned int mp_crypto_twofish_update_block_inv(mp_crypto_twofish_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!_tf_started(ctx) || !in || !out || inlen != MP_CRYPTO_TWOFISH_BLOCK)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_tf_pub(ctx, in, out, 1));
#else
	{
		uint8_t raw[MP_CRYPTO_TWOFISH_BLOCK], buf[MP_CRYPTO_TWOFISH_BLOCK];
		unsigned i;

		for(i = 0; i < MP_CRYPTO_TWOFISH_BLOCK; i++)
			raw[i] = ((const uint8_t *)in)[i];
		_tf_block(ctx, raw, NULL, buf, NULL, 1);
		for(i = 0; i < MP_CRYPTO_TWOFISH_BLOCK; i++)
			out[i] = buf[i];
		mp_crypto_wipe(raw, sizeof(raw));
		mp_crypto_wipe(buf, sizeof(buf));
		return(MP_CRYPTO_TWOFISH_BLOCK);
	}
#endif
}

/**
 * @brief Drop a Twofish context
 *
 * @param[in] ctx Started context, or NULL
 */
void mp_crypto_twofish_free(mp_crypto_twofish_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

/**@}*/

#endif
