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

#ifdef SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED448

#include <crypto/mask.h>
#include <crypto/edwards448.h>

/*
Ed448, RFC 8032 section 5.2. The curve is x^2 + y^2 = 1 + d x^2 y^2 with
a = 1 and d = -39081. The field is 2^448 - 2^224 - 1, fourteen little-endian
words. A product is folded with 2^448 = 2^224 + 1, then one subtract of p.
Points are projective (X : Y : Z). Addition and doubling are the RFC 8032
formulas (complete for this curve). A scalar multiplication always runs
456 steps. Limb products go through mp_ct_mul.
Scalars mod L use the bignum. A value that can reach 2L or more is reduced
with mp_crypto_bn_mod, not a single subtraction.
*/

typedef mp_crypto_ed448_fe fe;
typedef mp_crypto_ed448_ge ge;

#ifndef MP_CRYPTO_ED448_SLOTS
	#define MP_CRYPTO_ED448_SLOTS 1
#endif

#define _SC 15
#define _HALF 17
#define _WIDE 32

static mp_crypto_ed448_ws _ed448_ws[MP_CRYPTO_ED448_SLOTS];
MP_CRYPTO_POOL(_ed448_pool, MP_CRYPTO_ED448_SLOTS);

/** p = 2^448 - 2^224 - 1. Limb 7 lost the low bit of 2^224. */
static const uint32_t _p[14] = {
	0xffffffffU, 0xffffffffU, 0xffffffffU, 0xffffffffU,
	0xffffffffU, 0xffffffffU, 0xffffffffU, 0xfffffffeU,
	0xffffffffU, 0xffffffffU, 0xffffffffU, 0xffffffffU,
	0xffffffffU, 0xffffffffU
};

static const uint8_t _pbytes[56] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
};

static const uint8_t _dbytes[56] = {
	0x56, 0x67, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
};

/** p - 2 and (p + 1) / 4, little-endian. p ≡ 3 (mod 4). */
static const uint8_t _exp_inv[56] = {
	0xfd, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
};

static const uint8_t _exp_sqrt[56] = {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xc0, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f,
};

static const uint8_t _L[57] = {
	0xf3, 0x44, 0x58, 0xab, 0x92, 0xc2, 0x78, 0x23, 0x55, 0x8f, 0xc5, 0x8d, 0x72, 0xc2, 0x6c, 0x21,
	0x90, 0x36, 0xd6, 0xae, 0x49, 0xdb, 0x4e, 0xc4, 0xe9, 0x23, 0xca, 0x7c, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f, 0x00,
};

/** RFC 7748 / RFC 8032 edwards448 base point, little-endian field elements. */
static const uint8_t _bx[56] = {
	0x5e, 0xc0, 0x0c, 0xc7, 0x2b, 0xa8, 0x26, 0x26, 0x8e, 0x93, 0x00, 0x8b, 0xe1, 0x80, 0x3b, 0x43,
	0x11, 0x65, 0xb6, 0x2a, 0xf7, 0x1a, 0xae, 0x12, 0x64, 0xa4, 0xd3, 0xa3, 0x24, 0xe3, 0x6d, 0xea,
	0x67, 0x17, 0x0f, 0x47, 0x70, 0x65, 0x14, 0x9e, 0xda, 0x36, 0xbf, 0x22, 0xa6, 0x15, 0x1d, 0x22,
	0xed, 0x0d, 0xed, 0x6b, 0xc6, 0x70, 0x19, 0x4f,
};

static const uint8_t _by[56] = {
	0x14, 0xfa, 0x30, 0xf2, 0x5b, 0x79, 0x08, 0x98, 0xad, 0xc8, 0xd7, 0x4e, 0x2c, 0x13, 0xbd, 0xfd,
	0xc4, 0x39, 0x7c, 0xe6, 0x1c, 0xff, 0xd3, 0x3a, 0xd7, 0xc2, 0xa0, 0x05, 0x1e, 0x9c, 0x78, 0x87,
	0x40, 0x98, 0xa3, 0x6c, 0x73, 0x73, 0xea, 0x4b, 0x62, 0xc7, 0xc9, 0x56, 0x37, 0x20, 0x76, 0x88,
	0x24, 0xbc, 0xb6, 0x6e, 0x71, 0x46, 0x3f, 0x69,
};

static void fe_copy(fe *o, const fe *a) {
	int i;

	for(i = 0; i < 14; i++)
		o->v[i] = a->v[i];
}

static void fe_0(fe *o) {
	int i;

	for(i = 0; i < 14; i++)
		o->v[i] = 0;
}

static void fe_1(fe *o) {
	fe_0(o);
	o->v[0] = 1;
}

static void fe_cmov(fe *dst, const fe *src, int bit) {
	mp_ct_cmov(dst, src, sizeof(fe), (uint32_t)bit);
}

/**
 * o = value mod p. One conditional subtract. The compare is a carry:
 * value >= p iff value + 2^224 + 1 overflows 448 bits.
 */
