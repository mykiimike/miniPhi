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

#ifdef SUPPORT_COMMON_CRYPTO_ECC_PALLAS

#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/mask.h>
#include "pallas.h"

/**
@defgroup mpCommonPallas Pallas

@ingroup mpCommon

@brief Pallas (Pasta) group: y^2 = x^3 + 5, cofactor 1

The field is eight 32-bit limbs. Coordinates and scalars are 32-byte
little-endian integers strictly below the modulus. Points are Jacobian.
A public scalar multiplication is a fixed 256-step ladder and one
inversion. Field products are mp_crypto_bn_mul then mp_crypto_bn_mod.
With MP_CRYPTO_SCA a secret scalar is k + m*n on a randomly scaled base.
No mask entropy fails that entry and writes nothing.

The field helpers take the modulus as an argument so a Vesta module can
reuse them: Vesta's base field is this curve's scalar field, and both
curves have a = 0, b = 5.

@{
*/

#define PL_N 8
#define PL_S 32

static const uint32_t _pallas_p[PL_N] = {
	0x00000001, 0x992d30ed, 0x094cf91b, 0x224698fc, 0x00000000, 0x00000000, 0x00000000, 0x40000000,
};
static const uint32_t _pallas_n[PL_N] = {
	0x00000001, 0x8c46eb21, 0x0994a8dd, 0x224698fc, 0x00000000, 0x00000000, 0x00000000, 0x40000000,
};
static const uint32_t _pallas_b[PL_N] = {
	0x00000005, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
};
static const uint32_t _pallas_gx[PL_N] = {
	0x00000000, 0x992d30ed, 0x094cf91b, 0x224698fc, 0x00000000, 0x00000000, 0x00000000, 0x40000000,
};
static const uint32_t _pallas_gy[PL_N] = {
	0x00000002, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
};
/* (p - 1) / 2, for the Euler criterion */
static const uint32_t _pallas_pm1_2[PL_N] = {
	0x80000000, 0xcc969876, 0x04a67c8d, 0x11234c7e, 0x00000000, 0x00000000, 0x00000000, 0x20000000,
};
/* p - 1 = 2^32 * t. t and (t + 1) / 2 for Tonelli-Shanks. */
static const uint32_t _pallas_t[PL_N] = {
	0x992d30ed, 0x094cf91b, 0x224698fc, 0x00000000, 0x00000000, 0x00000000, 0x40000000, 0x00000000,
};
static const uint32_t _pallas_tp1_2[PL_N] = {
	0xcc969877, 0x04a67c8d, 0x11234c7e, 0x00000000, 0x00000000, 0x00000000, 0x20000000, 0x00000000,
};

typedef struct {
	uint32_t x[PL_N];
	uint32_t y[PL_N];
	uint32_t z[PL_N];
	uint32_t inf;
} pl_pt;

struct _pallas_ws {
	uint32_t f[16][PL_N];
	uint32_t prod[PL_N * 2];
	pl_pt R, T, add, dbl, inf, q, base;
};

static uint32_t pl_is_zero(const uint32_t *a) {
	uint32_t acc = 0;
	int i;

	for(i = 0; i < PL_N; i++)
		acc |= a[i];
	return(mp_ct_is_zero(acc));
}

static uint32_t pl_eq(const uint32_t *a, const uint32_t *b) {
	uint32_t d = 0;
	int i;

	for(i = 0; i < PL_N; i++)
		d |= a[i] ^ b[i];
	return(mp_ct_is_zero(d));
}

static void pl_cmov(uint32_t *dst, const uint32_t *src, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);
	int i;

	for(i = 0; i < PL_N; i++)
		dst[i] = mp_ct_select(mask, src[i], dst[i]);
}

static uint32_t pl_below(const uint32_t *a, const uint32_t *m) {
	uint32_t tmp[PL_N];
	uint32_t br = mp_crypto_bn_sub(tmp, a, m, PL_N);

	mp_crypto_wipe(tmp, sizeof(tmp));
	return(br);
}

static void pl_fe_add(struct _pallas_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m) {
	(void)ws;
	mp_crypto_bn_add_mod(r, a, b, m, PL_N);
}

static void pl_fe_sub(struct _pallas_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m) {
	(void)ws;
	mp_crypto_bn_sub_mod(r, a, b, m, PL_N);
}

static void pl_fe_mul(struct _pallas_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m) {
	mp_crypto_bn_mul(ws->prod, a, b, PL_N);
	mp_crypto_bn_mod(r, ws->prod, PL_N + PL_N, m, PL_N);
	mp_crypto_wipe(ws->prod, sizeof(ws->prod));
}

static void pl_fe_sqr(struct _pallas_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *m) {
	pl_fe_mul(ws, r, a, a, m);
}

static mp_ret_t pl_fe_pow(uint32_t *r, const uint32_t *base, const uint32_t *exp, const uint32_t *m) {
	return(mp_crypto_bn_modexp(r, base, exp, PL_N, m, PL_N));
}

