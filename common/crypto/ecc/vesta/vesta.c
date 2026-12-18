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

#ifdef SUPPORT_COMMON_CRYPTO_ECC_VESTA

#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/mask.h>
#include "vesta.h"

/**
@defgroup mpCommonVesta Vesta

@ingroup mpCommon

@brief Pasta Vesta group: y^2 = x^3 + 5, cofactor 1

Affine coordinates and scalars are 32-byte little-endian. The identity
is (0, 0). Points are Jacobian. A public scalar multiplication is a
fixed 256-step ladder (double, mixed add, cmov) and one inversion.
Field products are mp_crypto_bn_mul then mp_crypto_bn_mod. Decode
recovers y with Tonelli-Shanks: p - 1 = 2^32 * t and 5 is a quadratic
non-residue. With MP_CRYPTO_SCA a secret scalar is k + m*n on a base
scaled by a fresh field element. No mask entropy fails that entry and
writes nothing.

@{
*/

#define VS_LIMBS 8
#define VS_BYTES 32
#define VS_S 32

static const uint32_t vs_p[VS_LIMBS] = {
	0x00000001, 0x8c46eb21, 0x0994a8dd, 0x224698fc, 0x00000000, 0x00000000, 0x00000000, 0x40000000,
};
static const uint32_t vs_n[VS_LIMBS] = {
	0x00000001, 0x992d30ed, 0x094cf91b, 0x224698fc, 0x00000000, 0x00000000, 0x00000000, 0x40000000,
};
static const uint32_t vs_b[VS_LIMBS] = {
	0x00000005, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
};
/* G = (-1, 2). x = p - 1. */
static const uint32_t vs_gx[VS_LIMBS] = {
	0x00000000, 0x8c46eb21, 0x0994a8dd, 0x224698fc, 0x00000000, 0x00000000, 0x00000000, 0x40000000,
};
static const uint32_t vs_gy[VS_LIMBS] = {
	0x00000002, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
};
/* t = (p - 1) / 2^32, odd. */
static const uint32_t vs_t[VS_LIMBS] = {
	0x8c46eb21, 0x0994a8dd, 0x224698fc, 0x00000000, 0x00000000, 0x00000000, 0x40000000, 0x00000000,
};
/* (t + 1) / 2 */
static const uint32_t vs_thalf[VS_LIMBS] = {
	0xc6237591, 0x04ca546e, 0x11234c7e, 0x00000000, 0x00000000, 0x00000000, 0x20000000, 0x00000000,
};
/* 5^t mod p, the Tonelli-Shanks c for non-residue 5. */
static const uint32_t vs_zt[VS_LIMBS] = {
	0x02b6d05f, 0xa70e2c11, 0xc106f049, 0x9bb97ea3, 0x492ae26e, 0x9e5c4dfd, 0x746d3f58, 0x2de6a9b8,
};

typedef struct {
	uint32_t x[VS_LIMBS];
	uint32_t y[VS_LIMBS];
	uint32_t z[VS_LIMBS];
	uint32_t inf;
} vs_pt;

struct vs_ws {
	uint32_t f[16][VS_LIMBS];
	uint32_t prod[VS_LIMBS * 2];
	vs_pt R, T, add, dbl, inf, q, base;
};
static struct vs_ws vs_ws[MP_CRYPTO_VESTA_SLOTS];
MP_CRYPTO_POOL(vs_pool, MP_CRYPTO_VESTA_SLOTS);

#define vs_f (ws->f)
#define vs_prod (ws->prod)
#define vs_R (ws->R)
#define vs_T (ws->T)
#define vs_add (ws->add)
#define vs_dbl (ws->dbl)
#define vs_inf (ws->inf)
#define vs_q (ws->q)
#define vs_base (ws->base)

static void vs_wipe(struct vs_ws *ws) {
	mp_crypto_wipe(vs_f, sizeof(vs_f));
	mp_crypto_wipe(vs_prod, sizeof(vs_prod));
	mp_crypto_wipe(&vs_R, sizeof(vs_R));
	mp_crypto_wipe(&vs_T, sizeof(vs_T));
	mp_crypto_wipe(&vs_add, sizeof(vs_add));
	mp_crypto_wipe(&vs_dbl, sizeof(vs_dbl));
	mp_crypto_wipe(&vs_inf, sizeof(vs_inf));
	mp_crypto_wipe(&vs_q, sizeof(vs_q));
	mp_crypto_wipe(&vs_base, sizeof(vs_base));
	mp_crypto_bn_clean();
}

static int vs_overlap(const void *a, size_t na, const void *b, size_t nb) {
	const uint8_t *pa = a;
	const uint8_t *pb = b;

	if(!na || !nb || !a || !b)
		return(0);
	if(pa <= pb && pb < pa + na)
		return(1);
	if(pb <= pa && pa < pb + nb)
		return(1);
	return(0);
}

static uint32_t vs_is_zero(const uint32_t *a) {
	uint32_t acc = 0;
	int i;

	for(i = 0; i < VS_LIMBS; i++)
		acc |= a[i];
	return(mp_ct_is_zero(acc));
}