static void fe_canon(fe *o) {
	uint32_t t[14];
	uint32_t br = 0;
	uint32_t bit, mask;
	uint64_t c;
	int i;

	c = (uint64_t)o->v[0] + 1u;
	c >>= 32;
	for(i = 1; i < 7; i++)
		c = (c + o->v[i]) >> 32;
	c = (c + o->v[7] + 1u) >> 32;
	for(i = 8; i < 14; i++)
		c = (c + o->v[i]) >> 32;
	bit = (uint32_t)c;
	for(i = 0; i < 14; i++) {
		uint64_t s = (uint64_t)o->v[i] - _p[i] - br;

		t[i] = (uint32_t)s;
		br = (uint32_t)((s >> 32) & 1u);
	}
	mask = mp_ct_mask(bit);
	for(i = 0; i < 14; i++)
		o->v[i] ^= mask & (o->v[i] ^ t[i]);
}

/** lo + hi * 2^448, four folds, then canon. Enough for two 448-bit factors. */
static void fe_reduce(fe *o, const uint32_t lo[14], const uint32_t hi[14]) {
	uint32_t cur[14], high[14];
	int round, i;

	for(i = 0; i < 14; i++) {
		cur[i] = lo[i];
		high[i] = hi[i];
	}
	for(round = 0; round < 4; round++) {
		uint64_t acc[28];
		uint64_t c = 0;

		for(i = 0; i < 28; i++)
			acc[i] = 0;
		for(i = 0; i < 14; i++) {
			acc[i] += (uint64_t)cur[i] + high[i];
			acc[i + 7] += high[i];
		}
		for(i = 0; i < 28; i++) {
			c += acc[i];
			if(i < 14)
				cur[i] = (uint32_t)c;
			else
				high[i - 14] = (uint32_t)c;
			c >>= 32;
		}
	}
	for(i = 0; i < 14; i++)
		o->v[i] = cur[i];
	fe_canon(o);
	mp_crypto_wipe(cur, sizeof(cur));
	mp_crypto_wipe(high, sizeof(high));
}

static void fe_add(fe *o, const fe *a, const fe *b) {
	uint32_t lo[14], hi[14];
	uint64_t c = 0;
	int i;

	for(i = 0; i < 14; i++) {
		c += (uint64_t)a->v[i] + b->v[i];
		lo[i] = (uint32_t)c;
		c >>= 32;
	}
	for(i = 0; i < 14; i++)
		hi[i] = 0;
	hi[0] = (uint32_t)c;
	fe_reduce(o, lo, hi);
}

/** Both inputs are in 0..p-1. A borrow subtracts 2^224 + 1. */
static void fe_sub(fe *o, const fe *a, const fe *b) {
	uint32_t br = 0, br2 = 0;
	int i;

	for(i = 0; i < 14; i++) {
		uint64_t s = (uint64_t)a->v[i] - b->v[i] - br;

		o->v[i] = (uint32_t)s;
		br = (uint32_t)((s >> 32) & 1u);
	}
	for(i = 0; i < 14; i++) {
		uint32_t dec = 0;
		uint64_t s;

		if(i == 0 || i == 7)
			dec = br;
		s = (uint64_t)o->v[i] - dec - br2;
		o->v[i] = (uint32_t)s;
		br2 = (uint32_t)((s >> 32) & 1u);
	}
	(void)br2;
	fe_canon(o);
}

static void fe_mul(fe *o, const fe *a, const fe *b) {
	uint32_t t[28];
	uint64_t c;
	int i, j;

	for(i = 0; i < 28; i++)
		t[i] = 0;
	for(i = 0; i < 14; i++) {
		c = 0;
		for(j = 0; j < 14; j++) {
			c += (uint64_t)t[i + j] + mp_ct_mul(a->v[i], b->v[j]);
			t[i + j] = (uint32_t)c;
			c >>= 32;
		}
		t[i + 14] = (uint32_t)c;
	}
	fe_reduce(o, t, t + 14);
	mp_crypto_wipe(t, sizeof(t));
}

static void fe_sqr(fe *o, const fe *a) {
	fe t;

	fe_copy(&t, a);
	fe_mul(o, &t, &t);
	mp_crypto_wipe(&t, sizeof(t));
}

static void fe_from_bytes(fe *o, const uint8_t s[56]) {
	int i;

	fe_0(o);
	for(i = 0; i < 14; i++)
		o->v[i] = (uint32_t)s[4 * i] | ((uint32_t)s[4 * i + 1] << 8) | ((uint32_t)s[4 * i + 2] << 16) | ((uint32_t)s[4 * i + 3] << 24);
	fe_canon(o);
}

static void fe_to_bytes(uint8_t out[56], const fe *a) {
	int i;

	for(i = 0; i < 14; i++) {
		out[4 * i] = (uint8_t)a->v[i];
		out[4 * i + 1] = (uint8_t)(a->v[i] >> 8);
		out[4 * i + 2] = (uint8_t)(a->v[i] >> 16);
		out[4 * i + 3] = (uint8_t)(a->v[i] >> 24);
	}
}