static void pl_pt_cmov(pl_pt *d, const pl_pt *s, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);

	pl_cmov(d->x, s->x, bit);
	pl_cmov(d->y, s->y, bit);
	pl_cmov(d->z, s->z, bit);
	d->inf = mp_ct_select(mask, s->inf, d->inf);
}

static void pl_pt_inf(pl_pt *p) {
	mp_crypto_wipe(p, sizeof(*p));
	p->inf = 1;
}

static void pl_pt_set(pl_pt *p, const uint32_t *x, const uint32_t *y) {
	mp_crypto_wipe(p, sizeof(*p));
	mp_crypto_bn_copy(p->x, x, PL_N);
	mp_crypto_bn_copy(p->y, y, PL_N);
	p->z[0] = 1;
}

/* a = 0: the slope is 3*X^2. Output may alias the input. */
static void pl_pt_dbl(struct _pallas_ws *ws, pl_pt *r, const pl_pt *p) {
	pl_pt src = *p;
	const uint32_t *m = _pallas_p;

	pl_fe_sqr(ws, ws->f[0], src.z, m);
	pl_fe_sqr(ws, ws->f[1], src.y, m);
	pl_fe_mul(ws, ws->f[2], src.x, ws->f[1], m);
	pl_fe_sqr(ws, ws->f[3], src.x, m);
	pl_fe_add(ws, ws->f[4], ws->f[3], ws->f[3], m);
	pl_fe_add(ws, ws->f[3], ws->f[4], ws->f[3], m);
	pl_fe_add(ws, ws->f[4], ws->f[2], ws->f[2], m);
	pl_fe_add(ws, ws->f[4], ws->f[4], ws->f[4], m);
	pl_fe_add(ws, ws->f[4], ws->f[4], ws->f[4], m);
	pl_fe_sqr(ws, ws->f[5], ws->f[3], m);
	pl_fe_sub(ws, r->x, ws->f[5], ws->f[4], m);
	pl_fe_sqr(ws, ws->f[5], ws->f[1], m);
	pl_fe_add(ws, ws->f[5], ws->f[5], ws->f[5], m);
	pl_fe_add(ws, ws->f[5], ws->f[5], ws->f[5], m);
	pl_fe_add(ws, ws->f[5], ws->f[5], ws->f[5], m);
	pl_fe_add(ws, ws->f[6], ws->f[2], ws->f[2], m);
	pl_fe_add(ws, ws->f[6], ws->f[6], ws->f[6], m);
	pl_fe_sub(ws, ws->f[6], ws->f[6], r->x, m);
	pl_fe_mul(ws, ws->f[6], ws->f[3], ws->f[6], m);
	pl_fe_sub(ws, r->y, ws->f[6], ws->f[5], m);
	pl_fe_add(ws, ws->f[6], src.y, src.z, m);
	pl_fe_sqr(ws, ws->f[6], ws->f[6], m);
	pl_fe_sub(ws, ws->f[6], ws->f[6], ws->f[1], m);
	pl_fe_sub(ws, r->z, ws->f[6], ws->f[0], m);
	r->inf = src.inf;
	mp_crypto_wipe(&src, sizeof(src));
}

/* Jacobian p plus an affine q. q is never infinity. */
static void pl_pt_add(struct _pallas_ws *ws, pl_pt *r, const pl_pt *p, const pl_pt *q) {
	pl_pt src;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero;
	const uint32_t *m = _pallas_p;

	src = *p;
	pl_fe_sqr(ws, ws->f[0], src.z, m);
	pl_fe_mul(ws, ws->f[1], src.z, ws->f[0], m);
	pl_fe_mul(ws, ws->f[2], q->x, ws->f[0], m);
	pl_fe_mul(ws, ws->f[3], q->y, ws->f[1], m);
	pl_fe_sub(ws, ws->f[4], ws->f[2], src.x, m);
	pl_fe_sub(ws, ws->f[5], ws->f[3], src.y, m);
	hzero = pl_is_zero(ws->f[4]);
	rzero = pl_is_zero(ws->f[5]);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;
	pl_fe_sqr(ws, ws->f[6], ws->f[4], m);
	pl_fe_add(ws, ws->f[7], ws->f[6], ws->f[6], m);
	pl_fe_add(ws, ws->f[7], ws->f[7], ws->f[7], m);
	pl_fe_mul(ws, ws->f[8], ws->f[4], ws->f[7], m);
	pl_fe_mul(ws, ws->f[9], src.x, ws->f[7], m);
	pl_fe_add(ws, ws->f[5], ws->f[5], ws->f[5], m);
	pl_fe_sqr(ws, ws->f[10], ws->f[5], m);
	pl_fe_sub(ws, ws->f[10], ws->f[10], ws->f[8], m);
	pl_fe_sub(ws, ws->f[10], ws->f[10], ws->f[9], m);
	pl_fe_sub(ws, ws->add.x, ws->f[10], ws->f[9], m);
	pl_fe_sub(ws, ws->f[10], ws->f[9], ws->add.x, m);
	pl_fe_mul(ws, ws->f[10], ws->f[5], ws->f[10], m);
	pl_fe_mul(ws, ws->f[11], src.y, ws->f[8], m);
	pl_fe_add(ws, ws->f[11], ws->f[11], ws->f[11], m);
	pl_fe_sub(ws, ws->add.y, ws->f[10], ws->f[11], m);
	pl_fe_add(ws, ws->f[10], src.z, ws->f[4], m);
	pl_fe_sqr(ws, ws->f[10], ws->f[10], m);
	pl_fe_sub(ws, ws->f[10], ws->f[10], ws->f[0], m);
	pl_fe_sub(ws, ws->add.z, ws->f[10], ws->f[6], m);
	ws->add.inf = 0;
	pl_pt_dbl(ws, &ws->dbl, &src);
	pl_pt_inf(&ws->inf);
	pl_pt_set(&ws->q, q->x, q->y);
	pl_pt_cmov(&ws->add, &ws->inf, inv_case);
	pl_pt_cmov(&ws->add, &ws->dbl, dbl_case);
	pl_pt_cmov(&ws->add, &ws->q, pzero);
	*r = ws->add;
	mp_crypto_wipe(&src, sizeof(src));
}

