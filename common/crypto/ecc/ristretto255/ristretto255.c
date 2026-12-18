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

#ifdef SUPPORT_COMMON_CRYPTO_ECC_RISTRETTO255

#include <crypto/ct.h>
#include <crypto/mask.h>
#include <crypto/edwards25519.h>
#include <crypto/ristretto255.h>

typedef mp_crypto_ed25519_fe rfe;
typedef mp_crypto_ed25519_ge rge;

/* (p-5)/8, little-endian, for SQRT_RATIO_M1. */
static const uint8_t _exp_p58[32] = {
	0xfd, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f,
};
static const uint8_t _sqrt_ad_m1[32] = {
	0x1b, 0x2e, 0x7b, 0x49, 0xa0, 0xf6, 0x97, 0x7e, 0xbd, 0x54, 0x78, 0x1b, 0x0c, 0x8e, 0x9d, 0xaf,
	0xfd, 0xd1, 0xf5, 0x31, 0xc9, 0xfc, 0x3c, 0x0f, 0xac, 0x48, 0x83, 0x2b, 0xbf, 0x31, 0x69, 0x37,
};
static const uint8_t _invsqrt_a_m_d[32] = {
	0xea, 0x40, 0x5d, 0x80, 0xaa, 0xfd, 0xc8, 0x99, 0xbe, 0x72, 0x41, 0x5a, 0x17, 0x16, 0x2f, 0x9d,
	0x40, 0xd8, 0x01, 0xfe, 0x91, 0x7b, 0xc2, 0x16, 0xa2, 0xfc, 0xaf, 0xcf, 0x05, 0x89, 0x6c, 0x78,
};
static const uint8_t _one_m_d_sq[32] = {
	0x76, 0xc1, 0x5f, 0x94, 0xc1, 0x09, 0x7c, 0xe2, 0x0f, 0x35, 0x5e, 0xcd, 0x38, 0xa1, 0x81, 0x2c,
	0xe4, 0xdf, 0x70, 0xbe, 0xdd, 0xab, 0x94, 0x99, 0xd7, 0xe0, 0xb3, 0xb2, 0xa8, 0x72, 0x90, 0x02,
};
static const uint8_t _d_m_one_sq[32] = {
	0x20, 0x4d, 0xed, 0x44, 0xaa, 0x5a, 0xad, 0x31, 0x99, 0x19, 0x1e, 0xb0, 0x2c, 0x4a, 0x9e, 0xd2,
	0xeb, 0x4e, 0x9b, 0x52, 0x2f, 0xd3, 0xdc, 0x4c, 0x41, 0x22, 0x6c, 0xf6, 0x7a, 0xb3, 0x68, 0x59,
};

static void rfe_copy(rfe o, const rfe a) {
	memcpy(o, a, sizeof(rfe));
}

/**
 * RFC 9496 SQRT_RATIO_M1. Returns was_square. r is the nonnegative root,
 * or zero when the RFC says so.
 */
static int sqrt_ratio_m1(mp_crypto_ed25519_ws *ws, rfe r, const rfe u, const rfe v) {
	rfe v2, v3, v7, uv3, uv7, pw, check, r_prime, nu, nui;
	int correct, flipped, flipped_i, was_square;

	mp_crypto_ed25519_fe_sq(v2, v);
	mp_crypto_ed25519_fe_mul(v3, v2, v);
	mp_crypto_ed25519_fe_sq(v7, v2);
	mp_crypto_ed25519_fe_mul(v7, v7, v2);
	mp_crypto_ed25519_fe_mul(v7, v7, v);
	mp_crypto_ed25519_fe_mul(uv3, u, v3);
	mp_crypto_ed25519_fe_mul(uv7, u, v7);
	mp_crypto_ed25519_fe_pow(ws, pw, uv7, _exp_p58);
	mp_crypto_ed25519_fe_mul(r, uv3, pw);
	mp_crypto_ed25519_fe_sq(check, r);
	mp_crypto_ed25519_fe_mul(check, v, check);
	mp_crypto_ed25519_fe_neg(ws, nu, u);
	mp_crypto_ed25519_fe_mul(nui, nu, ws->sqrtm1);
	correct = mp_crypto_ed25519_fe_eq(check, u);
	flipped = mp_crypto_ed25519_fe_eq(check, nu);
	flipped_i = mp_crypto_ed25519_fe_eq(check, nui);
	mp_crypto_ed25519_fe_mul(r_prime, r, ws->sqrtm1);
	mp_crypto_ed25519_fe_cmov(r, r_prime, flipped | flipped_i);
	mp_crypto_ed25519_fe_abs(ws, r, r);
	was_square = correct | flipped;
	mp_crypto_wipe(v2, sizeof(v2));
	mp_crypto_wipe(v3, sizeof(v3));
	mp_crypto_wipe(v7, sizeof(v7));
	mp_crypto_wipe(uv3, sizeof(uv3));
	mp_crypto_wipe(uv7, sizeof(uv7));
	mp_crypto_wipe(pw, sizeof(pw));
	mp_crypto_wipe(check, sizeof(check));
	mp_crypto_wipe(r_prime, sizeof(r_prime));
	mp_crypto_wipe(nu, sizeof(nu));
	mp_crypto_wipe(nui, sizeof(nui));
	return(was_square);
}