static uint32_t vs_eq(const uint32_t *a, const uint32_t *b) {
	uint32_t d = 0;
	int i;

	for(i = 0; i < VS_LIMBS; i++)
		d |= a[i] ^ b[i];
	return(mp_ct_is_zero(d));
}

static void vs_cmov(uint32_t *dst, const uint32_t *src, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);
	int i;

	for(i = 0; i < VS_LIMBS; i++)
		dst[i] = mp_ct_select(mask, src[i], dst[i]);
}

static void vs_fe_add(struct vs_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b) {
	(void)ws;
	mp_crypto_bn_add_mod(r, a, b, vs_p, VS_LIMBS);
}

static void vs_fe_sub(struct vs_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b) {
	(void)ws;
	mp_crypto_bn_sub_mod(r, a, b, vs_p, VS_LIMBS);
}

static void vs_fe_mul(struct vs_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_mul(vs_prod, a, b, VS_LIMBS);
	mp_crypto_bn_mod(r, vs_prod, VS_LIMBS + VS_LIMBS, vs_p, VS_LIMBS);
	mp_crypto_wipe(vs_prod, sizeof(vs_prod));
}

static void vs_fe_sqr(struct vs_ws *ws, uint32_t *r, const uint32_t *a) {
	vs_fe_mul(ws, r, a, a);
}

static void vs_fe_neg(struct vs_ws *ws, uint32_t *r, const uint32_t *a) {
	uint32_t z[VS_LIMBS];

	mp_crypto_bn_zero(z, VS_LIMBS);
	vs_fe_sub(ws, r, z, a);
	mp_crypto_wipe(z, sizeof(z));
}

static int vs_fe_pow(uint32_t *r, const uint32_t *base, const uint32_t *exp) {
	return(mp_crypto_bn_modexp(r, base, exp, VS_LIMBS, vs_p, VS_LIMBS) == TRUE);
}

/* 1 when a < m. One subtraction, every word. */
static uint32_t vs_below(const uint32_t *a, const uint32_t *m) {
	uint32_t tmp[VS_LIMBS];
	uint32_t br = mp_crypto_bn_sub(tmp, a, m, VS_LIMBS);

	mp_crypto_wipe(tmp, sizeof(tmp));
	return(br);
}

static void vs_pt_cmov(vs_pt *d, const vs_pt *s, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);

	vs_cmov(d->x, s->x, bit);
	vs_cmov(d->y, s->y, bit);
	vs_cmov(d->z, s->z, bit);
	d->inf = mp_ct_select(mask, s->inf, d->inf);
}

static void vs_pt_inf(vs_pt *p) {
	memset(p, 0, sizeof(*p));
	p->inf = 1;
}

static void vs_pt_set(vs_pt *p, const uint32_t *x, const uint32_t *y) {
	memset(p, 0, sizeof(*p));
	mp_crypto_bn_copy(p->x, x, VS_LIMBS);
	mp_crypto_bn_copy(p->y, y, VS_LIMBS);
	p->z[0] = 1;
}

/* a = 0: slope 3*X^2. Output may alias the input. Infinity stays infinity. */
static void vs_pt_dbl(struct vs_ws *ws, vs_pt *r, const vs_pt *p) {
	vs_pt src = *p;

	vs_fe_sqr(ws, vs_f[0], src.z);
	vs_fe_sqr(ws, vs_f[1], src.y);
	vs_fe_mul(ws, vs_f[2], src.x, vs_f[1]);
	vs_fe_sqr(ws, vs_f[3], src.x);
	vs_fe_add(ws, vs_f[4], vs_f[3], vs_f[3]);
	vs_fe_add(ws, vs_f[3], vs_f[4], vs_f[3]);
	vs_fe_add(ws, vs_f[4], vs_f[2], vs_f[2]);
	vs_fe_add(ws, vs_f[4], vs_f[4], vs_f[4]);
	vs_fe_add(ws, vs_f[4], vs_f[4], vs_f[4]);
	vs_fe_sqr(ws, vs_f[5], vs_f[3]);
	vs_fe_sub(ws, r->x, vs_f[5], vs_f[4]);
	vs_fe_sqr(ws, vs_f[5], vs_f[1]);
	vs_fe_add(ws, vs_f[5], vs_f[5], vs_f[5]);
	vs_fe_add(ws, vs_f[5], vs_f[5], vs_f[5]);
	vs_fe_add(ws, vs_f[5], vs_f[5], vs_f[5]);
	vs_fe_add(ws, vs_f[6], vs_f[2], vs_f[2]);
	vs_fe_add(ws, vs_f[6], vs_f[6], vs_f[6]);
	vs_fe_sub(ws, vs_f[6], vs_f[6], r->x);
	vs_fe_mul(ws, vs_f[6], vs_f[3], vs_f[6]);
	vs_fe_sub(ws, r->y, vs_f[6], vs_f[5]);
	vs_fe_add(ws, vs_f[6], src.y, src.z);
	vs_fe_sqr(ws, vs_f[6], vs_f[6]);
	vs_fe_sub(ws, vs_f[6], vs_f[6], vs_f[1]);
	vs_fe_sub(ws, r->z, vs_f[6], vs_f[0]);
	r->inf = src.inf;
}