static void fe_pow(mp_crypto_ed448_ws *ws, fe *out, const fe *base, const uint8_t exp[56]) {
	int i;

	fe_1(&ws->powr);
	fe_copy(&ws->powb, base);
	for(i = 447; i >= 0; i--) {
		fe_sqr(&ws->powr, &ws->powr);
		fe_mul(&ws->powt, &ws->powr, &ws->powb);
		fe_cmov(&ws->powr, &ws->powt, (exp[i >> 3] >> (i & 7)) & 1);
	}
	fe_copy(out, &ws->powr);
}

static void fe_inv(mp_crypto_ed448_ws *ws, fe *o, const fe *a) {
	fe_pow(ws, o, a, _exp_inv);
}

static int fe_is0(const fe *a) {
	uint32_t acc = 0;
	int i;

	for(i = 0; i < 14; i++)
		acc |= a->v[i];
	return((int)mp_ct_is_zero(acc));
}

static int fe_eq(const fe *a, const fe *b) {
	uint8_t xa[56], xb[56];
	int eq;

	fe_to_bytes(xa, a);
	fe_to_bytes(xb, b);
	eq = (int)(mp_ct_memneq(xa, xb, 56) ^ 1u);
	mp_crypto_wipe(xa, sizeof(xa));
	mp_crypto_wipe(xb, sizeof(xb));
	return(eq);
}

/** 1 when a >= b, big-endian, 56 bytes. Every byte is read. */
static uint32_t bytes_ge(const uint8_t *a, const uint8_t *b) {
	uint32_t gt = 0;
	uint32_t lt = 0;
	int i;

	for(i = 55; i >= 0; i--) {
		uint32_t open = ~mp_ct_mask(gt | lt);

		gt |= mp_ct_lt((uint32_t)b[i], (uint32_t)a[i]) & open;
		lt |= mp_ct_lt((uint32_t)a[i], (uint32_t)b[i]) & open;
	}
	return(gt | (lt ^ 1u));
}

/* RFC 8032 Edwards448 addition. r may alias p or q. */
void mp_crypto_ed448_add(mp_crypto_ed448_ws *ws, ge *r, const ge *p, const ge *q) {
	fe *t = ws->t;

	fe_mul(&t[0], &p->x, &q->x);
	fe_mul(&t[1], &p->y, &q->y);
	fe_mul(&t[2], &p->z, &q->z);
	fe_sqr(&t[3], &t[2]);
	fe_mul(&t[4], &t[0], &t[1]);
	fe_mul(&t[4], &ws->d, &t[4]);
	fe_sub(&t[5], &t[3], &t[4]);
	fe_add(&t[6], &t[3], &t[4]);
	fe_add(&t[7], &p->x, &p->y);
	fe_add(&t[8], &q->x, &q->y);
	fe_mul(&t[7], &t[7], &t[8]);
	fe_sub(&t[7], &t[7], &t[0]);
	fe_sub(&t[7], &t[7], &t[1]);
	fe_mul(&t[8], &t[2], &t[5]);
	fe_mul(&r->x, &t[8], &t[7]);
	fe_mul(&t[8], &t[2], &t[6]);
	fe_sub(&t[9], &t[1], &t[0]);
	fe_mul(&r->y, &t[8], &t[9]);
	fe_mul(&r->z, &t[5], &t[6]);
}

/* RFC 8032 Edwards448 doubling. r may alias p. */
void mp_crypto_ed448_double(mp_crypto_ed448_ws *ws, ge *r, const ge *p) {
	fe *t = ws->t;

	fe_sqr(&t[0], &p->x);
	fe_sqr(&t[1], &p->y);
	fe_sqr(&t[2], &p->z);
	fe_add(&t[3], &t[0], &t[1]);
	fe_add(&t[4], &t[2], &t[2]);
	fe_sub(&t[4], &t[3], &t[4]);
	fe_add(&t[5], &p->x, &p->y);
	fe_sqr(&t[5], &t[5]);
	fe_sub(&t[5], &t[5], &t[0]);
	fe_sub(&t[5], &t[5], &t[1]);
	fe_sub(&t[6], &t[0], &t[1]);
	fe_mul(&r->x, &t[5], &t[4]);
	fe_mul(&r->y, &t[3], &t[6]);
	fe_mul(&r->z, &t[3], &t[4]);
}

static void ge_cmov(ge *d, const ge *s, int bit) {
	fe_cmov(&d->x, &s->x, bit);
	fe_cmov(&d->y, &s->y, bit);
	fe_cmov(&d->z, &s->z, bit);
}

static void ge_identity(ge *r) {
	fe_0(&r->x);
	fe_1(&r->y);
	fe_1(&r->z);
}

static void ge_ladder(mp_crypto_ed448_ws *ws, ge *r, const uint8_t *s, int bits, const ge *base) {
	int i;

	ge_identity(&ws->acc);
	memcpy(&ws->bb, base, sizeof(ge));
	for(i = bits - 1; i >= 0; i--) {
		mp_crypto_ed448_double(ws, &ws->acc, &ws->acc);
		mp_crypto_ed448_add(ws, &ws->sum, &ws->acc, &ws->bb);
		ge_cmov(&ws->acc, &ws->sum, (s[i >> 3] >> (i & 7)) & 1);
	}
	memcpy(r, &ws->acc, sizeof(ge));
}