static mp_ret_t decode_ws(mp_crypto_ed25519_ws *ws, rge *r, const uint8_t in[32]) {
	rfe s, ss, u1, u2, u2_sqr, v, vu, invsqrt, den_x, den_y, x, y, t, one, tmp;
	int was_square, bad;
	uint32_t ok;

	if(!mp_crypto_ed25519_lt_p(in) || (in[0] & 1))
		return(FALSE);
	mp_crypto_ed25519_fe_load(s, in);
	mp_crypto_ed25519_fe_sq(ss, s);
	mp_crypto_ed25519_fe_1(one);
	mp_crypto_ed25519_fe_sub(u1, one, ss);
	mp_crypto_ed25519_fe_add(u2, one, ss);
	mp_crypto_ed25519_fe_sq(u2_sqr, u2);
	mp_crypto_ed25519_fe_sq(tmp, u1);
	mp_crypto_ed25519_fe_mul(tmp, tmp, ws->d);
	mp_crypto_ed25519_fe_neg(ws, tmp, tmp);
	mp_crypto_ed25519_fe_sub(v, tmp, u2_sqr);
	mp_crypto_ed25519_fe_mul(vu, v, u2_sqr);
	was_square = sqrt_ratio_m1(ws, invsqrt, one, vu);
	mp_crypto_ed25519_fe_mul(den_x, invsqrt, u2);
	mp_crypto_ed25519_fe_mul(den_y, invsqrt, den_x);
	mp_crypto_ed25519_fe_mul(den_y, den_y, v);
	mp_crypto_ed25519_fe_mul(x, s, den_x);
	mp_crypto_ed25519_fe_add(x, x, x);
	mp_crypto_ed25519_fe_abs(ws, x, x);
	mp_crypto_ed25519_fe_mul(y, u1, den_y);
	mp_crypto_ed25519_fe_mul(t, x, y);
	bad = (!was_square) | mp_crypto_ed25519_fe_isneg(t) | mp_crypto_ed25519_fe_is0(y);
	ok = mp_ct_public((uint32_t)bad ^ 1u);
	if(!ok) {
		mp_crypto_wipe(r, sizeof(*r));
		goto done;
	}
	rfe_copy(r->x, x);
	rfe_copy(r->y, y);
	mp_crypto_ed25519_fe_1(r->z);
	rfe_copy(r->t, t);
done:
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(ss, sizeof(ss));
	mp_crypto_wipe(u1, sizeof(u1));
	mp_crypto_wipe(u2, sizeof(u2));
	mp_crypto_wipe(u2_sqr, sizeof(u2_sqr));
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(vu, sizeof(vu));
	mp_crypto_wipe(invsqrt, sizeof(invsqrt));
	mp_crypto_wipe(den_x, sizeof(den_x));
	mp_crypto_wipe(den_y, sizeof(den_y));
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(tmp, sizeof(tmp));
	return(ok ? TRUE : FALSE);
}