/* Jacobian p plus an affine q. q is never infinity. */
static void vs_pt_add(struct vs_ws *ws, vs_pt *r, const vs_pt *p, const vs_pt *q) {
	vs_pt src;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero;

	src = *p;
	vs_fe_sqr(ws, vs_f[0], src.z);
	vs_fe_mul(ws, vs_f[1], src.z, vs_f[0]);
	vs_fe_mul(ws, vs_f[2], q->x, vs_f[0]);
	vs_fe_mul(ws, vs_f[3], q->y, vs_f[1]);
	vs_fe_sub(ws, vs_f[4], vs_f[2], src.x);
	vs_fe_sub(ws, vs_f[5], vs_f[3], src.y);
	hzero = vs_is_zero(vs_f[4]);
	rzero = vs_is_zero(vs_f[5]);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;
	vs_fe_sqr(ws, vs_f[6], vs_f[4]);
	vs_fe_add(ws, vs_f[7], vs_f[6], vs_f[6]);
	vs_fe_add(ws, vs_f[7], vs_f[7], vs_f[7]);
	vs_fe_mul(ws, vs_f[8], vs_f[4], vs_f[7]);
	vs_fe_mul(ws, vs_f[9], src.x, vs_f[7]);
	vs_fe_add(ws, vs_f[5], vs_f[5], vs_f[5]);
	vs_fe_sqr(ws, vs_f[10], vs_f[5]);
	vs_fe_sub(ws, vs_f[10], vs_f[10], vs_f[8]);
	vs_fe_sub(ws, vs_f[10], vs_f[10], vs_f[9]);
	vs_fe_sub(ws, vs_add.x, vs_f[10], vs_f[9]);
	vs_fe_sub(ws, vs_f[10], vs_f[9], vs_add.x);
	vs_fe_mul(ws, vs_f[10], vs_f[5], vs_f[10]);
	vs_fe_mul(ws, vs_f[11], src.y, vs_f[8]);
	vs_fe_add(ws, vs_f[11], vs_f[11], vs_f[11]);
	vs_fe_sub(ws, vs_add.y, vs_f[10], vs_f[11]);
	vs_fe_add(ws, vs_f[10], src.z, vs_f[4]);
	vs_fe_sqr(ws, vs_f[10], vs_f[10]);
	vs_fe_sub(ws, vs_f[10], vs_f[10], vs_f[0]);
	vs_fe_sub(ws, vs_add.z, vs_f[10], vs_f[6]);
	vs_add.inf = 0;
	vs_pt_dbl(ws, &vs_dbl, &src);
	vs_pt_inf(&vs_inf);
	vs_pt_set(&vs_q, q->x, q->y);
	vs_pt_cmov(&vs_add, &vs_inf, inv_case);
	vs_pt_cmov(&vs_add, &vs_dbl, dbl_case);
	vs_pt_cmov(&vs_add, &vs_q, pzero);
	*r = vs_add;
}

/* Jacobian plus Jacobian. q is not modified. */
static void vs_pt_add_jj(struct vs_ws *ws, vs_pt *r, const vs_pt *p, const vs_pt *q) {
	vs_pt src;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero, qzero;

	src = *p;
	vs_fe_sqr(ws, vs_f[0], src.z);
	vs_fe_sqr(ws, vs_f[1], q->z);
	vs_fe_mul(ws, vs_f[2], src.x, vs_f[1]);
	vs_fe_mul(ws, vs_f[3], q->x, vs_f[0]);
	vs_fe_mul(ws, vs_f[4], q->z, vs_f[1]);
	vs_fe_mul(ws, vs_f[4], src.y, vs_f[4]);
	vs_fe_mul(ws, vs_f[5], src.z, vs_f[0]);
	vs_fe_mul(ws, vs_f[5], q->y, vs_f[5]);
	vs_fe_sub(ws, vs_f[6], vs_f[3], vs_f[2]);
	vs_fe_sub(ws, vs_f[7], vs_f[5], vs_f[4]);
	hzero = vs_is_zero(vs_f[6]);
	rzero = vs_is_zero(vs_f[7]);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;
	qzero = q->inf & 1u;
	vs_fe_sqr(ws, vs_f[8], vs_f[6]);
	vs_fe_add(ws, vs_f[8], vs_f[8], vs_f[8]);
	vs_fe_add(ws, vs_f[8], vs_f[8], vs_f[8]);
	vs_fe_mul(ws, vs_f[9], vs_f[6], vs_f[8]);
	vs_fe_mul(ws, vs_f[11], vs_f[2], vs_f[8]);
	vs_fe_add(ws, vs_f[10], vs_f[7], vs_f[7]);
	vs_fe_sqr(ws, vs_f[12], vs_f[10]);
	vs_fe_sub(ws, vs_f[12], vs_f[12], vs_f[9]);
	vs_fe_sub(ws, vs_f[12], vs_f[12], vs_f[11]);
	vs_fe_sub(ws, vs_add.x, vs_f[12], vs_f[11]);
	vs_fe_sub(ws, vs_f[12], vs_f[11], vs_add.x);
	vs_fe_mul(ws, vs_f[12], vs_f[10], vs_f[12]);
	vs_fe_mul(ws, vs_f[13], vs_f[4], vs_f[9]);
	vs_fe_add(ws, vs_f[13], vs_f[13], vs_f[13]);
	vs_fe_sub(ws, vs_add.y, vs_f[12], vs_f[13]);
	vs_fe_add(ws, vs_f[14], src.z, q->z);
	vs_fe_sqr(ws, vs_f[14], vs_f[14]);
	vs_fe_sub(ws, vs_f[14], vs_f[14], vs_f[0]);
	vs_fe_sub(ws, vs_f[14], vs_f[14], vs_f[1]);
	vs_fe_mul(ws, vs_add.z, vs_f[14], vs_f[6]);
	vs_add.inf = 0;
	vs_pt_dbl(ws, &vs_dbl, &src);
	vs_pt_inf(&vs_inf);
	vs_q = *q;
	vs_pt_cmov(&vs_add, &vs_inf, inv_case);
	vs_pt_cmov(&vs_add, &vs_dbl, dbl_case);
	vs_pt_cmov(&vs_add, &vs_q, pzero);
	vs_pt_cmov(&vs_add, &src, qzero);
	*r = vs_add;
}