/* Jacobian plus Jacobian. q is not modified. */
static void pl_pt_add_jj(struct _pallas_ws *ws, pl_pt *r, const pl_pt *p, const pl_pt *q) {
	pl_pt src;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero, qzero;
	const uint32_t *m = _pallas_p;

	src = *p;
	pl_fe_sqr(ws, ws->f[0], src.z, m);
	pl_fe_sqr(ws, ws->f[1], q->z, m);
	pl_fe_mul(ws, ws->f[2], src.x, ws->f[1], m);
	pl_fe_mul(ws, ws->f[3], q->x, ws->f[0], m);
	pl_fe_mul(ws, ws->f[4], q->z, ws->f[1], m);
	pl_fe_mul(ws, ws->f[4], src.y, ws->f[4], m);
	pl_fe_mul(ws, ws->f[5], src.z, ws->f[0], m);
	pl_fe_mul(ws, ws->f[5], q->y, ws->f[5], m);
	pl_fe_sub(ws, ws->f[6], ws->f[3], ws->f[2], m);
	pl_fe_sub(ws, ws->f[7], ws->f[5], ws->f[4], m);
	hzero = pl_is_zero(ws->f[6]);
	rzero = pl_is_zero(ws->f[7]);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;
	qzero = q->inf & 1u;
	pl_fe_sqr(ws, ws->f[8], ws->f[6], m);
	pl_fe_add(ws, ws->f[8], ws->f[8], ws->f[8], m);
	pl_fe_add(ws, ws->f[8], ws->f[8], ws->f[8], m);
	pl_fe_mul(ws, ws->f[9], ws->f[6], ws->f[8], m);
	pl_fe_mul(ws, ws->f[11], ws->f[2], ws->f[8], m);
	pl_fe_add(ws, ws->f[10], ws->f[7], ws->f[7], m);
	pl_fe_sqr(ws, ws->f[12], ws->f[10], m);
	pl_fe_sub(ws, ws->f[12], ws->f[12], ws->f[9], m);
	pl_fe_sub(ws, ws->f[12], ws->f[12], ws->f[11], m);
	pl_fe_sub(ws, ws->add.x, ws->f[12], ws->f[11], m);
	pl_fe_sub(ws, ws->f[12], ws->f[11], ws->add.x, m);
	pl_fe_mul(ws, ws->f[12], ws->f[10], ws->f[12], m);
	pl_fe_mul(ws, ws->f[13], ws->f[4], ws->f[9], m);
	pl_fe_add(ws, ws->f[13], ws->f[13], ws->f[13], m);
	pl_fe_sub(ws, ws->add.y, ws->f[12], ws->f[13], m);
	pl_fe_add(ws, ws->f[14], src.z, q->z, m);
	pl_fe_sqr(ws, ws->f[14], ws->f[14], m);
	pl_fe_sub(ws, ws->f[14], ws->f[14], ws->f[0], m);
	pl_fe_sub(ws, ws->f[14], ws->f[14], ws->f[1], m);
	pl_fe_mul(ws, ws->add.z, ws->f[14], ws->f[6], m);
	ws->add.inf = 0;
	pl_pt_dbl(ws, &ws->dbl, &src);
	pl_pt_inf(&ws->inf);
	ws->q = *q;
	pl_pt_cmov(&ws->add, &ws->inf, inv_case);
	pl_pt_cmov(&ws->add, &ws->dbl, dbl_case);
	pl_pt_cmov(&ws->add, &ws->q, pzero);
	pl_pt_cmov(&ws->add, &src, qzero);
	*r = ws->add;
	mp_crypto_wipe(&src, sizeof(src));
}