static void encode_ws(mp_crypto_ed25519_ws *ws, uint8_t out[32], const rge *p) {
	rfe u1, u2, u2_sqr, prod, invsqrt, den1, den2, z_inv, ix0, iy0;
	rfe enchant, x, y, z, den_inv, tmp, s, inv_ad;
	int rotate, negx;

	mp_crypto_ed25519_fe_add(tmp, p->z, p->y);
	mp_crypto_ed25519_fe_sub(u2, p->z, p->y);
	mp_crypto_ed25519_fe_mul(u1, tmp, u2);
	mp_crypto_ed25519_fe_mul(u2, p->x, p->y);
	mp_crypto_ed25519_fe_sq(u2_sqr, u2);
	mp_crypto_ed25519_fe_mul(prod, u1, u2_sqr);
	mp_crypto_ed25519_fe_1(tmp);
	(void)sqrt_ratio_m1(ws, invsqrt, tmp, prod);
	mp_crypto_ed25519_fe_mul(den1, invsqrt, u1);
	mp_crypto_ed25519_fe_mul(den2, invsqrt, u2);
	mp_crypto_ed25519_fe_mul(z_inv, den1, den2);
	mp_crypto_ed25519_fe_mul(z_inv, z_inv, p->t);
	mp_crypto_ed25519_fe_mul(ix0, p->x, ws->sqrtm1);
	mp_crypto_ed25519_fe_mul(iy0, p->y, ws->sqrtm1);
	mp_crypto_ed25519_fe_frombytes(inv_ad, _invsqrt_a_m_d);
	mp_crypto_ed25519_fe_mul(enchant, den1, inv_ad);
	mp_crypto_ed25519_fe_mul(tmp, p->t, z_inv);
	rotate = mp_crypto_ed25519_fe_isneg(tmp);
	rfe_copy(x, p->x);
	rfe_copy(y, p->y);
	rfe_copy(z, p->z);
	rfe_copy(den_inv, den2);
	mp_crypto_ed25519_fe_cmov(x, iy0, rotate);
	mp_crypto_ed25519_fe_cmov(y, ix0, rotate);
	mp_crypto_ed25519_fe_cmov(den_inv, enchant, rotate);
	mp_crypto_ed25519_fe_mul(tmp, x, z_inv);
	negx = mp_crypto_ed25519_fe_isneg(tmp);
	mp_crypto_ed25519_fe_neg(ws, tmp, y);
	mp_crypto_ed25519_fe_cmov(y, tmp, negx);
	mp_crypto_ed25519_fe_sub(tmp, z, y);
	mp_crypto_ed25519_fe_mul(s, den_inv, tmp);
	mp_crypto_ed25519_fe_abs(ws, s, s);
	mp_crypto_ed25519_fe_tobytes(out, s);
	mp_crypto_wipe(u1, sizeof(u1));
	mp_crypto_wipe(u2, sizeof(u2));
	mp_crypto_wipe(u2_sqr, sizeof(u2_sqr));
	mp_crypto_wipe(prod, sizeof(prod));
	mp_crypto_wipe(invsqrt, sizeof(invsqrt));
	mp_crypto_wipe(den1, sizeof(den1));
	mp_crypto_wipe(den2, sizeof(den2));
	mp_crypto_wipe(z_inv, sizeof(z_inv));
	mp_crypto_wipe(ix0, sizeof(ix0));
	mp_crypto_wipe(iy0, sizeof(iy0));
	mp_crypto_wipe(enchant, sizeof(enchant));
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(den_inv, sizeof(den_inv));
	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(inv_ad, sizeof(inv_ad));
}