static int vs_to_affine(struct vs_ws *ws, uint32_t *x, uint32_t *y, const vs_pt *p) {
	uint32_t zi[VS_LIMBS];
	uint32_t zuse[VS_LIMBS];
	uint32_t one[VS_LIMBS];
	uint32_t bad;

	bad = (p->inf & 1u) | vs_is_zero(p->z);
	mp_crypto_bn_zero(one, VS_LIMBS);
	one[0] = 1;
	mp_crypto_bn_copy(zuse, p->z, VS_LIMBS);
	vs_cmov(zuse, one, bad);
	mp_crypto_bn_zero(zi, VS_LIMBS);
	if(mp_crypto_bn_modinv(zi, zuse, vs_p, VS_LIMBS) != TRUE)
		bad = 1;
	vs_fe_sqr(ws, vs_f[0], zi);
	vs_fe_mul(ws, x, p->x, vs_f[0]);
	vs_fe_mul(ws, vs_f[1], vs_f[0], zi);
	vs_fe_mul(ws, y, p->y, vs_f[1]);
	mp_crypto_wipe(zi, sizeof(zi));
	mp_crypto_wipe(zuse, sizeof(zuse));
	mp_crypto_wipe(one, sizeof(one));
	return((int)mp_ct_public(bad ^ 1u));
}

static void vs_ladder(struct vs_ws *ws, vs_pt *r, const uint8_t *be, int nbits, const vs_pt *base) {
	int i;

	vs_pt_inf(&vs_R);
	for(i = 0; i < nbits; i++) {
		uint32_t bit = (be[i >> 3] >> (7 - (i & 7))) & 1u;

		vs_pt_dbl(ws, &vs_R, &vs_R);
		vs_pt_add(ws, &vs_T, &vs_R, base);
		vs_pt_cmov(&vs_R, &vs_T, bit);
	}
	*r = vs_R;
}

static int vs_export(struct vs_ws *ws, uint8_t *ox, uint8_t *oy, const vs_pt *p) {
	uint32_t x[VS_LIMBS];
	uint32_t y[VS_LIMBS];
	uint32_t inf;
	uint32_t mask;
	unsigned int i;
	int ok;

	inf = (p->inf & 1u) | vs_is_zero(p->z);
	mask = mp_ct_mask(inf);
	/* Always invert: identity substitutes Z = 1 and then publishes zeros. */
	ok = vs_to_affine(ws, x, y, p);
	mp_crypto_bn_to_le(ox, VS_BYTES, x, VS_LIMBS);
	mp_crypto_bn_to_le(oy, VS_BYTES, y, VS_LIMBS);
	for(i = 0; i < VS_BYTES; i++) {
		ox[i] = (uint8_t)mp_ct_select(mask, 0, ox[i]);
		oy[i] = (uint8_t)mp_ct_select(mask, 0, oy[i]);
	}
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	return(ok | (int)inf);
}

static uint32_t vs_on_curve_fe(struct vs_ws *ws, const uint32_t *x, const uint32_t *y) {
	vs_fe_sqr(ws, vs_f[0], y);
	vs_fe_sqr(ws, vs_f[1], x);
	vs_fe_mul(ws, vs_f[1], vs_f[1], x);
	vs_fe_add(ws, vs_f[1], vs_f[1], vs_b);
	return(vs_eq(vs_f[0], vs_f[1]));
}

static uint32_t vs_ident_fe(const uint32_t *x, const uint32_t *y) {
	return(vs_is_zero(x) & vs_is_zero(y));
}