void mp_crypto_ed448_scalarmult(mp_crypto_ed448_ws *ws, ge *r, const uint8_t s[57], const ge *base) {
	ge_ladder(ws, r, s, 456, base);
}

void mp_crypto_ed448_encode(mp_crypto_ed448_ws *ws, uint8_t out[57], const ge *p) {
	uint8_t xb[56];

	fe_inv(ws, &ws->t[0], &p->z);
	fe_mul(&ws->t[1], &p->x, &ws->t[0]);
	fe_mul(&ws->t[2], &p->y, &ws->t[0]);
	fe_to_bytes(out, &ws->t[2]);
	out[56] = 0;
	fe_to_bytes(xb, &ws->t[1]);
	out[56] |= (uint8_t)((xb[0] & 1u) << 7);
	mp_crypto_wipe(xb, sizeof(xb));
}

int mp_crypto_ed448_decode(mp_crypto_ed448_ws *ws, ge *r, const uint8_t in[57]) {
	uint8_t yb[57];
	uint8_t xb[56];
	int x0;

	memcpy(yb, in, 57);
	x0 = yb[56] >> 7;
	if(yb[56] & 0x7f)
		return(0);
	yb[56] = 0;
	if(bytes_ge(yb, _pbytes))
		return(0);
	fe_from_bytes(&r->y, yb);
	fe_1(&r->z);
	fe_sqr(&ws->t[0], &r->y);
	fe_mul(&ws->t[1], &ws->t[0], &ws->d);
	fe_1(&ws->t[2]);
	fe_sub(&ws->t[0], &ws->t[0], &ws->t[2]);
	fe_sub(&ws->t[1], &ws->t[1], &ws->t[2]);
	fe_inv(ws, &ws->t[1], &ws->t[1]);
	fe_mul(&ws->t[0], &ws->t[0], &ws->t[1]);
	fe_pow(ws, &r->x, &ws->t[0], _exp_sqrt);
	fe_sqr(&ws->t[1], &r->x);
	if(!fe_eq(&ws->t[1], &ws->t[0]))
		return(0);
	fe_to_bytes(xb, &r->x);
	if(fe_is0(&r->x) && x0)
		return(0);
	fe_0(&ws->t[3]);
	if((xb[0] & 1) != x0)
		fe_sub(&r->x, &ws->t[3], &r->x);
	mp_crypto_wipe(xb, sizeof(xb));
	mp_crypto_wipe(yb, sizeof(yb));
	return(1);
}

void mp_crypto_ed448_ready(mp_crypto_ed448_ws *ws) {
	if(ws->ready)
		return;
	fe_from_bytes(&ws->d, _dbytes);
	fe_from_bytes(&ws->base.x, _bx);
	fe_from_bytes(&ws->base.y, _by);
	fe_1(&ws->base.z);
	ws->ready = 1;
}

static void sc_load_L(uint32_t l[15]) {
	mp_crypto_bn_from_le(l, _SC, _L, 57);
}

void mp_crypto_ed448_reduce(uint8_t out[57], const uint8_t *in, unsigned int len) {
	uint32_t x[32], l[_SC], r[_SC];
	unsigned int words;
	mp_crypto_lock_t bk;

	if(len > 128)
		len = 128;
	words = (len + 3u) / 4u;
	if(words < 1u)
		words = 1u;
	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(x, (int)words, in, len);
	sc_load_L(l);
	mp_crypto_bn_mod(r, x, (int)words, l, _SC);
	mp_crypto_bn_to_le(out, 57, r, _SC);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_bn_leave(bk);
}

void mp_crypto_ed448_muladd(uint8_t out[57], const uint8_t *a, const uint8_t *b, const uint8_t *c) {
	uint32_t aa[_SC], bb[_SC], cc[_SC], prod[30], l[_SC], r[_SC];
	uint32_t carry;
	mp_crypto_lock_t bk;
	int i;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(aa, _SC, a, 57);
	mp_crypto_bn_from_le(bb, _SC, b, 57);
	mp_crypto_bn_from_le(cc, _SC, c, 57);
	mp_crypto_bn_mul(prod, aa, bb, _SC);
	carry = mp_crypto_bn_add(prod, prod, cc, _SC);
	for(i = _SC; i < 30; i++) {
		uint64_t s = (uint64_t)prod[i] + carry;

		prod[i] = (uint32_t)s;
		carry = (uint32_t)(s >> 32);
	}
	sc_load_L(l);
	mp_crypto_bn_mod(r, prod, 30, l, _SC);
	mp_crypto_bn_to_le(out, 57, r, _SC);
	mp_crypto_wipe(aa, sizeof(aa));
	mp_crypto_wipe(bb, sizeof(bb));
	mp_crypto_wipe(cc, sizeof(cc));
	mp_crypto_wipe(prod, sizeof(prod));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_bn_leave(bk);
}