static void map_ws(mp_crypto_ed25519_ws *ws, rge *r, const uint8_t in[32]) {
	uint8_t masked[32], canon[32];
	rfe t, rr, u, v, s, s_prime, c, N, w0, w1, w2, w3;
	rfe one, tmp, dms, oms, sad;
	int was_square;

	memcpy(masked, in, 32);
	masked[31] &= 127;
	mp_crypto_ed25519_fe_frombytes(t, masked);
	mp_crypto_ed25519_fe_tobytes(canon, t);
	mp_crypto_ed25519_fe_load(t, canon);
	mp_crypto_ed25519_fe_sq(tmp, t);
	mp_crypto_ed25519_fe_mul(rr, ws->sqrtm1, tmp);
	mp_crypto_ed25519_fe_1(one);
	mp_crypto_ed25519_fe_add(tmp, rr, one);
	mp_crypto_ed25519_fe_frombytes(oms, _one_m_d_sq);
	mp_crypto_ed25519_fe_mul(u, tmp, oms);
	mp_crypto_ed25519_fe_mul(tmp, rr, ws->d);
	mp_crypto_ed25519_fe_neg(ws, tmp, tmp);
	mp_crypto_ed25519_fe_sub(tmp, tmp, one);
	mp_crypto_ed25519_fe_add(s, rr, ws->d);
	mp_crypto_ed25519_fe_mul(v, tmp, s);
	was_square = sqrt_ratio_m1(ws, s, u, v);
	mp_crypto_ed25519_fe_mul(s_prime, s, t);
	mp_crypto_ed25519_fe_abs(ws, s_prime, s_prime);
	mp_crypto_ed25519_fe_neg(ws, s_prime, s_prime);
	mp_crypto_ed25519_fe_cmov(s, s_prime, was_square ^ 1);
	rfe_copy(c, rr);
	mp_crypto_ed25519_fe_neg(ws, tmp, one);
	mp_crypto_ed25519_fe_cmov(c, tmp, was_square);
	mp_crypto_ed25519_fe_sub(tmp, rr, one);
	mp_crypto_ed25519_fe_mul(tmp, c, tmp);
	mp_crypto_ed25519_fe_frombytes(dms, _d_m_one_sq);
	mp_crypto_ed25519_fe_mul(tmp, tmp, dms);
	mp_crypto_ed25519_fe_sub(N, tmp, v);
	mp_crypto_ed25519_fe_mul(w0, s, v);
	mp_crypto_ed25519_fe_add(w0, w0, w0);
	mp_crypto_ed25519_fe_frombytes(sad, _sqrt_ad_m1);
	mp_crypto_ed25519_fe_mul(w1, N, sad);
	mp_crypto_ed25519_fe_sq(tmp, s);
	mp_crypto_ed25519_fe_sub(w2, one, tmp);
	mp_crypto_ed25519_fe_add(w3, one, tmp);
	mp_crypto_ed25519_fe_mul(r->x, w0, w3);
	mp_crypto_ed25519_fe_mul(r->y, w2, w1);
	mp_crypto_ed25519_fe_mul(r->z, w1, w3);
	mp_crypto_ed25519_fe_mul(r->t, w0, w2);
	mp_crypto_wipe(masked, sizeof(masked));
	mp_crypto_wipe(canon, sizeof(canon));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(rr, sizeof(rr));
	mp_crypto_wipe(u, sizeof(u));
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(s_prime, sizeof(s_prime));
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(N, sizeof(N));
	mp_crypto_wipe(w0, sizeof(w0));
	mp_crypto_wipe(w1, sizeof(w1));
	mp_crypto_wipe(w2, sizeof(w2));
	mp_crypto_wipe(w3, sizeof(w3));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(dms, sizeof(dms));
	mp_crypto_wipe(oms, sizeof(oms));
	mp_crypto_wipe(sad, sizeof(sad));
}

static void take_ready(mp_crypto_ed25519_ws **ws, mp_crypto_lock_t *key) {
	*key = mp_crypto_ed25519_ws_take(ws);
	mp_crypto_ed25519_ready(*ws);
}

static void give_wipe(mp_crypto_ed25519_ws *ws, mp_crypto_lock_t key) {
	mp_crypto_ed25519_wipe(ws);
	mp_crypto_ed25519_ws_give(ws, key);
}

mp_ret_t mp_crypto_ristretto255_decode(mp_crypto_ristretto255_t *out, const uint8_t in[32]) {
	mp_crypto_ed25519_ws *ws;
	mp_crypto_lock_t key;
	mp_ret_t ok;

	if(!out || !in)
		return(FALSE);
	take_ready(&ws, &key);
	ok = decode_ws(ws, &out->p, in);
	give_wipe(ws, key);
	if(ok != TRUE)
		mp_crypto_wipe(out, sizeof(*out));
	return(ok);
}

void mp_crypto_ristretto255_encode(uint8_t out[32], const mp_crypto_ristretto255_t *p) {
	mp_crypto_ed25519_ws *ws;
	mp_crypto_lock_t key;

	if(!out || !p)
		return;
	take_ready(&ws, &key);
	encode_ws(ws, out, &p->p);
	give_wipe(ws, key);
}