/* Load a canonical affine point or the identity. 1 on success. */
static int vs_load_affine(struct vs_ws *ws, vs_pt *p, const uint8_t *x, const uint8_t *y) {
	uint32_t xl[VS_LIMBS];
	uint32_t yl[VS_LIMBS];
	uint32_t ident, on, bad;

	if(!x || !y)
		return(0);
	mp_crypto_bn_from_le(xl, VS_LIMBS, x, VS_BYTES);
	mp_crypto_bn_from_le(yl, VS_LIMBS, y, VS_BYTES);
	ident = vs_ident_fe(xl, yl);
	bad = (vs_below(xl, vs_p) ^ 1u) | (vs_below(yl, vs_p) ^ 1u);
	on = vs_on_curve_fe(ws, xl, yl);
	bad |= (ident | on) ^ 1u;
	if(!mp_ct_public(bad)) {
		if(ident)
			vs_pt_inf(p);
		else
			vs_pt_set(p, xl, yl);
	}
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
	return(mp_ct_public(bad) ? 0 : 1);
}

/*
 * Tonelli-Shanks. p - 1 = 2^32 * t, t odd, non-residue 5.
 * Always 32 outer steps. A non-square leaves ok = 0 and r = 0.
 */
static int vs_fe_sqrt(struct vs_ws *ws, uint32_t *r, const uint32_t *a) {
	uint32_t c[VS_LIMBS], u[VS_LIMBS], b[VS_LIMBS], b2[VS_LIMBS];
	uint32_t tmp[VS_LIMBS], one[VS_LIMBS], chk[VS_LIMBS];
	uint32_t m, step, j, k, i, found, uone, ok, hit, expn;
	int good;

	mp_crypto_bn_zero(one, VS_LIMBS);
	one[0] = 1;
	if(vs_is_zero(a)) {
		mp_crypto_bn_zero(r, VS_LIMBS);
		mp_crypto_wipe(one, sizeof(one));
		return(1);
	}
	mp_crypto_bn_copy(c, vs_zt, VS_LIMBS);
	if(!vs_fe_pow(r, a, vs_thalf) || !vs_fe_pow(u, a, vs_t)) {
		mp_crypto_bn_zero(r, VS_LIMBS);
		mp_crypto_wipe(one, sizeof(one));
		return(0);
	}
	m = VS_S;
	ok = 1;
	for(step = 0; step < VS_S; step++) {
		uone = vs_eq(u, one);
		mp_crypto_bn_copy(tmp, u, VS_LIMBS);
		found = 0;
		i = 0;
		for(j = 1; j < VS_S; j++) {
			vs_fe_sqr(ws, tmp, tmp);
			hit = vs_eq(tmp, one) & (found ^ 1u) & mp_ct_lt(j, m) & (uone ^ 1u);
			i = mp_ct_select(mp_ct_mask(hit), j, i);
			found |= hit;
		}
		ok &= uone | found;
		expn = m - i - 1u;
		mp_crypto_bn_copy(b, c, VS_LIMBS);
		for(k = 0; k < VS_S - 1u; k++) {
			vs_fe_sqr(ws, b2, b);
			vs_cmov(b, b2, mp_ct_lt(k, expn) & (uone ^ 1u));
		}
		vs_fe_mul(ws, tmp, r, b);
		vs_cmov(r, tmp, uone ^ 1u);
		vs_fe_sqr(ws, b2, b);
		vs_fe_mul(ws, tmp, u, b2);
		vs_cmov(u, tmp, uone ^ 1u);
		vs_cmov(c, b2, uone ^ 1u);
		m = mp_ct_select(mp_ct_mask(uone), m, i);
	}
	vs_fe_sqr(ws, chk, r);
	good = (int)(ok & vs_eq(chk, a) & vs_eq(u, one));
	mp_crypto_bn_zero(tmp, VS_LIMBS);
	vs_cmov(r, tmp, (uint32_t)good ^ 1u);
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(u, sizeof(u));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(b2, sizeof(b2));
	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(chk, sizeof(chk));
	return(good);
}

static mp_bool_t vs_mul_public(struct vs_ws *ws, uint8_t *ox, uint8_t *oy, const uint8_t *k, const uint8_t *x, const uint8_t *y) {
	uint32_t sc[VS_LIMBS];
	uint8_t be[VS_BYTES];
	int ok = 0;

	if(!k || !x || !y || !ox || !oy)
		return(NO);
	if(vs_overlap(ox, VS_BYTES, x, VS_BYTES) || vs_overlap(ox, VS_BYTES, y, VS_BYTES))
		return(NO);
	if(vs_overlap(oy, VS_BYTES, x, VS_BYTES) || vs_overlap(oy, VS_BYTES, y, VS_BYTES))
		return(NO);
	if(vs_overlap(ox, VS_BYTES, k, VS_BYTES) || vs_overlap(oy, VS_BYTES, k, VS_BYTES))
		return(NO);
	mp_crypto_bn_from_le(sc, VS_LIMBS, k, VS_BYTES);
	if(mp_ct_public(vs_below(sc, vs_n) ^ 1u)) {
		mp_crypto_wipe(sc, sizeof(sc));
		return(NO);
	}
	if(!vs_load_affine(ws, &vs_base, x, y)) {
		mp_crypto_wipe(sc, sizeof(sc));
		return(NO);
	}
	mp_crypto_bn_to_be(be, VS_BYTES, sc, VS_LIMBS);
	if(vs_base.inf)
		vs_pt_inf(&vs_R);
	else
		vs_ladder(ws, &vs_R, be, VS_BYTES << 3, &vs_base);
	ok = vs_export(ws, ox, oy, &vs_R);
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_wipe(be, sizeof(be));
	return(ok ? YES : NO);
}