static int pl_to_affine(struct _pallas_ws *ws, uint32_t *x, uint32_t *y, const pl_pt *p) {
	uint32_t zi[PL_N];
	uint32_t zuse[PL_N];
	uint32_t one[PL_N];
	uint32_t bad;
	const uint32_t *m = _pallas_p;

	bad = (p->inf & 1u) | pl_is_zero(p->z);
	mp_crypto_bn_zero(one, PL_N);
	one[0] = 1;
	mp_crypto_bn_copy(zuse, p->z, PL_N);
	pl_cmov(zuse, one, bad);
	mp_crypto_bn_zero(zi, PL_N);
	if(mp_crypto_bn_modinv(zi, zuse, m, PL_N) != TRUE)
		bad = 1;
	pl_fe_sqr(ws, ws->f[0], zi, m);
	pl_fe_mul(ws, x, p->x, ws->f[0], m);
	pl_fe_mul(ws, ws->f[1], ws->f[0], zi, m);
	pl_fe_mul(ws, y, p->y, ws->f[1], m);
	mp_crypto_wipe(zi, sizeof(zi));
	mp_crypto_wipe(zuse, sizeof(zuse));
	mp_crypto_wipe(one, sizeof(one));
	return((int)mp_ct_public(bad ^ 1u));
}

static uint32_t pl_on_curve(struct _pallas_ws *ws, const uint32_t *x, const uint32_t *y) {
	const uint32_t *m = _pallas_p;

	pl_fe_sqr(ws, ws->f[0], y, m);
	pl_fe_sqr(ws, ws->f[1], x, m);
	pl_fe_mul(ws, ws->f[1], ws->f[1], x, m);
	pl_fe_add(ws, ws->f[1], ws->f[1], _pallas_b, m);
	return(pl_eq(ws->f[0], ws->f[1]));
}

