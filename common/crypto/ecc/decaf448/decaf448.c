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

#ifdef SUPPORT_COMMON_CRYPTO_ECC_DECAF448

#include <crypto/ct.h>
#include <crypto/mask.h>
#include <crypto/edwards448.h>
#include <crypto/decaf448.h>

/* (p-3)/4, little-endian, for SQRT_RATIO_M1. */
static const uint8_t _exp_p34[56] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xbf, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f,
};
static const uint8_t _sqrt_md[56] = {
	0x36, 0x27, 0x57, 0x45, 0x0f, 0xef, 0x42, 0x96, 0x52, 0xce, 0x20, 0xaa, 0xf6, 0x7b, 0x33, 0x60,
	0xd2, 0xde, 0x6e, 0xfd, 0xf4, 0x66, 0x9a, 0x83, 0xba, 0x14, 0x8c, 0x96, 0x80, 0xd7, 0xa2, 0x64,
	0x4b, 0xd5, 0xb8, 0xa5, 0xb8, 0xa7, 0xf1, 0xa1, 0xa0, 0x6a, 0xa2, 0x2f, 0x72, 0x8d, 0xf6, 0x3b,
	0x68, 0xf7, 0x24, 0xeb, 0xfb, 0x62, 0xd9, 0x22,
};
static const uint8_t _invsqrt_md[56] = {
	0x2c, 0x68, 0x78, 0xb8, 0x5e, 0xbb, 0xaf, 0x53, 0xf3, 0x94, 0x9e, 0xf1, 0x79, 0x24, 0xbb, 0xef,
	0x15, 0xba, 0x1f, 0xc2, 0xe2, 0x7e, 0x70, 0xbe, 0x1a, 0x52, 0xa6, 0x28, 0xf1, 0x56, 0xba, 0xd6,
	0xa7, 0x27, 0x5b, 0x3a, 0x0c, 0x95, 0x90, 0x5a, 0x07, 0xc8, 0xca, 0x0b, 0x5a, 0xe3, 0x2b, 0x90,
	0x57, 0xc0, 0x22, 0xe2, 0x52, 0x06, 0xf4, 0x6e,
};
static const uint8_t _one_m_d[56] = {
	0xaa, 0x98, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t _one_m_2d[56] = {
	0x53, 0x31, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static void dc_fe_copy(mp_crypto_ed448_fe *o, const mp_crypto_ed448_fe *a) {
	memcpy(o, a, sizeof(mp_crypto_ed448_fe));
}

/**
 * RFC 9496 SQRT_RATIO_M1. Returns was_square. r is the nonnegative root,
 * or zero when the RFC says so.
 */
static int sqrt_ratio_m1(mp_crypto_ed448_ws *ws, mp_crypto_ed448_fe *r, const mp_crypto_ed448_fe *u, const mp_crypto_ed448_fe *v) {
	mp_crypto_ed448_fe uv, pw, check;
	int was_square;

	mp_crypto_ed448_fe_mul(&uv, u, v);
	mp_crypto_ed448_fe_pow(ws, &pw, &uv, _exp_p34);
	mp_crypto_ed448_fe_mul(r, u, &pw);
	mp_crypto_ed448_fe_sq(&check, r);
	mp_crypto_ed448_fe_mul(&check, v, &check);
	was_square = mp_crypto_ed448_fe_eq(&check, u);
	mp_crypto_ed448_fe_abs(r, r);
	mp_crypto_wipe(&uv, sizeof(uv));
	mp_crypto_wipe(&pw, sizeof(pw));
	mp_crypto_wipe(&check, sizeof(check));
	return(was_square);
}

static mp_ret_t decode_ws(mp_crypto_ed448_ws *ws, mp_crypto_ed448_ge *r, const uint8_t in[56]) {
	mp_crypto_ed448_fe s, ss, u1, u2, vu, invsqrt, u3, x, y, one, tmp, four, smd, ismd;
	int was_square;
	uint32_t ok;

	if(!mp_crypto_ed448_lt_p(in) || (in[0] & 1))
		return(FALSE);
	mp_crypto_ed448_fe_load(&s, in);
	mp_crypto_ed448_fe_sq(&ss, &s);
	mp_crypto_ed448_fe_1(&one);
	mp_crypto_ed448_fe_add(&u1, &one, &ss);
	mp_crypto_ed448_fe_sq(&u2, &u1);
	mp_crypto_ed448_fe_mul(&tmp, &ss, &ws->d);
	mp_crypto_ed448_fe_add(&four, &tmp, &tmp);
	mp_crypto_ed448_fe_add(&four, &four, &four);
	mp_crypto_ed448_fe_sub(&u2, &u2, &four);
	mp_crypto_ed448_fe_sq(&tmp, &u1);
	mp_crypto_ed448_fe_mul(&vu, &u2, &tmp);
	was_square = sqrt_ratio_m1(ws, &invsqrt, &one, &vu);
	mp_crypto_ed448_fe_load(&smd, _sqrt_md);
	mp_crypto_ed448_fe_mul(&u3, &s, &invsqrt);
	mp_crypto_ed448_fe_add(&u3, &u3, &u3);
	mp_crypto_ed448_fe_mul(&u3, &u3, &u1);
	mp_crypto_ed448_fe_mul(&u3, &u3, &smd);
	mp_crypto_ed448_fe_abs(&u3, &u3);
	mp_crypto_ed448_fe_load(&ismd, _invsqrt_md);
	mp_crypto_ed448_fe_mul(&x, &u3, &invsqrt);
	mp_crypto_ed448_fe_mul(&x, &x, &u2);
	mp_crypto_ed448_fe_mul(&x, &x, &ismd);
	mp_crypto_ed448_fe_sub(&y, &one, &ss);
	mp_crypto_ed448_fe_mul(&y, &y, &invsqrt);
	mp_crypto_ed448_fe_mul(&y, &y, &u1);
	ok = mp_ct_public((uint32_t)was_square);
	if(!ok) {
		mp_crypto_wipe(r, sizeof(*r));
		goto done;
	}
	dc_fe_copy(&r->x, &x);
	dc_fe_copy(&r->y, &y);
	mp_crypto_ed448_fe_1(&r->z);
done:
	mp_crypto_wipe(&s, sizeof(s));
	mp_crypto_wipe(&ss, sizeof(ss));
	mp_crypto_wipe(&u1, sizeof(u1));
	mp_crypto_wipe(&u2, sizeof(u2));
	mp_crypto_wipe(&vu, sizeof(vu));
	mp_crypto_wipe(&invsqrt, sizeof(invsqrt));
	mp_crypto_wipe(&u3, sizeof(u3));
	mp_crypto_wipe(&x, sizeof(x));
	mp_crypto_wipe(&y, sizeof(y));
	mp_crypto_wipe(&one, sizeof(one));
	mp_crypto_wipe(&tmp, sizeof(tmp));
	mp_crypto_wipe(&four, sizeof(four));
	mp_crypto_wipe(&smd, sizeof(smd));
	mp_crypto_wipe(&ismd, sizeof(ismd));
	return(ok ? TRUE : FALSE);
}

static void encode_ws(mp_crypto_ed448_ws *ws, uint8_t out[56], const mp_crypto_ed448_ge *p) {
	mp_crypto_ed448_fe zin, x0, y0, t0, u1, tmp, omd, prod, invsqrt, smd, ratio, ismd, u2, s, one;

	mp_crypto_ed448_fe_inv(ws, &zin, &p->z);
	mp_crypto_ed448_fe_mul(&x0, &p->x, &zin);
	mp_crypto_ed448_fe_mul(&y0, &p->y, &zin);
	mp_crypto_ed448_fe_mul(&t0, &x0, &y0);
	mp_crypto_ed448_fe_add(&tmp, &x0, &t0);
	mp_crypto_ed448_fe_sub(&u1, &x0, &t0);
	mp_crypto_ed448_fe_mul(&u1, &tmp, &u1);
	mp_crypto_ed448_fe_load(&omd, _one_m_d);
	mp_crypto_ed448_fe_sq(&tmp, &x0);
	mp_crypto_ed448_fe_mul(&prod, &u1, &omd);
	mp_crypto_ed448_fe_mul(&prod, &prod, &tmp);
	mp_crypto_ed448_fe_1(&one);
	(void)sqrt_ratio_m1(ws, &invsqrt, &one, &prod);
	mp_crypto_ed448_fe_load(&smd, _sqrt_md);
	mp_crypto_ed448_fe_mul(&ratio, &invsqrt, &u1);
	mp_crypto_ed448_fe_mul(&ratio, &ratio, &smd);
	mp_crypto_ed448_fe_abs(&ratio, &ratio);
	mp_crypto_ed448_fe_load(&ismd, _invsqrt_md);
	mp_crypto_ed448_fe_mul(&u2, &ismd, &ratio);
	mp_crypto_ed448_fe_sub(&u2, &u2, &t0);
	mp_crypto_ed448_fe_mul(&s, &omd, &invsqrt);
	mp_crypto_ed448_fe_mul(&s, &s, &x0);
	mp_crypto_ed448_fe_mul(&s, &s, &u2);
	mp_crypto_ed448_fe_abs(&s, &s);
	mp_crypto_ed448_fe_tobytes(out, &s);
	mp_crypto_wipe(&zin, sizeof(zin));
	mp_crypto_wipe(&x0, sizeof(x0));
	mp_crypto_wipe(&y0, sizeof(y0));
	mp_crypto_wipe(&t0, sizeof(t0));
	mp_crypto_wipe(&u1, sizeof(u1));
	mp_crypto_wipe(&tmp, sizeof(tmp));
	mp_crypto_wipe(&omd, sizeof(omd));
	mp_crypto_wipe(&prod, sizeof(prod));
	mp_crypto_wipe(&invsqrt, sizeof(invsqrt));
	mp_crypto_wipe(&smd, sizeof(smd));
	mp_crypto_wipe(&ratio, sizeof(ratio));
	mp_crypto_wipe(&ismd, sizeof(ismd));
	mp_crypto_wipe(&u2, sizeof(u2));
	mp_crypto_wipe(&s, sizeof(s));
	mp_crypto_wipe(&one, sizeof(one));
}

static void map_ws(mp_crypto_ed448_ws *ws, mp_crypto_ed448_ge *r, const uint8_t in[56]) {
	mp_crypto_ed448_fe t, rr, u0, u1, v, vp, s, w0, w1, w2, w3, one, tmp, o2d, sgn, n1;
	int was_square;

	mp_crypto_ed448_fe_load(&t, in);
	mp_crypto_ed448_fe_sq(&tmp, &t);
	mp_crypto_ed448_fe_neg(&rr, &tmp);
	mp_crypto_ed448_fe_1(&one);
	mp_crypto_ed448_fe_sub(&tmp, &rr, &one);
	mp_crypto_ed448_fe_mul(&u0, &ws->d, &tmp);
	mp_crypto_ed448_fe_add(&tmp, &u0, &one);
	mp_crypto_ed448_fe_sub(&u1, &u0, &rr);
	mp_crypto_ed448_fe_mul(&u1, &tmp, &u1);
	mp_crypto_ed448_fe_load(&o2d, _one_m_2d);
	mp_crypto_ed448_fe_add(&tmp, &rr, &one);
	mp_crypto_ed448_fe_mul(&tmp, &tmp, &u1);
	was_square = sqrt_ratio_m1(ws, &v, &o2d, &tmp);
	dc_fe_copy(&vp, &v);
	mp_crypto_ed448_fe_mul(&tmp, &t, &v);
	mp_crypto_ed448_fe_cmov(&vp, &tmp, was_square ^ 1);
	dc_fe_copy(&sgn, &one);
	mp_crypto_ed448_fe_neg(&n1, &one);
	mp_crypto_ed448_fe_cmov(&sgn, &n1, was_square ^ 1);
	mp_crypto_ed448_fe_add(&tmp, &rr, &one);
	mp_crypto_ed448_fe_mul(&s, &vp, &tmp);
	mp_crypto_ed448_fe_abs(&w0, &s);
	mp_crypto_ed448_fe_add(&w0, &w0, &w0);
	mp_crypto_ed448_fe_sq(&tmp, &s);
	mp_crypto_ed448_fe_add(&w1, &tmp, &one);
	mp_crypto_ed448_fe_sub(&w2, &tmp, &one);
	mp_crypto_ed448_fe_sub(&tmp, &rr, &one);
	mp_crypto_ed448_fe_mul(&w3, &vp, &s);
	mp_crypto_ed448_fe_mul(&w3, &w3, &tmp);
	mp_crypto_ed448_fe_mul(&w3, &w3, &o2d);
	mp_crypto_ed448_fe_add(&w3, &w3, &sgn);
	mp_crypto_ed448_fe_mul(&r->x, &w0, &w3);
	mp_crypto_ed448_fe_mul(&r->y, &w2, &w1);
	mp_crypto_ed448_fe_mul(&r->z, &w1, &w3);
	mp_crypto_wipe(&t, sizeof(t));
	mp_crypto_wipe(&rr, sizeof(rr));
	mp_crypto_wipe(&u0, sizeof(u0));
	mp_crypto_wipe(&u1, sizeof(u1));
	mp_crypto_wipe(&v, sizeof(v));
	mp_crypto_wipe(&vp, sizeof(vp));
	mp_crypto_wipe(&s, sizeof(s));
	mp_crypto_wipe(&w0, sizeof(w0));
	mp_crypto_wipe(&w1, sizeof(w1));
	mp_crypto_wipe(&w2, sizeof(w2));
	mp_crypto_wipe(&w3, sizeof(w3));
	mp_crypto_wipe(&one, sizeof(one));
	mp_crypto_wipe(&tmp, sizeof(tmp));
	mp_crypto_wipe(&o2d, sizeof(o2d));
	mp_crypto_wipe(&sgn, sizeof(sgn));
	mp_crypto_wipe(&n1, sizeof(n1));
}

static void take_ready(mp_crypto_ed448_ws **ws, mp_crypto_lock_t *key) {
	*key = mp_crypto_ed448_ws_take(ws);
	mp_crypto_ed448_ready(*ws);
}

static void give_wipe(mp_crypto_ed448_ws *ws, mp_crypto_lock_t key) {
	mp_crypto_ed448_wipe(ws);
	mp_crypto_ed448_ws_give(ws, key);
}

static void generator(mp_crypto_ed448_ws *ws, mp_crypto_ed448_ge *g) {
	mp_crypto_ed448_double(ws, g, &ws->base);
}

mp_ret_t mp_crypto_decaf448_decode(mp_crypto_decaf448_t *out, const uint8_t in[56]) {
	mp_crypto_ed448_ws *ws;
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

void mp_crypto_decaf448_encode(uint8_t out[56], const mp_crypto_decaf448_t *p) {
	mp_crypto_ed448_ws *ws;
	mp_crypto_lock_t key;

	if(!out || !p)
		return;
	take_ready(&ws, &key);
	encode_ws(ws, out, &p->p);
	give_wipe(ws, key);
}

mp_bool_t mp_crypto_decaf448_eq(const mp_crypto_decaf448_t *a, const mp_crypto_decaf448_t *b) {
	mp_crypto_ed448_fe x1y2, y1x2;
	int eq;

	if(!a || !b)
		return(FALSE);
	mp_crypto_ed448_fe_mul(&x1y2, &a->p.x, &b->p.y);
	mp_crypto_ed448_fe_mul(&y1x2, &a->p.y, &b->p.x);
	eq = mp_crypto_ed448_fe_eq(&x1y2, &y1x2);
	mp_crypto_wipe(&x1y2, sizeof(x1y2));
	mp_crypto_wipe(&y1x2, sizeof(y1x2));
	return(eq ? TRUE : FALSE);
}

void mp_crypto_decaf448_add(mp_crypto_decaf448_t *r, const mp_crypto_decaf448_t *p, const mp_crypto_decaf448_t *q) {
	mp_crypto_ed448_ws *ws;
	mp_crypto_lock_t key;

	if(!r || !p || !q)
		return;
	take_ready(&ws, &key);
	mp_crypto_ed448_add(ws, &r->p, &p->p, &q->p);
	give_wipe(ws, key);
}

#ifdef MP_CRYPTO_SCA
static mp_ret_t scalarmult_sca(mp_crypto_decaf448_t *r, const uint8_t s[56], const mp_crypto_ed448_ge *p, int base) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_ed448_ws *ws;
	mp_crypto_lock_t key;
	uint8_t b0[56], b1[56], s0[57], s1[57], red[57];
	mp_crypto_ed448_ge gen;
	mp_ret_t ok;
	int i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	mp_crypto_ed448_reduce(red, s, 56);
	mp_crypto_mask_fill(&rng, b1, 56);
	for(i = 0; i < 56; i++)
		b0[i] = (uint8_t)(red[i] ^ b1[i]);
	ok = mp_crypto_ed448_shares_mod(&rng, s0, s1, b0, b1, 56, 448);
	if(ok == TRUE) {
		take_ready(&ws, &key);
		if(base) {
			generator(ws, &gen);
			mp_crypto_ed448_sum_point(ws, &r->p, &rng, s0, s1, &gen);
			mp_crypto_wipe(&gen, sizeof(gen));
		}
		else
			mp_crypto_ed448_sum_point(ws, &r->p, &rng, s0, s1, p);
		give_wipe(ws, key);
	}
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(red, sizeof(red));
	return(ok);
}
#endif

mp_ret_t mp_crypto_decaf448_scalarmult(mp_crypto_decaf448_t *r, const uint8_t s[56], const mp_crypto_decaf448_t *p) {
	if(!r || !s || !p)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	return(scalarmult_sca(r, s, &p->p, 0));
#else
	{
		mp_crypto_ed448_ws *ws;
		mp_crypto_lock_t key;
		uint8_t red[57];

		mp_crypto_ed448_reduce(red, s, 56);
		take_ready(&ws, &key);
		mp_crypto_ed448_scalarmult(ws, &r->p, red, &p->p);
		give_wipe(ws, key);
		mp_crypto_wipe(red, sizeof(red));
		return(TRUE);
	}
#endif
}

mp_ret_t mp_crypto_decaf448_scalarmult_base(mp_crypto_decaf448_t *r, const uint8_t s[56]) {
	if(!r || !s)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	return(scalarmult_sca(r, s, NULL, 1));
#else
	{
		mp_crypto_ed448_ws *ws;
		mp_crypto_lock_t key;
		uint8_t red[57];
		mp_crypto_ed448_ge gen;

		mp_crypto_ed448_reduce(red, s, 56);
		take_ready(&ws, &key);
		generator(ws, &gen);
		mp_crypto_ed448_scalarmult(ws, &r->p, red, &gen);
		give_wipe(ws, key);
		mp_crypto_wipe(red, sizeof(red));
		mp_crypto_wipe(&gen, sizeof(gen));
		return(TRUE);
	}
#endif
}

void mp_crypto_decaf448_from_uniform(mp_crypto_decaf448_t *r, const uint8_t in[112]) {
	mp_crypto_ed448_ws *ws;
	mp_crypto_lock_t key;
	mp_crypto_ed448_ge p1, p2;

	if(!r || !in)
		return;
	take_ready(&ws, &key);
	map_ws(ws, &p1, in);
	map_ws(ws, &p2, in + 56);
	mp_crypto_ed448_add(ws, &r->p, &p1, &p2);
	give_wipe(ws, key);
	mp_crypto_wipe(&p1, sizeof(p1));
	mp_crypto_wipe(&p2, sizeof(p2));
}

void mp_crypto_decaf448_identity(mp_crypto_decaf448_t *r) {
	if(!r)
		return;
	mp_crypto_ed448_ident(&r->p);
}

#endif