#ifdef MP_CRYPTO_SCA
/* k + m*n fits in 255+32 bits because k < n and m < 2^32. */
static void vs_blind_scalar(uint8_t *be, const uint32_t *k, uint32_t m) {
	uint32_t wide[VS_LIMBS + 2];
	uint64_t c = 0;
	int i;

	m |= (uint32_t)mp_ct_is_zero(m);
	mp_crypto_bn_zero(wide, VS_LIMBS + 2);
	for(i = 0; i < VS_LIMBS; i++) {
		uint64_t p = mp_ct_mul(m, vs_n[i]);

		c += p + k[i];
		wide[i] = (uint32_t)c;
		c >>= 32;
	}
	wide[VS_LIMBS] = (uint32_t)c;
	mp_crypto_bn_to_be(be, VS_BYTES + 4, wide, VS_LIMBS + 1);
	mp_crypto_wipe(wide, sizeof(wide));
}

static void vs_scale(struct vs_ws *ws, vs_pt *p, const uint32_t *lam) {
	uint32_t l2[VS_LIMBS];

	vs_fe_sqr(ws, l2, lam);
	vs_fe_mul(ws, p->x, p->x, l2);
	vs_fe_mul(ws, p->y, p->y, l2);
	vs_fe_mul(ws, p->y, p->y, lam);
	mp_crypto_bn_copy(p->z, lam, VS_LIMBS);
	p->inf = 0;
	mp_crypto_wipe(l2, sizeof(l2));
}

static void vs_lambda(uint32_t *lam, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[VS_BYTES];
	uint32_t one[VS_LIMBS];
	uint32_t wide[VS_LIMBS];

	mp_crypto_mask_fill(rng, raw, VS_BYTES);
	mp_crypto_bn_from_le(wide, VS_LIMBS, raw, VS_BYTES);
	/* A 32-byte draw can be above 2p: p is 255 bits. Full reduction. */
	mp_crypto_bn_mod(lam, wide, VS_LIMBS, vs_p, VS_LIMBS);
	mp_crypto_bn_zero(one, VS_LIMBS);
	one[0] = 1;
	vs_cmov(lam, one, vs_is_zero(lam));
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(wide, sizeof(wide));
}

static mp_bool_t vs_mul_secret(struct vs_ws *ws, uint8_t *ox, uint8_t *oy, const uint8_t *k, const uint8_t *x, const uint8_t *y) {
	mp_crypto_mask_rng_t rng;
	uint32_t sc[VS_LIMBS];
	uint32_t lam[VS_LIMBS];
	uint8_t be[VS_BYTES + 4];
	int ok = 0;
	int started = 0;
	int i;

	if(!k || !x || !y || !ox || !oy)
		return(NO);
	if(vs_overlap(ox, VS_BYTES, x, VS_BYTES) || vs_overlap(ox, VS_BYTES, y, VS_BYTES))
		return(NO);
	if(vs_overlap(oy, VS_BYTES, x, VS_BYTES) || vs_overlap(oy, VS_BYTES, y, VS_BYTES))
		return(NO);
	if(vs_overlap(ox, VS_BYTES, k, VS_BYTES) || vs_overlap(oy, VS_BYTES, k, VS_BYTES))
		return(NO);
	mp_crypto_bn_from_le(sc, VS_LIMBS, k, VS_BYTES);
	if(mp_ct_public(vs_below(sc, vs_n) ^ 1u)) {
		mp_crypto_wipe(sc, sizeof(sc));
		return(NO);
	}
	if(!vs_load_affine(ws, &vs_base, x, y)) {
		mp_crypto_wipe(sc, sizeof(sc));
		return(NO);
	}
	if(mp_crypto_mask_start(&rng) != TRUE) {
		mp_crypto_wipe(sc, sizeof(sc));
		return(NO);
	}
	started = 1;
	if(vs_base.inf) {
		memset(ox, 0, VS_BYTES);
		memset(oy, 0, VS_BYTES);
		ok = 1;
	}
	else {
		vs_lambda(lam, &rng);
		vs_scale(ws, &vs_base, lam);
		vs_blind_scalar(be, sc, mp_crypto_mask_word(&rng));
		vs_pt_inf(&vs_R);
		for(i = 0; i < (VS_BYTES << 3) + 32; i++) {
			uint32_t bit = (be[i >> 3] >> (7 - (i & 7))) & 1u;

			vs_pt_dbl(ws, &vs_R, &vs_R);
			vs_pt_add_jj(ws, &vs_T, &vs_R, &vs_base);
			vs_pt_cmov(&vs_R, &vs_T, bit);
			MP_CRYPTO_MASK_PROBE(vs_R.x[0]);
		}
		ok = vs_export(ws, ox, oy, &vs_R);
	}
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_wipe(lam, sizeof(lam));
	mp_crypto_wipe(be, sizeof(be));
	if(started)
		mp_crypto_mask_stop(&rng);
	return(ok ? YES : NO);
}
#endif