static int pl_overlap(const void *a, size_t na, const void *b, size_t nb) {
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

static int pl_out_overlap(const uint8_t *outx, const uint8_t *outy, const mp_bool_t *outinf, const void *a, size_t na) {
	if(pl_overlap(outx, MP_CRYPTO_PALLAS_BYTES, a, na))
		return(1);
	if(pl_overlap(outy, MP_CRYPTO_PALLAS_BYTES, a, na))
		return(1);
	if(pl_overlap(outinf, sizeof(*outinf), a, na))
		return(1);
	return(0);
}

static void pl_wipe(struct _pallas_ws *ws) {
	mp_crypto_wipe(ws, sizeof(*ws));
	mp_crypto_bn_clean();
}

static int pl_load_affine(struct _pallas_ws *ws, uint32_t *x, uint32_t *y, const uint8_t *xb, const uint8_t *yb) {
	uint32_t bad;

	if(!xb || !yb)
		return(0);
	mp_crypto_bn_from_le(x, PL_N, xb, MP_CRYPTO_PALLAS_BYTES);
	mp_crypto_bn_from_le(y, PL_N, yb, MP_CRYPTO_PALLAS_BYTES);
	bad = (pl_below(x, _pallas_p) ^ 1u) | (pl_below(y, _pallas_p) ^ 1u);
	bad |= pl_on_curve(ws, x, y) ^ 1u;
	return(mp_ct_public(bad) ? 0 : 1);
}

static int pl_load_pt(struct _pallas_ws *ws, pl_pt *p, const uint8_t *x, const uint8_t *y, mp_bool_t inf) {
	uint32_t xl[PL_N];
	uint32_t yl[PL_N];
	int ok;

	if(inf == YES) {
		pl_pt_inf(p);
		return(1);
	}
	ok = pl_load_affine(ws, xl, yl, x, y);
	if(ok)
		pl_pt_set(p, xl, yl);
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
	return(ok);
}

static int pl_export(struct _pallas_ws *ws, uint8_t *outx, uint8_t *outy, mp_bool_t *outinf, const pl_pt *p) {
	uint32_t x[PL_N];
	uint32_t y[PL_N];
	uint8_t tx[MP_CRYPTO_PALLAS_BYTES];
	uint8_t ty[MP_CRYPTO_PALLAS_BYTES];
	uint32_t inf = p->inf & 1u;
	uint32_t mask = mp_ct_mask(inf);
	unsigned int i;
	int ok;

	/* Always invert: identity substitutes Z = 1 and then publishes zeros. */
	ok = pl_to_affine(ws, x, y, p);
	mp_crypto_bn_to_le(tx, MP_CRYPTO_PALLAS_BYTES, x, PL_N);
	mp_crypto_bn_to_le(ty, MP_CRYPTO_PALLAS_BYTES, y, PL_N);
	for(i = 0; i < MP_CRYPTO_PALLAS_BYTES; i++) {
		tx[i] = (uint8_t)mp_ct_select(mask, 0, tx[i]);
		ty[i] = (uint8_t)mp_ct_select(mask, 0, ty[i]);
	}
	ok |= (int)inf;
	if(mp_ct_public((uint32_t)ok)) {
		memcpy(outx, tx, MP_CRYPTO_PALLAS_BYTES);
		memcpy(outy, ty, MP_CRYPTO_PALLAS_BYTES);
		*outinf = (mp_bool_t)inf;
	}
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(tx, sizeof(tx));
	mp_crypto_wipe(ty, sizeof(ty));
	return(ok);
}

static int pl_scalar_load(uint32_t *sc, const uint8_t k[MP_CRYPTO_PALLAS_BYTES]) {
	if(!k)
		return(0);
	mp_crypto_bn_from_le(sc, PL_N, k, MP_CRYPTO_PALLAS_BYTES);
	return(mp_ct_public(pl_below(sc, _pallas_n) ^ 1u) ? 0 : 1);
}

static void pl_ladder(struct _pallas_ws *ws, pl_pt *r, const uint8_t *be, int nbits, const pl_pt *base) {
	int i;

	pl_pt_inf(&ws->R);
	for(i = 0; i < nbits; i++) {
		uint32_t bit = (be[i >> 3] >> (7 - (i & 7))) & 1u;

		pl_pt_dbl(ws, &ws->R, &ws->R);
		pl_pt_add(ws, &ws->T, &ws->R, base);
		pl_pt_cmov(&ws->R, &ws->T, bit);
	}
	*r = ws->R;
}

/* Tonelli-Shanks. p - 1 = 2^32 * t, quadratic non-residue 5. 1 on a square. */
static int pl_fe_sqrt(struct _pallas_ws *ws, uint32_t *r, const uint32_t *a) {
	uint32_t c[PL_N], t[PL_N], r0[PL_N], b[PL_N], t2[PL_N], chk[PL_N];
	uint32_t z[PL_N];
	uint32_t one[PL_N];
	int m, i, j;
	int ok = 0;
	const uint32_t *mod = _pallas_p;

	mp_crypto_bn_zero(one, PL_N);
	one[0] = 1;
	mp_crypto_bn_zero(z, PL_N);
	z[0] = 5;
	if(pl_is_zero(a)) {
		mp_crypto_bn_zero(r, PL_N);
		ok = 1;
		goto out;
	}
	if(pl_fe_pow(chk, a, _pallas_pm1_2, mod) != TRUE)
		goto out;
	if(!pl_eq(chk, one))
		goto out;
	if(pl_fe_pow(c, z, _pallas_t, mod) != TRUE)
		goto out;
	if(pl_fe_pow(t, a, _pallas_t, mod) != TRUE)
		goto out;
	if(pl_fe_pow(r0, a, _pallas_tp1_2, mod) != TRUE)
		goto out;
	m = PL_S;
	while(!pl_eq(t, one)) {
		mp_crypto_bn_copy(t2, t, PL_N);
		i = 0;
		for(j = 1; j < m; j++) {
			pl_fe_sqr(ws, t2, t2, mod);
			if(pl_eq(t2, one)) {
				i = j;
				break;
			}
		}
		if(i == 0)
			goto out;
		mp_crypto_bn_copy(b, c, PL_N);
		for(j = 0; j < m - i - 1; j++)
			pl_fe_sqr(ws, b, b, mod);
		pl_fe_sqr(ws, c, b, mod);
		pl_fe_mul(ws, t, t, c, mod);
		pl_fe_mul(ws, r0, r0, b, mod);
		m = i;
	}
	pl_fe_sqr(ws, chk, r0, mod);
	if(!pl_eq(chk, a))
		goto out;
	mp_crypto_bn_copy(r, r0, PL_N);
	ok = 1;
out:
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(r0, sizeof(r0));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(t2, sizeof(t2));
	mp_crypto_wipe(chk, sizeof(chk));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(one, sizeof(one));
	return(ok);
}

static mp_bool_t pl_decode(struct _pallas_ws *ws, const uint8_t in[MP_CRYPTO_PALLAS_BYTES], uint8_t *x, uint8_t *y, mp_bool_t *inf) {
	uint8_t tmp[MP_CRYPTO_PALLAS_BYTES];
	uint32_t xl[PL_N], yl[PL_N], rhs[PL_N], neg[PL_N];
	uint32_t sign, odd, ident, acc;
	unsigned int i;
	mp_bool_t ret = NO;

	if(!in || !x || !y || !inf)
		return(NO);
	if(pl_overlap(x, MP_CRYPTO_PALLAS_BYTES, in, MP_CRYPTO_PALLAS_BYTES) || pl_overlap(y, MP_CRYPTO_PALLAS_BYTES, in, MP_CRYPTO_PALLAS_BYTES))
		return(NO);
	if(pl_overlap(inf, sizeof(*inf), in, MP_CRYPTO_PALLAS_BYTES))
		return(NO);
	acc = 0;
	for(i = 0; i < MP_CRYPTO_PALLAS_BYTES; i++)
		acc |= in[i];
	if(mp_ct_public(mp_ct_is_zero(acc))) {
		memset(x, 0, MP_CRYPTO_PALLAS_BYTES);
		memset(y, 0, MP_CRYPTO_PALLAS_BYTES);
		*inf = YES;
		return(YES);
	}
	memcpy(tmp, in, MP_CRYPTO_PALLAS_BYTES);
	sign = (tmp[31] >> 7) & 1u;
	tmp[31] &= 0x7f;
	mp_crypto_bn_from_le(xl, PL_N, tmp, MP_CRYPTO_PALLAS_BYTES);
	if(!mp_ct_public(pl_below(xl, _pallas_p)))
		goto out;
	pl_fe_sqr(ws, rhs, xl, _pallas_p);
	pl_fe_mul(ws, rhs, rhs, xl, _pallas_p);
	pl_fe_add(ws, rhs, rhs, _pallas_b, _pallas_p);
	ident = pl_is_zero(xl) & mp_ct_is_zero(sign);
	if(mp_ct_public(ident)) {
		memset(x, 0, MP_CRYPTO_PALLAS_BYTES);
		memset(y, 0, MP_CRYPTO_PALLAS_BYTES);
		*inf = YES;
		ret = YES;
		goto out;
	}
	if(!pl_fe_sqrt(ws, yl, rhs))
		goto out;
	odd = yl[0] & 1u;
	pl_fe_sub(ws, neg, _pallas_p, yl, _pallas_p);
	pl_cmov(yl, neg, odd ^ sign);
	mp_crypto_bn_to_le(x, MP_CRYPTO_PALLAS_BYTES, xl, PL_N);
	mp_crypto_bn_to_le(y, MP_CRYPTO_PALLAS_BYTES, yl, PL_N);
	*inf = NO;
	ret = YES;
out:
	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
	mp_crypto_wipe(rhs, sizeof(rhs));
	mp_crypto_wipe(neg, sizeof(neg));
	return(ret);
}

static mp_bool_t pl_encode(struct _pallas_ws *ws, uint8_t out[MP_CRYPTO_PALLAS_BYTES], const uint8_t *x, const uint8_t *y, mp_bool_t inf) {
	uint32_t xl[PL_N], yl[PL_N];

	if(!out)
		return(NO);
	if(inf == YES) {
		memset(out, 0, MP_CRYPTO_PALLAS_BYTES);
		return(YES);
	}
	if(!pl_load_affine(ws, xl, yl, x, y))
		return(NO);
	mp_crypto_bn_to_le(out, MP_CRYPTO_PALLAS_BYTES, xl, PL_N);
	out[31] |= (uint8_t)((yl[0] & 1u) << 7);
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
	return(YES);
}

static mp_bool_t pl_mul(struct _pallas_ws *ws, const uint8_t k[MP_CRYPTO_PALLAS_BYTES], const uint8_t *x, const uint8_t *y, mp_bool_t inf, uint8_t *outx, uint8_t *outy, mp_bool_t *outinf) {
	uint32_t sc[PL_N];
	uint8_t be[MP_CRYPTO_PALLAS_BYTES];
	int ok = 0;

	if(!k || !outx || !outy || !outinf)
		return(NO);
	if(pl_out_overlap(outx, outy, outinf, k, MP_CRYPTO_PALLAS_BYTES))
		return(NO);
	if(inf != YES && (pl_out_overlap(outx, outy, outinf, x, MP_CRYPTO_PALLAS_BYTES) || pl_out_overlap(outx, outy, outinf, y, MP_CRYPTO_PALLAS_BYTES)))
		return(NO);
	if(!pl_scalar_load(sc, k))
		return(NO);
	if(!pl_load_pt(ws, &ws->base, x, y, inf)) {
		mp_crypto_wipe(sc, sizeof(sc));
		return(NO);
	}
	mp_crypto_bn_to_be(be, MP_CRYPTO_PALLAS_BYTES, sc, PL_N);
	pl_ladder(ws, &ws->R, be, MP_CRYPTO_PALLAS_BYTES << 3, &ws->base);
	ok = pl_export(ws, outx, outy, outinf, &ws->R);
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_wipe(be, sizeof(be));
	return(ok ? YES : NO);
}

#ifdef MP_CRYPTO_SCA
/* k + m*n fits in 288 bits because k < n and m < 2^32. */
static void pl_blind_scalar(uint8_t *be, const uint32_t *k, uint32_t m) {
	uint32_t wide[PL_N + 2];
	uint64_t c = 0;
	int i;

	m |= (uint32_t)mp_ct_is_zero(m);
	mp_crypto_bn_zero(wide, PL_N + 2);
	for(i = 0; i < PL_N; i++) {
		uint64_t p = mp_ct_mul(m, _pallas_n[i]);

		c += p + k[i];
		wide[i] = (uint32_t)c;
		c >>= 32;
	}
	wide[PL_N] = (uint32_t)c;
	mp_crypto_bn_to_be(be, MP_CRYPTO_PALLAS_BYTES + 4, wide, PL_N + 1);
	mp_crypto_wipe(wide, sizeof(wide));
}

static void pl_scale(struct _pallas_ws *ws, pl_pt *p, const uint32_t *lam) {
	uint32_t l2[PL_N];
	const uint32_t *m = _pallas_p;

	pl_fe_sqr(ws, l2, lam, m);
	pl_fe_mul(ws, p->x, p->x, l2, m);
	pl_fe_mul(ws, p->y, p->y, l2, m);
	pl_fe_mul(ws, p->y, p->y, lam, m);
	mp_crypto_bn_copy(p->z, lam, PL_N);
	p->inf = 0;
	mp_crypto_wipe(l2, sizeof(l2));
}

static void pl_lambda(uint32_t *lam, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[MP_CRYPTO_PALLAS_BYTES];
	uint32_t one[PL_N];
	uint32_t tmp[PL_N];

	mp_crypto_mask_fill(rng, raw, MP_CRYPTO_PALLAS_BYTES);
	mp_crypto_bn_from_le(tmp, PL_N, raw, MP_CRYPTO_PALLAS_BYTES);
	/* p is 255 bits, so a 256-bit draw needs a full reduction. */
	mp_crypto_bn_mod(lam, tmp, PL_N, _pallas_p, PL_N);
	mp_crypto_bn_zero(one, PL_N);
	one[0] = 1;
	pl_cmov(lam, one, pl_is_zero(lam));
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static mp_bool_t pl_mul_secret(struct _pallas_ws *ws, const uint8_t k[MP_CRYPTO_PALLAS_BYTES], const uint8_t *x, const uint8_t *y, mp_bool_t inf, uint8_t *outx, uint8_t *outy, mp_bool_t *outinf) {
	mp_crypto_mask_rng_t rng;
	uint32_t sc[PL_N];
	uint32_t lam[PL_N];
	uint8_t be[MP_CRYPTO_PALLAS_BYTES + 4];
	int ok = 0;
	int started = 0;
	int i;

	if(!k || !outx || !outy || !outinf)
		return(NO);
	if(pl_out_overlap(outx, outy, outinf, k, MP_CRYPTO_PALLAS_BYTES))
		return(NO);
	if(inf != YES && (pl_out_overlap(outx, outy, outinf, x, MP_CRYPTO_PALLAS_BYTES) || pl_out_overlap(outx, outy, outinf, y, MP_CRYPTO_PALLAS_BYTES)))
		return(NO);
	if(!pl_scalar_load(sc, k))
		return(NO);
	if(!pl_load_pt(ws, &ws->base, x, y, inf)) {
		mp_crypto_wipe(sc, sizeof(sc));
		return(NO);
	}
	if(mp_crypto_mask_start(&rng) != TRUE) {
		mp_crypto_wipe(sc, sizeof(sc));
		return(NO);
	}
	started = 1;
	if(ws->base.inf) {
		memset(outx, 0, MP_CRYPTO_PALLAS_BYTES);
		memset(outy, 0, MP_CRYPTO_PALLAS_BYTES);
		*outinf = YES;
		mp_crypto_wipe(sc, sizeof(sc));
		mp_crypto_mask_stop(&rng);
		return(YES);
	}
	pl_lambda(lam, &rng);
	pl_scale(ws, &ws->base, lam);
	pl_blind_scalar(be, sc, mp_crypto_mask_word(&rng));
	pl_pt_inf(&ws->R);
	for(i = 0; i < (MP_CRYPTO_PALLAS_BYTES << 3) + 32; i++) {
		uint32_t bit = (be[i >> 3] >> (7 - (i & 7))) & 1u;

		pl_pt_dbl(ws, &ws->R, &ws->R);
		pl_pt_add_jj(ws, &ws->T, &ws->R, &ws->base);
		pl_pt_cmov(&ws->R, &ws->T, bit);
		MP_CRYPTO_MASK_PROBE(ws->R.x[0]);
	}
	ok = pl_export(ws, outx, outy, outinf, &ws->R);
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_wipe(lam, sizeof(lam));
	mp_crypto_wipe(be, sizeof(be));
	if(started)
		mp_crypto_mask_stop(&rng);
	return(ok ? YES : NO);
}
#endif

void mp_crypto_pallas_base(uint8_t *x, uint8_t *y) {
	mp_crypto_lock_t bn;

	if(!x || !y)
		return;
	bn = mp_crypto_bn_enter();
	mp_crypto_bn_to_le(x, MP_CRYPTO_PALLAS_BYTES, _pallas_gx, PL_N);
	mp_crypto_bn_to_le(y, MP_CRYPTO_PALLAS_BYTES, _pallas_gy, PL_N);
	mp_crypto_bn_leave(bn);
}

mp_bool_t mp_crypto_pallas_decode(const uint8_t in[MP_CRYPTO_PALLAS_BYTES], uint8_t *x, uint8_t *y, mp_bool_t *inf) {
	struct _pallas_ws ws;
	mp_crypto_lock_t bn;
	mp_bool_t ret;

	bn = mp_crypto_bn_enter();
	ret = pl_decode(&ws, in, x, y, inf);
	pl_wipe(&ws);
	mp_crypto_bn_leave(bn);
	return(ret);
}

mp_bool_t mp_crypto_pallas_encode(uint8_t out[MP_CRYPTO_PALLAS_BYTES], const uint8_t *x, const uint8_t *y, mp_bool_t inf) {
	struct _pallas_ws ws;
	mp_crypto_lock_t bn;
	mp_bool_t ret;

	bn = mp_crypto_bn_enter();
	ret = pl_encode(&ws, out, x, y, inf);
	pl_wipe(&ws);
	mp_crypto_bn_leave(bn);
	return(ret);
}

mp_bool_t mp_crypto_pallas_on_curve(const uint8_t *x, const uint8_t *y) {
	struct _pallas_ws ws;
	mp_crypto_lock_t bn;
	uint32_t xl[PL_N], yl[PL_N];
	mp_bool_t ret;

	bn = mp_crypto_bn_enter();
	ret = pl_load_affine(&ws, xl, yl, x, y) ? YES : NO;
	mp_crypto_wipe(xl, sizeof(xl));
	mp_crypto_wipe(yl, sizeof(yl));
	pl_wipe(&ws);
	mp_crypto_bn_leave(bn);
	return(ret);
}

mp_bool_t mp_crypto_pallas_in_subgroup(const uint8_t *x, const uint8_t *y, mp_bool_t inf) {
	if(inf == YES)
		return(YES);
	return(mp_crypto_pallas_on_curve(x, y));
}

mp_bool_t mp_crypto_pallas_scalar_ok(const uint8_t k[MP_CRYPTO_PALLAS_BYTES]) {
	mp_crypto_lock_t bn;
	uint32_t sc[PL_N];
	mp_bool_t ret;

	if(!k)
		return(NO);
	bn = mp_crypto_bn_enter();
	ret = pl_scalar_load(sc, k) ? YES : NO;
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_bn_leave(bn);
	return(ret);
}

mp_bool_t mp_crypto_pallas_add(uint8_t *rx, uint8_t *ry, mp_bool_t *rinf, const uint8_t *px, const uint8_t *py, mp_bool_t pinf, const uint8_t *qx, const uint8_t *qy, mp_bool_t qinf) {
	struct _pallas_ws ws;
	mp_crypto_lock_t bn;
	mp_bool_t ret = NO;

	if(!rx || !ry || !rinf)
		return(NO);
	if(pinf != YES && (pl_out_overlap(rx, ry, rinf, px, MP_CRYPTO_PALLAS_BYTES) || pl_out_overlap(rx, ry, rinf, py, MP_CRYPTO_PALLAS_BYTES)))
		return(NO);
	if(qinf != YES && (pl_out_overlap(rx, ry, rinf, qx, MP_CRYPTO_PALLAS_BYTES) || pl_out_overlap(rx, ry, rinf, qy, MP_CRYPTO_PALLAS_BYTES)))
		return(NO);
	bn = mp_crypto_bn_enter();
	if(pl_load_pt(&ws, &ws.base, px, py, pinf) && pl_load_pt(&ws, &ws.q, qx, qy, qinf)) {
		pl_pt_add_jj(&ws, &ws.R, &ws.base, &ws.q);
		if(pl_export(&ws, rx, ry, rinf, &ws.R))
			ret = YES;
	}
	pl_wipe(&ws);
	mp_crypto_bn_leave(bn);
	return(ret);
}

mp_bool_t mp_crypto_pallas_mul(const uint8_t k[MP_CRYPTO_PALLAS_BYTES], const uint8_t *x, const uint8_t *y, mp_bool_t inf, uint8_t *outx, uint8_t *outy, mp_bool_t *outinf) {
	struct _pallas_ws ws;
	mp_crypto_lock_t bn;
	mp_bool_t ret;

	bn = mp_crypto_bn_enter();
	ret = pl_mul(&ws, k, x, y, inf, outx, outy, outinf);
	pl_wipe(&ws);
	mp_crypto_bn_leave(bn);
	return(ret);
}

mp_bool_t mp_crypto_pallas_mul_secret(const uint8_t k[MP_CRYPTO_PALLAS_BYTES], const uint8_t *x, const uint8_t *y, mp_bool_t inf, uint8_t *outx, uint8_t *outy, mp_bool_t *outinf) {
	struct _pallas_ws ws;
	mp_crypto_lock_t bn;
	mp_bool_t ret;

	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_SCA
	ret = pl_mul_secret(&ws, k, x, y, inf, outx, outy, outinf);
#else
	ret = pl_mul(&ws, k, x, y, inf, outx, outy, outinf);
#endif
	pl_wipe(&ws);
	mp_crypto_bn_leave(bn);
	return(ret);
}

mp_bool_t mp_crypto_pallas_base_mul(const uint8_t k[MP_CRYPTO_PALLAS_BYTES], uint8_t *outx, uint8_t *outy, mp_bool_t *outinf) {
	uint8_t gx[MP_CRYPTO_PALLAS_BYTES];
	uint8_t gy[MP_CRYPTO_PALLAS_BYTES];
	mp_bool_t ret;

	mp_crypto_pallas_base(gx, gy);
	ret = mp_crypto_pallas_mul(k, gx, gy, NO, outx, outy, outinf);
	mp_crypto_wipe(gx, sizeof(gx));
	mp_crypto_wipe(gy, sizeof(gy));
	return(ret);
}

mp_bool_t mp_crypto_pallas_base_mul_secret(const uint8_t k[MP_CRYPTO_PALLAS_BYTES], uint8_t *outx, uint8_t *outy, mp_bool_t *outinf) {
	uint8_t gx[MP_CRYPTO_PALLAS_BYTES];
	uint8_t gy[MP_CRYPTO_PALLAS_BYTES];
	mp_bool_t ret;

	mp_crypto_pallas_base(gx, gy);
	ret = mp_crypto_pallas_mul_secret(k, gx, gy, NO, outx, outy, outinf);
	mp_crypto_wipe(gx, sizeof(gx));
	mp_crypto_wipe(gy, sizeof(gy));
	return(ret);
}

/** @} */

#endif