int mp_crypto_ed448_lt_L(const uint8_t s[57]) {
	uint32_t a[_SC], l[_SC];
	mp_crypto_lock_t bk;
	int lt;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(a, _SC, s, 57);
	sc_load_L(l);
	lt = mp_crypto_bn_cmp(a, l, _SC) < 0;
	mp_crypto_bn_leave(bk);
	return(lt);
}

#ifndef MP_CRYPTO_SCA
void mp_crypto_ed448_prune(uint8_t s[57]) {
	s[0] &= 0xfc;
	s[56] = 0;
	s[55] |= 0x80;
}
#endif

void mp_crypto_ed448_wipe(mp_crypto_ed448_ws *ws) {
	mp_crypto_lock_t bk;

	mp_crypto_wipe(ws->t, sizeof(ws->t));
	mp_crypto_wipe(&ws->powb, sizeof(ws->powb));
	mp_crypto_wipe(&ws->powr, sizeof(ws->powr));
	mp_crypto_wipe(&ws->powt, sizeof(ws->powt));
	mp_crypto_wipe(&ws->acc, sizeof(ws->acc));
	mp_crypto_wipe(&ws->sum, sizeof(ws->sum));
	mp_crypto_wipe(&ws->bb, sizeof(ws->bb));
	mp_crypto_wipe(&ws->A, sizeof(ws->A));
	mp_crypto_wipe(&ws->R, sizeof(ws->R));
	mp_crypto_wipe(&ws->P, sizeof(ws->P));
	mp_crypto_wipe(&ws->Q, sizeof(ws->Q));
	bk = mp_crypto_bn_enter();
	mp_crypto_bn_clean();
	mp_crypto_bn_leave(bk);
}

#ifdef MP_CRYPTO_SCA
/* s + m*L fits in 479 bits. The ladder consumes a fixed 512-bit scalar. */
#define _BLIND_BITS 512
#define _BLIND_BYTES 64

static void ge_scale_base(mp_crypto_ed448_ws *ws, ge *o, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[56];
	fe lam, one;

	mp_crypto_mask_fill(rng, raw, 56);
	fe_from_bytes(&lam, raw);
	fe_1(&one);
	fe_cmov(&lam, &one, fe_is0(&lam));
	memcpy(o, &ws->base, sizeof(ge));
	fe_mul(&o->x, &o->x, &lam);
	fe_mul(&o->y, &o->y, &lam);
	fe_mul(&o->z, &o->z, &lam);
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(&lam, sizeof(lam));
	mp_crypto_wipe(&one, sizeof(one));
}

static void sc_blind_le(uint8_t out[64], const uint8_t s[57], uint32_t m) {
	uint32_t ss[16], ll[16], prod[16];
	uint64_t c = 0;
	mp_crypto_lock_t bk;
	int i;

	m |= (uint32_t)mp_ct_is_zero(m);
	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(ss, 16, s, 57);
	mp_crypto_bn_from_le(ll, 16, _L, 57);
	for(i = 0; i < 16; i++) {
		uint64_t p = mp_ct_mul(m, ll[i]);

		c += p + ss[i];
		prod[i] = (uint32_t)c;
		c >>= 32;
	}
	mp_crypto_bn_to_le(out, 64, prod, 16);
	mp_crypto_wipe(ss, sizeof(ss));
	mp_crypto_wipe(ll, sizeof(ll));
	mp_crypto_wipe(prod, sizeof(prod));
	mp_crypto_bn_leave(bk);
	(void)c;
}

static void ge_scalarmult_bits(mp_crypto_ed448_ws *ws, ge *r, const uint8_t *s, int bits, const ge *base) {
	int i;

	ge_identity(&ws->acc);
	memcpy(&ws->bb, base, sizeof(ge));
	for(i = bits - 1; i >= 0; i--) {
		mp_crypto_ed448_double(ws, &ws->acc, &ws->acc);
		mp_crypto_ed448_add(ws, &ws->sum, &ws->acc, &ws->bb);
		ge_cmov(&ws->acc, &ws->sum, (s[i >> 3] >> (i & 7)) & 1);
		MP_CRYPTO_MASK_PROBE(ws->acc.x.v[0]);
		MP_CRYPTO_MASK_PROBE(ws->acc.z.v[0]);
	}
	memcpy(r, &ws->acc, sizeof(ge));
}

static void sc_mul_mod(uint8_t out[57], const uint8_t *a, const uint8_t *b) {
	uint8_t z[57];

	memset(z, 0, sizeof(z));
	mp_crypto_ed448_muladd(out, a, b, z);
	mp_crypto_wipe(z, sizeof(z));
}

void mp_crypto_ed448_add_mod(uint8_t out[57], const uint8_t *a, const uint8_t *b) {
	uint32_t x[_SC], y[_SC], z[_SC], l[_SC];
	mp_crypto_lock_t bk;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(x, _SC, a, 57);
	mp_crypto_bn_from_le(y, _SC, b, 57);
	sc_load_L(l);
	mp_crypto_bn_add_mod(z, x, y, l, _SC);
	mp_crypto_bn_to_le(out, 57, z, _SC);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_bn_leave(bk);
}