void mp_crypto_vesta_base(uint8_t *x, uint8_t *y) {
	if(x && y) {
		mp_crypto_bn_to_le(x, VS_BYTES, vs_gx, VS_LIMBS);
		mp_crypto_bn_to_le(y, VS_BYTES, vs_gy, VS_LIMBS);
	}
}

mp_bool_t mp_crypto_vesta_encode(uint8_t *out, const uint8_t *x, const uint8_t *y) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct vs_ws *ws;
	uint32_t xl[VS_LIMBS];
	uint32_t yl[VS_LIMBS];
	uint32_t ident, on, bad;
	mp_bool_t ret = NO;

	key = mp_crypto_pool_take(&vs_pool, &slot);
	ws = &vs_ws[slot];
	bn = mp_crypto_bn_enter();
	if(!out || !x || !y)
		goto out;
	mp_crypto_bn_from_le(xl, VS_LIMBS, x, VS_BYTES);
	mp_crypto_bn_from_le(yl, VS_LIMBS, y, VS_BYTES);
	ident = vs_ident_fe(xl, yl);
	bad = (vs_below(xl, vs_p) ^ 1u) | (vs_below(yl, vs_p) ^ 1u);
	on = vs_on_curve_fe(ws, xl, yl);
	bad |= (ident | on) ^ 1u;
	if(!mp_ct_public(bad)) {
		memcpy(out, x, VS_BYTES);
		out[31] = (uint8_t)((out[31] & 0x7fu) | ((yl[0] & 1u) << 7));
		if(ident)
			memset(out, 0, VS_BYTES);
		ret = YES;
	}
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
out:
	vs_wipe(ws);
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&vs_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_vesta_decode(uint8_t *x, uint8_t *y, const uint8_t *in) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct vs_ws *ws;
	uint8_t tmp[VS_BYTES];
	uint32_t xl[VS_LIMBS], yl[VS_LIMBS], rhs[VS_LIMBS], yneg[VS_LIMBS];
	uint32_t ysign, ident, square, flip;
	mp_bool_t ret = NO;

	key = mp_crypto_pool_take(&vs_pool, &slot);
	ws = &vs_ws[slot];
	bn = mp_crypto_bn_enter();
	if(!x || !y || !in)
		goto out;
	memcpy(tmp, in, VS_BYTES);
	ysign = (uint32_t)(tmp[31] >> 7);
	tmp[31] &= 0x7fu;
	mp_crypto_bn_from_le(xl, VS_LIMBS, tmp, VS_BYTES);
	if(mp_ct_public(vs_below(xl, vs_p) ^ 1u))
		goto wipe;
	ident = vs_is_zero(xl) & (ysign ^ 1u);
	if(mp_ct_public(ident)) {
		memset(x, 0, VS_BYTES);
		memset(y, 0, VS_BYTES);
		ret = YES;
		goto wipe;
	}
	if(mp_ct_public(vs_is_zero(xl) & ysign))
		goto wipe;
	vs_fe_sqr(ws, vs_f[0], xl);
	vs_fe_mul(ws, vs_f[0], vs_f[0], xl);
	vs_fe_add(ws, rhs, vs_f[0], vs_b);
	square = (uint32_t)vs_fe_sqrt(ws, yl, rhs);
	if(!mp_ct_public(square))
		goto wipe;
	vs_fe_neg(ws, yneg, yl);
	flip = (yl[0] & 1u) ^ ysign;
	vs_cmov(yl, yneg, flip);
	mp_crypto_bn_to_le(x, VS_BYTES, xl, VS_LIMBS);
	mp_crypto_bn_to_le(y, VS_BYTES, yl, VS_LIMBS);
	ret = YES;
wipe:
	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
	mp_crypto_wipe(rhs, sizeof(rhs));
	mp_crypto_wipe(yneg, sizeof(yneg));