mp_bool_t mp_crypto_ristretto255_eq(const mp_crypto_ristretto255_t *a, const mp_crypto_ristretto255_t *b) {
	rfe x1y2, y1x2, y1y2, x1x2;
	int eq;

	if(!a || !b)
		return(FALSE);
	mp_crypto_ed25519_fe_mul(x1y2, a->p.x, b->p.y);
	mp_crypto_ed25519_fe_mul(y1x2, a->p.y, b->p.x);
	mp_crypto_ed25519_fe_mul(y1y2, a->p.y, b->p.y);
	mp_crypto_ed25519_fe_mul(x1x2, a->p.x, b->p.x);
	eq = mp_crypto_ed25519_fe_eq(x1y2, y1x2) | mp_crypto_ed25519_fe_eq(y1y2, x1x2);
	mp_crypto_wipe(x1y2, sizeof(x1y2));
	mp_crypto_wipe(y1x2, sizeof(y1x2));
	mp_crypto_wipe(y1y2, sizeof(y1y2));
	mp_crypto_wipe(x1x2, sizeof(x1x2));
	return(eq ? TRUE : FALSE);
}

void mp_crypto_ristretto255_add(mp_crypto_ristretto255_t *r, const mp_crypto_ristretto255_t *p, const mp_crypto_ristretto255_t *q) {
	mp_crypto_ed25519_ws *ws;
	mp_crypto_lock_t key;

	if(!r || !p || !q)
		return;
	take_ready(&ws, &key);
	mp_crypto_ed25519_add(ws, &r->p, &p->p, &q->p);
	give_wipe(ws, key);
}

#ifdef MP_CRYPTO_SCA
static mp_ret_t scalarmult_sca(mp_crypto_ristretto255_t *r, const uint8_t s[32], const rge *p, int base) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_ed25519_ws *ws;
	mp_crypto_lock_t key;
	uint8_t b0[32], b1[32], s0[32], s1[32];
	mp_ret_t ok;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	mp_crypto_mask_fill(&rng, b1, 32);
	{
		int i;

		for(i = 0; i < 32; i++)
			b0[i] = (uint8_t)(s[i] ^ b1[i]);
	}
	ok = mp_crypto_ed25519_shares_mod(&rng, s0, s1, b0, b1, 32, 256);
	if(ok == TRUE) {
		take_ready(&ws, &key);
		if(base)
			mp_crypto_ed25519_sum_base(ws, &r->p, &rng, s0, s1);
		else
			mp_crypto_ed25519_sum_point(ws, &r->p, &rng, s0, s1, p);
		give_wipe(ws, key);
	}
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	return(ok);
}
#endif

mp_ret_t mp_crypto_ristretto255_scalarmult(mp_crypto_ristretto255_t *r, const uint8_t s[32], const mp_crypto_ristretto255_t *p) {
	if(!r || !s || !p)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	return(scalarmult_sca(r, s, &p->p, 0));
#else
	{
		mp_crypto_ed25519_ws *ws;
		mp_crypto_lock_t key;
		uint8_t red[32];

		mp_crypto_ed25519_reduce(red, s, 32);
		take_ready(&ws, &key);
		mp_crypto_ed25519_scalarmult(ws, &r->p, red, &p->p);
		give_wipe(ws, key);
		mp_crypto_wipe(red, sizeof(red));
		return(TRUE);
	}
#endif
}

mp_ret_t mp_crypto_ristretto255_scalarmult_base(mp_crypto_ristretto255_t *r, const uint8_t s[32]) {
	if(!r || !s)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	return(scalarmult_sca(r, s, NULL, 1));
#else
	{
		mp_crypto_ed25519_ws *ws;
		mp_crypto_lock_t key;
		uint8_t red[32];

		mp_crypto_ed25519_reduce(red, s, 32);
		take_ready(&ws, &key);
		mp_crypto_ed25519_scalarmult(ws, &r->p, red, &ws->base);
		give_wipe(ws, key);
		mp_crypto_wipe(red, sizeof(red));
		return(TRUE);
	}
#endif
}

void mp_crypto_ristretto255_from_uniform(mp_crypto_ristretto255_t *r, const uint8_t in[64]) {
	mp_crypto_ed25519_ws *ws;
	mp_crypto_lock_t key;
	rge p1, p2;

	if(!r || !in)
		return;
	take_ready(&ws, &key);
	map_ws(ws, &p1, in);
	map_ws(ws, &p2, in + 32);
	mp_crypto_ed25519_add(ws, &r->p, &p1, &p2);
	give_wipe(ws, key);
	mp_crypto_wipe(&p1, sizeof(p1));
	mp_crypto_wipe(&p2, sizeof(p2));
}

void mp_crypto_ristretto255_identity(mp_crypto_ristretto255_t *r) {
	if(!r)
		return;
	mp_crypto_ed25519_ident(&r->p);
}

#endif