void mp_crypto_ed448_sub_mod(uint8_t out[57], const uint8_t *a, const uint8_t *b) {
	uint32_t x[_SC], y[_SC], z[_SC], l[_SC];
	mp_crypto_lock_t bk;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(x, _SC, a, 57);
	mp_crypto_bn_from_le(y, _SC, b, 57);
	sc_load_L(l);
	mp_crypto_bn_sub_mod(z, x, y, l, _SC);
	mp_crypto_bn_to_le(out, 57, z, _SC);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_bn_leave(bk);
}

static void sc_mod_words(uint8_t out[57], const uint32_t *in, unsigned int words) {
	uint32_t l[_SC], r[_SC];
	mp_crypto_lock_t bk;

	bk = mp_crypto_bn_enter();
	sc_load_L(l);
	mp_crypto_bn_mod(r, in, (int)words, l, _SC);
	mp_crypto_bn_to_le(out, 57, r, _SC);
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_bn_leave(bk);
}

/** 2^(bits + MP_CRYPTO_MASK_WIDE_PAD) mod L. Public. */
static void sc_offset(uint8_t out[57], unsigned int bits) {
	uint32_t n[_WIDE], l[_SC], r[_SC];
	unsigned int bit = bits + MP_CRYPTO_MASK_WIDE_PAD;
	unsigned int words = (bit >> 5) + 1u;
	mp_crypto_lock_t bk;

	memset(n, 0, sizeof(n));
	n[bit >> 5] = 1u << (bit & 31);
	bk = mp_crypto_bn_enter();
	sc_load_L(l);
	mp_crypto_bn_mod(r, n, (int)words, l, _SC);
	mp_crypto_bn_to_le(out, 57, r, _SC);
	mp_crypto_wipe(n, sizeof(n));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_bn_leave(bk);
}

mp_ret_t mp_crypto_ed448_shares_mod(mp_crypto_mask_rng_t *rng, uint8_t r0[57], uint8_t r1[57], const uint8_t *b0, const uint8_t *b1, unsigned int nbytes, unsigned int bits) {
	uint32_t x0[MP_CRYPTO_MASK_WIDE_MAX], x1[MP_CRYPTO_MASK_WIDE_MAX];
	const uint32_t *src[2];
	uint8_t *dst[2], off[57];
	uint16_t perm[2];
	unsigned int words = (bits + MP_CRYPTO_MASK_WIDE_PAD + 1u + 31u) >> 5;
	unsigned int i;
	mp_crypto_lock_t bk;
	mp_ret_t ok;

	if(!bits || words > MP_CRYPTO_MASK_WIDE_MAX || (bits + MP_CRYPTO_MASK_WIDE_PAD + 1u) > 32u * words)
		return(FALSE);
	memset(x0, 0, sizeof(x0));
	memset(x1, 0, sizeof(x1));
	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(x0, (int)words, b0, nbytes);
	mp_crypto_bn_from_le(x1, (int)words, b1, nbytes);
	mp_crypto_bn_leave(bk);
	ok = mp_crypto_mask_b2a_wide(rng, x0, x1, bits, words);
	if(ok == TRUE) {
		src[0] = x0;
		src[1] = x1;
		dst[0] = r0;
		dst[1] = r1;
#if MP_CRYPTO_SCA_SHUFFLE
		mp_crypto_mask_shuffle(rng, perm, 2);
#else
		perm[0] = 0;
		perm[1] = 1;
#endif
		for(i = 0; i < 2; i++)
			sc_mod_words(dst[perm[i]], src[perm[i]], words);
		sc_offset(off, bits);
		mp_crypto_ed448_sub_mod(r0, r0, off);
		mp_crypto_wipe(off, sizeof(off));
	}
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	return(ok);
}

/** lo + (hi << 456), 32 words. 456 = 14 words + 8 bits. */
static void sc_join(uint8_t out[57], const uint32_t *lo, const uint32_t *hi) {
	uint32_t wide[_WIDE];
	uint64_t c = 0;
	unsigned int i;

	memset(wide, 0, sizeof(wide));
	for(i = 0; i < _HALF; i++)
		wide[i] = lo[i];
	for(i = 0; i < _HALF; i++) {
		c += ((uint64_t)hi[i] << 8) + wide[14 + i];
		wide[14 + i] = (uint32_t)c;
		c >>= 32;
	}
	wide[31] = (uint32_t)c;
	sc_mod_words(out, wide, _WIDE);
	mp_crypto_wipe(wide, sizeof(wide));
}

/**
 * 2^520 + 2^976 mod L. Each 456-bit half carries the public offset
 * 2^(456+64), and the high half is shifted by 456.
 */