out:
	vs_wipe(ws);
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&vs_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_vesta_on_curve(const uint8_t *x, const uint8_t *y) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct vs_ws *ws;
	vs_pt p;
	mp_bool_t ret = NO;

	key = mp_crypto_pool_take(&vs_pool, &slot);
	ws = &vs_ws[slot];
	bn = mp_crypto_bn_enter();
	if(vs_load_affine(ws, &p, x, y))
		ret = YES;
	mp_crypto_wipe(&p, sizeof(p));
	vs_wipe(ws);
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&vs_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_vesta_subgroup(const uint8_t *x, const uint8_t *y) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct vs_ws *ws;
	uint8_t nle[VS_BYTES];
	uint8_t be[VS_BYTES];
	uint8_t ox[VS_BYTES], oy[VS_BYTES];
	vs_pt p;
	mp_bool_t ret = NO;

	key = mp_crypto_pool_take(&vs_pool, &slot);
	ws = &vs_ws[slot];
	bn = mp_crypto_bn_enter();
	if(!vs_load_affine(ws, &p, x, y))
		goto out;
	if(p.inf) {
		ret = YES;
		goto out;
	}
	mp_crypto_bn_to_le(nle, VS_BYTES, vs_n, VS_LIMBS);
	mp_crypto_bn_to_be(be, VS_BYTES, vs_n, VS_LIMBS);
	vs_ladder(ws, &vs_R, be, VS_BYTES << 3, &p);
	if(vs_export(ws, ox, oy, &vs_R)) {
		uint32_t z = 0;
		unsigned int i;

		for(i = 0; i < VS_BYTES; i++)
			z |= ox[i] | oy[i];
		if(mp_ct_public(mp_ct_is_zero(z)))
			ret = YES;
	}
	mp_crypto_wipe(nle, sizeof(nle));
	mp_crypto_wipe(be, sizeof(be));
	mp_crypto_wipe(ox, sizeof(ox));
	mp_crypto_wipe(oy, sizeof(oy));
out:
	mp_crypto_wipe(&p, sizeof(p));
	vs_wipe(ws);
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&vs_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_vesta_scalar_ok(const uint8_t *k) {
	uint32_t sc[VS_LIMBS];
	mp_bool_t ret = NO;

	if(!k)
		return(NO);
	mp_crypto_bn_from_le(sc, VS_LIMBS, k, VS_BYTES);
	ret = mp_ct_public(vs_below(sc, vs_n)) ? YES : NO;
	mp_crypto_wipe(sc, sizeof(sc));
	return(ret);
}

mp_bool_t mp_crypto_vesta_add(uint8_t *ox, uint8_t *oy, const uint8_t *px, const uint8_t *py, const uint8_t *qx, const uint8_t *qy) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct vs_ws *ws;
	vs_pt p, q, r;
	mp_bool_t ret = NO;

	key = mp_crypto_pool_take(&vs_pool, &slot);
	ws = &vs_ws[slot];
	bn = mp_crypto_bn_enter();
	if(!ox || !oy)
		goto out;
	if(vs_overlap(ox, VS_BYTES, px, VS_BYTES) || vs_overlap(ox, VS_BYTES, py, VS_BYTES))
		goto out;
	if(vs_overlap(oy, VS_BYTES, px, VS_BYTES) || vs_overlap(oy, VS_BYTES, py, VS_BYTES))
		goto out;
	if(vs_overlap(ox, VS_BYTES, qx, VS_BYTES) || vs_overlap(ox, VS_BYTES, qy, VS_BYTES))
		goto out;
	if(vs_overlap(oy, VS_BYTES, qx, VS_BYTES) || vs_overlap(oy, VS_BYTES, qy, VS_BYTES))
		goto out;
	if(!vs_load_affine(ws, &p, px, py) || !vs_load_affine(ws, &q, qx, qy))
		goto out;
	vs_pt_add_jj(ws, &r, &p, &q);
	if(vs_export(ws, ox, oy, &r))
		ret = YES;
	mp_crypto_wipe(&p, sizeof(p));
	mp_crypto_wipe(&q, sizeof(q));
	mp_crypto_wipe(&r, sizeof(r));
out:
	vs_wipe(ws);
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&vs_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_vesta_mul_public(uint8_t *ox, uint8_t *oy, const uint8_t *k, const uint8_t *x, const uint8_t *y) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct vs_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&vs_pool, &slot);
	ws = &vs_ws[slot];
	bn = mp_crypto_bn_enter();
	ret = vs_mul_public(ws, ox, oy, k, x, y);
	vs_wipe(ws);
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&vs_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_vesta_mul(uint8_t *ox, uint8_t *oy, const uint8_t *k, const uint8_t *x, const uint8_t *y) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct vs_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&vs_pool, &slot);
	ws = &vs_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_SCA
	ret = vs_mul_secret(ws, ox, oy, k, x, y);
#else
	ret = vs_mul_public(ws, ox, oy, k, x, y);
#endif
	vs_wipe(ws);
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&vs_pool, slot, key);
	return(ret);
}

mp_bool_t mp_crypto_vesta_base_mul(uint8_t *ox, uint8_t *oy, const uint8_t *k) {
	uint8_t gx[VS_BYTES], gy[VS_BYTES];
	mp_bool_t ret;

	mp_crypto_vesta_base(gx, gy);
	ret = mp_crypto_vesta_mul(ox, oy, k, gx, gy);
	mp_crypto_wipe(gx, sizeof(gx));
	mp_crypto_wipe(gy, sizeof(gy));
	return(ret);
}

/**@}*/

#endif