static void sc_digest_offset(uint8_t out[57]) {
	uint32_t n[_WIDE], l[_SC], r[_SC];
	mp_crypto_lock_t bk;

	memset(n, 0, sizeof(n));
	n[520 >> 5] = 1u << (520 & 31);
	n[976 >> 5] = 1u << (976 & 31);
	bk = mp_crypto_bn_enter();
	sc_load_L(l);
	mp_crypto_bn_mod(r, n, _WIDE, l, _SC);
	mp_crypto_bn_to_le(out, 57, r, _SC);
	mp_crypto_wipe(n, sizeof(n));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_bn_leave(bk);
}

mp_ret_t mp_crypto_ed448_shares_digest(mp_crypto_mask_rng_t *rng, uint8_t r0[57], uint8_t r1[57], const uint8_t b0[114], const uint8_t b1[114]) {
	uint32_t lo0[MP_CRYPTO_MASK_WIDE_MAX], lo1[MP_CRYPTO_MASK_WIDE_MAX];
	uint32_t hi0[MP_CRYPTO_MASK_WIDE_MAX], hi1[MP_CRYPTO_MASK_WIDE_MAX];
	const uint32_t *lo[2], *hi[2];
	uint8_t *dst[2], off[57];
	uint16_t perm[2];
	unsigned int words = (456u + MP_CRYPTO_MASK_WIDE_PAD + 1u + 31u) >> 5;
	unsigned int i;
	mp_crypto_lock_t bk;
	mp_ret_t ok0, ok1;

	memset(lo0, 0, sizeof(lo0));
	memset(lo1, 0, sizeof(lo1));
	memset(hi0, 0, sizeof(hi0));
	memset(hi1, 0, sizeof(hi1));
	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(lo0, (int)words, b0, 57);
	mp_crypto_bn_from_le(lo1, (int)words, b1, 57);
	mp_crypto_bn_from_le(hi0, (int)words, b0 + 57, 57);
	mp_crypto_bn_from_le(hi1, (int)words, b1 + 57, 57);
	mp_crypto_bn_leave(bk);
	ok0 = mp_crypto_mask_b2a_wide(rng, lo0, lo1, 456, words);
	ok1 = mp_crypto_mask_b2a_wide(rng, hi0, hi1, 456, words);
	if(ok0 == TRUE && ok1 == TRUE) {
		lo[0] = lo0;
		lo[1] = lo1;
		hi[0] = hi0;
		hi[1] = hi1;
		dst[0] = r0;
		dst[1] = r1;
#if MP_CRYPTO_SCA_SHUFFLE
		mp_crypto_mask_shuffle(rng, perm, 2);
#else
		perm[0] = 0;
		perm[1] = 1;
#endif
		for(i = 0; i < 2; i++)
			sc_join(dst[perm[i]], lo[perm[i]], hi[perm[i]]);
		sc_digest_offset(off);
		mp_crypto_ed448_sub_mod(r0, r0, off);
		mp_crypto_wipe(off, sizeof(off));
		ok0 = TRUE;
	}
	else
		ok0 = FALSE;
	mp_crypto_wipe(lo0, sizeof(lo0));
	mp_crypto_wipe(lo1, sizeof(lo1));
	mp_crypto_wipe(hi0, sizeof(hi0));
	mp_crypto_wipe(hi1, sizeof(hi1));
	return(ok0);
}

void mp_crypto_ed448_mul_shares(mp_crypto_mask_rng_t *rng, uint8_t p0[57], uint8_t p1[57], const uint8_t k[57], const uint8_t a0[57], const uint8_t a1[57]) {
	const uint8_t *a[2];
	uint8_t *p[2];
	uint16_t perm[2];
	unsigned int i;

	a[0] = a0;
	a[1] = a1;
	p[0] = p0;
	p[1] = p1;
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, perm, 2);
#else
	perm[0] = 0;
	perm[1] = 1;
	(void)rng;
#endif
	for(i = 0; i < 2; i++)
		sc_mul_mod(p[perm[i]], k, a[perm[i]]);
}

void mp_crypto_ed448_sum_base(mp_crypto_ed448_ws *ws, ge *r, mp_crypto_mask_rng_t *rng, const uint8_t s0[57], const uint8_t s1[57]) {
	const uint8_t *s[2];
	ge *slot[2];
	uint16_t perm[2];
	uint8_t blind[64];
	ge base;
	unsigned int i;

	s[0] = s0;
	s[1] = s1;
	slot[0] = &ws->R;
	slot[1] = &ws->A;
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, perm, 2);
#else
	perm[0] = 0;
	perm[1] = 1;
#endif
	for(i = 0; i < 2; i++) {
		ge_scale_base(ws, &base, rng);
		sc_blind_le(blind, s[perm[i]], mp_crypto_mask_word(rng));
		ge_scalarmult_bits(ws, slot[i], blind, _BLIND_BITS, &base);
	}
	mp_crypto_ed448_add(ws, r, &ws->R, &ws->A);
	mp_crypto_wipe(blind, sizeof(blind));
	mp_crypto_wipe(&base, sizeof(base));
}

/** Scale P by a fresh non-zero field element. */
static void ge_scale(ge *o, const ge *p, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[56];
	fe lam, one;

	mp_crypto_mask_fill(rng, raw, 56);
	fe_from_bytes(&lam, raw);
	fe_1(&one);
	fe_cmov(&lam, &one, fe_is0(&lam));
	memcpy(o, p, sizeof(ge));
	fe_mul(&o->x, &o->x, &lam);
	fe_mul(&o->y, &o->y, &lam);
	fe_mul(&o->z, &o->z, &lam);
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(&lam, sizeof(lam));
	mp_crypto_wipe(&one, sizeof(one));
}

/**
 * s0*P + s1*P. Same blinding as sum_base, on an arbitrary point.
 * r is not ws->R or ws->A.
 */
void mp_crypto_ed448_sum_point(mp_crypto_ed448_ws *ws, ge *r, mp_crypto_mask_rng_t *rng, const uint8_t s0[57], const uint8_t s1[57], const ge *p) {
	const uint8_t *s[2];
	ge *slot[2];
	uint16_t perm[2];
	uint8_t blind[64];
	ge base;
	unsigned int i;

	s[0] = s0;
	s[1] = s1;
	slot[0] = &ws->R;
	slot[1] = &ws->A;
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, perm, 2);
#else
	perm[0] = 0;
	perm[1] = 1;
#endif
	for(i = 0; i < 2; i++) {
		ge_scale(&base, p, rng);
		sc_blind_le(blind, s[perm[i]], mp_crypto_mask_word(rng));
		ge_scalarmult_bits(ws, slot[i], blind, _BLIND_BITS, &base);
	}
	mp_crypto_ed448_add(ws, r, &ws->R, &ws->A);
	mp_crypto_wipe(blind, sizeof(blind));
	mp_crypto_wipe(&base, sizeof(base));
}
#endif

void mp_crypto_ed448_fe_0(fe *o) {
	fe_0(o);
}

void mp_crypto_ed448_fe_1(fe *o) {
	fe_1(o);
}

void mp_crypto_ed448_fe_load(fe *o, const uint8_t s[56]) {
	fe_from_bytes(o, s);
}

void mp_crypto_ed448_fe_tobytes(uint8_t out[56], const fe *a) {
	fe_to_bytes(out, a);
}

void mp_crypto_ed448_fe_add(fe *o, const fe *a, const fe *b) {
	fe_add(o, a, b);
}

void mp_crypto_ed448_fe_sub(fe *o, const fe *a, const fe *b) {
	fe_sub(o, a, b);
}

void mp_crypto_ed448_fe_mul(fe *o, const fe *a, const fe *b) {
	fe_mul(o, a, b);
}

void mp_crypto_ed448_fe_sq(fe *o, const fe *a) {
	fe_sqr(o, a);
}

void mp_crypto_ed448_fe_neg(fe *o, const fe *a) {
	fe z;

	fe_0(&z);
	fe_sub(o, &z, a);
	mp_crypto_wipe(&z, sizeof(z));
}

void mp_crypto_ed448_fe_inv(mp_crypto_ed448_ws *ws, fe *o, const fe *a) {
	fe_inv(ws, o, a);
}

void mp_crypto_ed448_fe_pow(mp_crypto_ed448_ws *ws, fe *o, const fe *base, const uint8_t exp[56]) {
	fe_pow(ws, o, base, exp);
}

int mp_crypto_ed448_fe_eq(const fe *a, const fe *b) {
	return(fe_eq(a, b));
}

int mp_crypto_ed448_fe_is0(const fe *a) {
	return(fe_is0(a));
}

int mp_crypto_ed448_fe_isneg(const fe *a) {
	uint8_t x[56];
	int n;

	fe_to_bytes(x, a);
	n = (int)(x[0] & 1);
	mp_crypto_wipe(x, sizeof(x));
	return(n);
}

void mp_crypto_ed448_fe_cmov(fe *d, const fe *s, int bit) {
	fe_cmov(d, s, bit);
}

void mp_crypto_ed448_fe_abs(fe *o, const fe *a) {
	fe n;

	fe_copy(o, a);
	mp_crypto_ed448_fe_neg(&n, o);
	fe_cmov(o, &n, mp_crypto_ed448_fe_isneg(o));
	mp_crypto_wipe(&n, sizeof(n));
}

int mp_crypto_ed448_lt_p(const uint8_t s[56]) {
	return((int)(bytes_ge(s, _pbytes) ^ 1u));
}

void mp_crypto_ed448_ident(ge *r) {
	ge_identity(r);
}

mp_crypto_lock_t mp_crypto_ed448_ws_take(mp_crypto_ed448_ws **out) {
	unsigned int slot;
	mp_crypto_lock_t key;

	key = mp_crypto_pool_take(&_ed448_pool, &slot);
	*out = &_ed448_ws[slot];
	return(key);
}

void mp_crypto_ed448_ws_give(mp_crypto_ed448_ws *ws, mp_crypto_lock_t key) {
	mp_crypto_pool_give(&_ed448_pool, (unsigned int)(ws - _ed448_ws), key);
}

#endif
