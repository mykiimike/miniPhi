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

#ifdef SUPPORT_COMMON_CRYPTO_ECC_EDWARDS_ED25519

#include <crypto/mask.h>
#include <crypto/edwards25519.h>

typedef mp_crypto_ed25519_fe fe;
typedef mp_crypto_ed25519_ge ge;

#ifndef MP_CRYPTO_ED25519_SLOTS
	#define MP_CRYPTO_ED25519_SLOTS 1
#endif

static mp_crypto_ed25519_ws _ed25519_ws[MP_CRYPTO_ED25519_SLOTS];
MP_CRYPTO_POOL(_ed25519_pool, MP_CRYPTO_ED25519_SLOTS);

/* p-2, (p+3)/8 and (p-1)/4, little-endian, for the inverse and the square root */
static const uint8_t _exp_inv[32] = {
	0xeb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f,
};
static const uint8_t _exp_sqrt[32] = {
	0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f,
};
static const uint8_t _exp_m1[32] = {
	0xfb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f,
};
static const uint8_t _pbytes[32] = {
	0xed, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f,
};
static const uint8_t _L[32] = {
	0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
};
static const uint8_t _bx[32] = {
	0x1a, 0xd5, 0x25, 0x8f, 0x60, 0x2d, 0x56, 0xc9, 0xb2, 0xa7, 0x25, 0x95, 0x60, 0xc7, 0x2c, 0x69,
	0x5c, 0xdc, 0xd6, 0xfd, 0x31, 0xe2, 0xa4, 0xc0, 0xfe, 0x53, 0x6e, 0xcd, 0xd3, 0x36, 0x69, 0x21,
};
static const uint8_t _by[32] = {
	0x58, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
	0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
};

static void fe_0(fe o) {
	memset(o, 0, sizeof(fe));
}

static void fe_1(fe o) {
	fe_0(o);
	o[0] = 1;
}

/* Arithmetic right shift by 16. The sign bits are filled from the unsigned
 * pattern, so a negative limb is not shifted as a signed value. */
static int64_t fe_asr16(int64_t x) {
	uint64_t u = (uint64_t)x;
	uint64_t sign = 0ull - (u >> 63);

	return((int64_t)((u >> 16) | (sign << 48)));
}

/* 38*v in two's complement, from shifts. v*38 fits in int64 for a reduced limb. */
static int64_t fe_mul38(int64_t v) {
	uint64_t u = (uint64_t)v;

	return((int64_t)((u << 5) + (u << 2) + (u << 1)));
}

static void fe_carry(fe o) {
	int i;
	int64_t c;

	for(i = 0; i < 16; i++) {
		o[i] += (int64_t)1 << 16;
		c = fe_asr16(o[i]);
		o[i] -= (int64_t)((uint64_t)c << 16);
		if(i < 15)
			o[i + 1] += c - 1;
		else
			o[0] += fe_mul38(c - 1);
	}
}

static void fe_norm(fe o) {
	/* A fixed number of carries, no early return: the count of passes it
	 * took to settle used to leak the magnitude of a secret field element. */
	int k;

	for(k = 0; k < 8; k++)
		fe_carry(o);
}

static void fe_add(fe o, const fe a, const fe b) {
	int i;

	for(i = 0; i < 16; i++)
		o[i] = a[i] + b[i];
	fe_norm(o);
}

static void fe_sub(fe o, const fe a, const fe b) {
	int i;

	for(i = 0; i < 16; i++)
		o[i] = a[i] - b[i];
	fe_norm(o);
}

/* Limbs coming out of fe_norm sit in 16 bits, so each factor fits in int32. */
static void fe_mul(fe o, const fe a, const fe b) {
	int64_t t[31];
	int i, j;

	memset(t, 0, sizeof(t));
	for(i = 0; i < 16; i++)
		for(j = 0; j < 16; j++)
			t[i + j] += mp_ct_muls((int32_t)a[i], (int32_t)b[j]);
	for(i = 0; i < 15; i++)
		t[i] += fe_mul38(t[i + 16]);
	for(i = 0; i < 16; i++)
		o[i] = t[i];
	fe_norm(o);
	mp_crypto_wipe(t, sizeof(t));
}

static void fe_sq(fe o, const fe a) {
	fe_mul(o, a, a);
}

static void fe_cmov(fe d, const fe s, int bit) {
	mp_ct_cmov(d, s, sizeof(fe), (uint32_t)bit);
}

static void fe_pow(mp_crypto_ed25519_ws *ws, fe out, const fe base, const uint8_t exp[32]) {
	int i;

	fe_1(ws->powr);
	memcpy(ws->powb, base, sizeof(fe));
	for(i = 255; i >= 0; i--) {
		fe_sq(ws->powr, ws->powr);
		fe_mul(ws->powt, ws->powr, ws->powb);
		fe_cmov(ws->powr, ws->powt, (exp[i >> 3] >> (i & 7)) & 1);
	}
	memcpy(out, ws->powr, sizeof(fe));
}

static void fe_inv(mp_crypto_ed25519_ws *ws, fe o, const fe a) {
	fe_pow(ws, o, a, _exp_inv);
}

/* 1 when a >= b, big-endian. Every byte is read. */
static uint32_t _bytes_ge(const uint8_t *a, const uint8_t *b) {
	uint32_t gt = 0;
	uint32_t lt = 0;
	int i;

	for(i = 31; i >= 0; i--) {
		uint32_t open = ~mp_ct_mask(gt | lt);

		gt |= mp_ct_lt((uint32_t)b[i], (uint32_t)a[i]) & open;
		lt |= mp_ct_lt((uint32_t)a[i], (uint32_t)b[i]) & open;
	}
	return(gt | (lt ^ 1u));
}

static void _sub32(uint8_t *a, const uint8_t *b) {
	uint32_t br = 0;
	int i;

	for(i = 0; i < 32; i++) {
		uint32_t d = (uint32_t)a[i] - (uint32_t)b[i] - br;

		a[i] = (uint8_t)d;
		br = (d >> 8) & 1u;
	}
}

static void fe_to_bytes(uint8_t out[32], const fe a) {
	fe t;
	int i, k;

	memcpy(t, a, sizeof(fe));
	fe_norm(t);
	memset(out, 0, 32);
	for(i = 0; i < 16; i++) {
		out[2 * i] = (uint8_t)t[i];
		out[2 * i + 1] = (uint8_t)((uint32_t)t[i] >> 8);
	}
	/* At most two subtractions of p bring a 256-bit value down. Four always run. */
	for(k = 0; k < 4; k++) {
		uint8_t tmp[32];
		uint32_t ge;

		memcpy(tmp, out, 32);
		_sub32(tmp, _pbytes);
		ge = _bytes_ge(out, _pbytes);
		mp_ct_cmov(out, tmp, 32, ge);
	}
}

static void fe_from_bytes(fe o, const uint8_t s[32]) {
	uint8_t t[32];
	int i;

	memcpy(t, s, 32);
	t[31] &= 127;
	for(i = 0; i < 16; i++)
		o[i] = (int64_t)t[2 * i] + ((int64_t)t[2 * i + 1] << 8);
}

static void fe_load(fe o, const uint8_t s[32]) {
	int i;

	for(i = 0; i < 16; i++)
		o[i] = (int64_t)s[2 * i] + ((int64_t)s[2 * i + 1] << 8);
}

static void fe_neg(mp_crypto_ed25519_ws *ws, fe o, const fe a) {
	fe_0(ws->u[3]);
	fe_sub(o, ws->u[3], a);
}

static int fe_eq(const fe a, const fe b) {
	uint8_t xa[32], xb[32];

	fe_to_bytes(xa, a);
	fe_to_bytes(xb, b);
	return((int)(mp_ct_memneq(xa, xb, 32) ^ 1u));
}

static int fe_is0(const fe a) {
	uint8_t x[32];
	uint32_t acc = 0;
	int i;

	fe_to_bytes(x, a);
	for(i = 0; i < 32; i++)
		acc |= x[i];
	return((int)mp_ct_is_zero(acc));
}

/* RFC 8032 section 5.1.4. r may alias p or q. */
void mp_crypto_ed25519_add(mp_crypto_ed25519_ws *ws, ge *r, const ge *p, const ge *q) {
	fe_sub(ws->u[0], p->y, p->x);
	fe_sub(ws->u[1], q->y, q->x);
	fe_mul(ws->t[0], ws->u[0], ws->u[1]);
	fe_add(ws->u[0], p->y, p->x);
	fe_add(ws->u[1], q->y, q->x);
	fe_mul(ws->t[1], ws->u[0], ws->u[1]);
	fe_mul(ws->u[0], p->t, q->t);
	fe_mul(ws->t[2], ws->u[0], ws->d2);
	fe_mul(ws->u[0], p->z, q->z);
	fe_add(ws->t[3], ws->u[0], ws->u[0]);
	fe_sub(ws->t[4], ws->t[1], ws->t[0]);
	fe_sub(ws->t[5], ws->t[3], ws->t[2]);
	fe_add(ws->t[6], ws->t[3], ws->t[2]);
	fe_add(ws->t[7], ws->t[1], ws->t[0]);
	fe_mul(r->x, ws->t[4], ws->t[5]);
	fe_mul(r->y, ws->t[6], ws->t[7]);
	fe_mul(r->t, ws->t[4], ws->t[7]);
	fe_mul(r->z, ws->t[5], ws->t[6]);
}

static void ge_double(mp_crypto_ed25519_ws *ws, ge *r, const ge *p) {
	fe_sq(ws->t[0], p->x);
	fe_sq(ws->t[1], p->y);
	fe_sq(ws->u[0], p->z);
	fe_add(ws->t[2], ws->u[0], ws->u[0]);
	fe_add(ws->t[7], ws->t[0], ws->t[1]);
	fe_add(ws->u[0], p->x, p->y);
	fe_sq(ws->u[0], ws->u[0]);
	fe_sub(ws->t[4], ws->t[7], ws->u[0]);
	fe_sub(ws->t[6], ws->t[0], ws->t[1]);
	fe_add(ws->t[5], ws->t[2], ws->t[6]);
	fe_mul(r->x, ws->t[4], ws->t[5]);
	fe_mul(r->y, ws->t[6], ws->t[7]);
	fe_mul(r->t, ws->t[4], ws->t[7]);
	fe_mul(r->z, ws->t[5], ws->t[6]);
}

static void ge_cmov(ge *d, const ge *s, int bit) {
	fe_cmov(d->x, s->x, bit);
	fe_cmov(d->y, s->y, bit);
	fe_cmov(d->z, s->z, bit);
	fe_cmov(d->t, s->t, bit);
}

/* Little-endian bits. Every step doubles, adds base, and cmovs. */
void mp_crypto_ed25519_scalarmult(mp_crypto_ed25519_ws *ws, ge *r, const uint8_t s[32], const ge *base) {
	int i;

	fe_0(ws->acc.x);
	fe_1(ws->acc.y);
	fe_1(ws->acc.z);
	fe_0(ws->acc.t);
	memcpy(&ws->bb, base, sizeof(ge));
	for(i = 255; i >= 0; i--) {
		ge_double(ws, &ws->acc, &ws->acc);
		mp_crypto_ed25519_add(ws, &ws->sum, &ws->acc, &ws->bb);
		ge_cmov(&ws->acc, &ws->sum, (s[i >> 3] >> (i & 7)) & 1);
	}
	memcpy(r, &ws->acc, sizeof(ge));
}

void mp_crypto_ed25519_encode(mp_crypto_ed25519_ws *ws, uint8_t out[32], const ge *p) {
	uint8_t x[32];

	fe_inv(ws, ws->u[0], p->z);
	fe_mul(ws->u[1], p->x, ws->u[0]);
	fe_mul(ws->u[2], p->y, ws->u[0]);
	fe_to_bytes(out, ws->u[2]);
	fe_to_bytes(x, ws->u[1]);
	out[31] |= (x[0] & 1) << 7;
}

/* x^2 = (y^2 - 1) / (d y^2 + 1). Fails on a non-point or a non-canonical y. */
int mp_crypto_ed25519_decode(mp_crypto_ed25519_ws *ws, ge *r, const uint8_t in[32]) {
	uint8_t yb[32];
	uint8_t xb[32];
	int x0;

	memcpy(yb, in, 32);
	x0 = yb[31] >> 7;
	yb[31] &= 127;
	if(_bytes_ge(yb, _pbytes))
		return(0);
	fe_from_bytes(r->y, yb);
	fe_1(r->z);
	fe_sq(ws->t[0], r->y);
	fe_mul(ws->t[1], ws->t[0], ws->d);
	fe_1(ws->u[0]);
	fe_sub(ws->t[0], ws->t[0], ws->u[0]);
	fe_add(ws->t[1], ws->t[1], ws->u[0]);
	fe_inv(ws, ws->t[2], ws->t[1]);
	fe_mul(ws->t[0], ws->t[0], ws->t[2]);
	fe_pow(ws, r->x, ws->t[0], _exp_sqrt);
	fe_sq(ws->t[2], r->x);
	if(!fe_eq(ws->t[2], ws->t[0])) {
		fe_mul(r->x, r->x, ws->sqrtm1);
		fe_sq(ws->t[2], r->x);
		if(!fe_eq(ws->t[2], ws->t[0]))
			return(0);
	}
	fe_to_bytes(xb, r->x);
	if(fe_is0(r->x) && x0)
		return(0);
	if((xb[0] & 1) != x0)
		fe_neg(ws, r->x, r->x);
	fe_mul(r->t, r->x, r->y);
	return(1);
}

void mp_crypto_ed25519_ready(mp_crypto_ed25519_ws *ws) {
	fe two;

	if(ws->ready)
		return;
	fe_0(ws->u[0]);
	ws->u[0][0] = 121665;
	fe_0(ws->u[1]);
	ws->u[1][0] = 121666;
	fe_inv(ws, ws->u[1], ws->u[1]);
	fe_mul(ws->d, ws->u[0], ws->u[1]);
	fe_neg(ws, ws->d, ws->d);
	fe_add(ws->d2, ws->d, ws->d);
	fe_0(two);
	two[0] = 2;
	fe_pow(ws, ws->sqrtm1, two, _exp_m1);
	fe_from_bytes(ws->base.x, _bx);
	fe_from_bytes(ws->base.y, _by);
	fe_1(ws->base.z);
	fe_mul(ws->base.t, ws->base.x, ws->base.y);
	ws->ready = 1;
}

/* 8x8 schoolbook. mp_ct_mul is the only 32x32->64; the tail always runs. */
static void sc_words_mul(uint32_t *r, const uint32_t *a, const uint32_t *b) {
	int n = 8;
	int i, j, k;

	for(i = 0; i < n * 2; i++)
		r[i] = 0;
	for(i = 0; i < n; i++) {
		uint64_t c = 0;

		for(j = 0; j < n; j++) {
			uint64_t p = mp_ct_mul(a[j], b[i]);
			uint64_t sum = (uint64_t)r[i + j] + (uint32_t)p + (uint32_t)c;

			r[i + j] = (uint32_t)sum;
			c = (p >> 32) + (sum >> 32) + (c >> 32);
		}
		for(k = i + n; k < n * 2; k++) {
			uint64_t sum = (uint64_t)r[k] + (uint32_t)c;

			r[k] = (uint32_t)sum;
			c = (c >> 32) + (sum >> 32);
		}
	}
}

void mp_crypto_ed25519_reduce(uint8_t out[32], const uint8_t *in, unsigned int len) {
	uint32_t x[16], l[8], r[8];
	mp_crypto_lock_t bk;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(x, 16, in, len > 64 ? 64 : len);
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_mod(r, x, 16, l, 8);
	mp_crypto_bn_to_le(out, 32, r, 8);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_bn_leave(bk);
}

void mp_crypto_ed25519_muladd(uint8_t out[32], const uint8_t *a, const uint8_t *b, const uint8_t *c) {
	uint32_t aa[8], bb[8], cc[8], prod[16], l[8], r[8];
	uint32_t carry;
	mp_crypto_lock_t bk;
	int i;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(aa, 8, a, 32);
	mp_crypto_bn_from_le(bb, 8, b, 32);
	mp_crypto_bn_from_le(cc, 8, c, 32);
	sc_words_mul(prod, aa, bb);
	carry = mp_crypto_bn_add(prod, prod, cc, 8);
	for(i = 8; i < 16; i++) {
		uint64_t s = (uint64_t)prod[i] + carry;

		prod[i] = (uint32_t)s;
		carry = (uint32_t)(s >> 32);
	}
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_mod(r, prod, 16, l, 8);
	mp_crypto_bn_to_le(out, 32, r, 8);
	mp_crypto_wipe(aa, sizeof(aa));
	mp_crypto_wipe(bb, sizeof(bb));
	mp_crypto_wipe(cc, sizeof(cc));
	mp_crypto_wipe(prod, sizeof(prod));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_bn_leave(bk);
}

int mp_crypto_ed25519_lt_L(const uint8_t s[32]) {
	uint32_t a[8], l[8];
	mp_crypto_lock_t bk;
	int lt;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(a, 8, s, 32);
	mp_crypto_bn_from_le(l, 8, _L, 32);
	lt = mp_crypto_bn_cmp(a, l, 8) < 0;
	mp_crypto_bn_leave(bk);
	return(lt);
}

#ifndef MP_CRYPTO_SCA
void mp_crypto_ed25519_clamp(uint8_t s[32]) {
	s[0] &= 248;
	s[31] &= 63;
	s[31] |= 64;
}
#endif

void mp_crypto_ed25519_wipe(mp_crypto_ed25519_ws *ws) {
	mp_crypto_lock_t bk;

	mp_crypto_wipe(ws->t, sizeof(ws->t));
	mp_crypto_wipe(ws->u, sizeof(ws->u));
	mp_crypto_wipe(ws->powb, sizeof(ws->powb));
	mp_crypto_wipe(ws->powr, sizeof(ws->powr));
	mp_crypto_wipe(ws->powt, sizeof(ws->powt));
	mp_crypto_wipe(&ws->acc, sizeof(ws->acc));
	mp_crypto_wipe(&ws->sum, sizeof(ws->sum));
	mp_crypto_wipe(&ws->bb, sizeof(ws->bb));
	mp_crypto_wipe(&ws->A, sizeof(ws->A));
	mp_crypto_wipe(&ws->R, sizeof(ws->R));
	bk = mp_crypto_bn_enter();
	mp_crypto_bn_clean();
	mp_crypto_bn_leave(bk);
}


#ifdef MP_CRYPTO_SCA
/* r + m*L fits in 288 bits: L < 2^253 and m < 2^32, so the sum is < 2^286. */
#define _BLIND_BITS 288

static void ge_scale(ge *o, const ge *p, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[32];
	fe lam, one;

	mp_crypto_mask_fill(rng, raw, 32);
	fe_from_bytes(lam, raw);
	fe_1(one);
	fe_cmov(lam, one, fe_is0(lam));
	memcpy(o, p, sizeof(ge));
	fe_mul(o->x, o->x, lam);
	fe_mul(o->y, o->y, lam);
	fe_mul(o->z, o->z, lam);
	fe_mul(o->t, o->t, lam);
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(lam, sizeof(lam));
	mp_crypto_wipe(one, sizeof(one));
}

static void ge_scale_base(mp_crypto_ed25519_ws *ws, ge *o, mp_crypto_mask_rng_t *rng) {
	ge_scale(o, &ws->base, rng);
}

/** Little-endian s + m*L. m == 0 is replaced by 1. */
static void sc_blind_le(uint8_t out[36], const uint8_t s[32], uint32_t m) {
	uint32_t ss[9], ll[8], prod[9];
	uint64_t c = 0;
	mp_crypto_lock_t bk;
	int i;

	m |= (uint32_t)mp_ct_is_zero(m);
	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(ss, 9, s, 32);
	mp_crypto_bn_from_le(ll, 8, _L, 32);
	for(i = 0; i < 8; i++) {
		uint64_t p = mp_ct_mul(m, ll[i]);

		c += p + ss[i];
		prod[i] = (uint32_t)c;
		c >>= 32;
	}
	prod[8] = (uint32_t)c;
	mp_crypto_bn_to_le(out, 36, prod, 9);
	mp_crypto_wipe(ss, sizeof(ss));
	mp_crypto_wipe(ll, sizeof(ll));
	mp_crypto_wipe(prod, sizeof(prod));
	mp_crypto_bn_leave(bk);
}

static void ge_scalarmult_bits(mp_crypto_ed25519_ws *ws, ge *r, const uint8_t *s, int bits, const ge *base) {
	int i;

	fe_0(ws->acc.x);
	fe_1(ws->acc.y);
	fe_1(ws->acc.z);
	fe_0(ws->acc.t);
	memcpy(&ws->bb, base, sizeof(ge));
	for(i = bits - 1; i >= 0; i--) {
		ge_double(ws, &ws->acc, &ws->acc);
		mp_crypto_ed25519_add(ws, &ws->sum, &ws->acc, &ws->bb);
		ge_cmov(&ws->acc, &ws->sum, (s[i >> 3] >> (i & 7)) & 1);
		MP_CRYPTO_MASK_PROBE((uint32_t)ws->acc.x[0]);
		MP_CRYPTO_MASK_PROBE((uint32_t)ws->acc.z[0]);
	}
	memcpy(r, &ws->acc, sizeof(ge));
}

static void sc_mul_mod(uint8_t out[32], const uint8_t *a, const uint8_t *b) {
	uint8_t z[32];

	memset(z, 0, sizeof(z));
	mp_crypto_ed25519_muladd(out, a, b, z);
	mp_crypto_wipe(z, sizeof(z));
}

void mp_crypto_ed25519_add_mod(uint8_t out[32], const uint8_t *a, const uint8_t *b) {
	uint32_t x[8], y[8], z[8], l[8];
	mp_crypto_lock_t bk;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(x, 8, a, 32);
	mp_crypto_bn_from_le(y, 8, b, 32);
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_add_mod(z, x, y, l, 8);
	mp_crypto_bn_to_le(out, 32, z, 8);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_bn_leave(bk);
}

void mp_crypto_ed25519_sub_mod(uint8_t out[32], const uint8_t *a, const uint8_t *b) {
	uint32_t x[8], y[8], z[8], l[8];
	mp_crypto_lock_t bk;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(x, 8, a, 32);
	mp_crypto_bn_from_le(y, 8, b, 32);
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_sub_mod(z, x, y, l, 8);
	mp_crypto_bn_to_le(out, 32, z, 8);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_bn_leave(bk);
}

static void sc_mod_words(uint8_t out[32], const uint32_t *in, unsigned int words) {
	uint32_t l[8], r[8];
	mp_crypto_lock_t bk;

	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_mod(r, in, (int)words, l, 8);
	mp_crypto_bn_to_le(out, 32, r, 8);
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_bn_leave(bk);
}

/** 2^(bits + MP_CRYPTO_MASK_WIDE_PAD) mod L. Public. */
static void sc_offset(uint8_t out[32], unsigned int bits) {
	uint32_t n[MP_CRYPTO_MASK_WIDE_MAX], l[8], r[8];
	unsigned int bit = bits + MP_CRYPTO_MASK_WIDE_PAD;
	unsigned int words = (bit >> 5) + 1u;
	mp_crypto_lock_t bk;

	memset(n, 0, sizeof(n));
	n[bit >> 5] = 1u << (bit & 31);
	bk = mp_crypto_bn_enter();
	mp_crypto_bn_from_le(l, 8, _L, 32);
	mp_crypto_bn_mod(r, n, (int)words, l, 8);
	mp_crypto_bn_to_le(out, 32, r, 8);
	mp_crypto_wipe(n, sizeof(n));
	mp_crypto_wipe(l, sizeof(l));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_bn_leave(bk);
}

/**
 * Boolean shares of a value below 2^bits to additive shares mod L.
 * b2a_wide returns x = x0 + x1 - 2^(bits+PAD) over the integers, each share
 * below 2^(bits+PAD+1). 32*words must be at least bits+PAD+1, which the
 * word count here is. x ≡ (x0 mod L) + (x1 mod L) - (2^(bits+PAD) mod L)
 * (mod L). The offset is public and is subtracted from the first share, so
 * r0 + r1 ≡ x (mod L) and x itself is not formed. FALSE leaves r0 and r1
 * unwritten.
 */
mp_ret_t mp_crypto_ed25519_shares_mod(mp_crypto_mask_rng_t *rng, uint8_t r0[32], uint8_t r1[32], const uint8_t *b0, const uint8_t *b1, unsigned int nbytes, unsigned int bits) {
	uint32_t x0[MP_CRYPTO_MASK_WIDE_MAX], x1[MP_CRYPTO_MASK_WIDE_MAX];
	const uint32_t *src[2];
	uint8_t *dst[2], off[32];
	uint16_t perm[2];
	unsigned int words = (bits + MP_CRYPTO_MASK_WIDE_PAD + 1u + 31u) >> 5;
	unsigned int i;
	mp_crypto_lock_t bk;
	mp_ret_t ok;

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
		mp_crypto_ed25519_sub_mod(r0, r0, off);
		mp_crypto_wipe(off, sizeof(off));
	}
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	return(ok);
}

/** k*a0 and k*a1, in either order. k is public. */
void mp_crypto_ed25519_mul_shares(mp_crypto_mask_rng_t *rng, uint8_t p0[32], uint8_t p1[32], const uint8_t k[32], const uint8_t a0[32], const uint8_t a1[32]) {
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

/**
 * s0*B + s1*B. The two ladders commute, so their order may be shuffled.
 * r is not ws->R or ws->A: those hold the two results across the second ladder,
 * which reuses ws->sum.
 */
void mp_crypto_ed25519_sum_base(mp_crypto_ed25519_ws *ws, ge *r, mp_crypto_mask_rng_t *rng, const uint8_t s0[32], const uint8_t s1[32]) {
	const uint8_t *s[2];
	ge *slot[2];
	uint16_t perm[2];
	uint8_t blind[36];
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
	mp_crypto_ed25519_add(ws, r, &ws->R, &ws->A);
	mp_crypto_wipe(blind, sizeof(blind));
	mp_crypto_wipe(&base, sizeof(base));
}

/**
 * s0*P + s1*P. Same blinding as sum_base, on an arbitrary point.
 * r is not ws->R or ws->A.
 */
void mp_crypto_ed25519_sum_point(mp_crypto_ed25519_ws *ws, ge *r, mp_crypto_mask_rng_t *rng, const uint8_t s0[32], const uint8_t s1[32], const ge *p) {
	const uint8_t *s[2];
	ge *slot[2];
	uint16_t perm[2];
	uint8_t blind[36];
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
	mp_crypto_ed25519_add(ws, r, &ws->R, &ws->A);
	mp_crypto_wipe(blind, sizeof(blind));
	mp_crypto_wipe(&base, sizeof(base));
}
#endif

void mp_crypto_ed25519_fe_0(fe o) {
	fe_0(o);
}

void mp_crypto_ed25519_fe_1(fe o) {
	fe_1(o);
}

void mp_crypto_ed25519_fe_frombytes(fe o, const uint8_t s[32]) {
	fe_from_bytes(o, s);
}

void mp_crypto_ed25519_fe_load(fe o, const uint8_t s[32]) {
	fe_load(o, s);
}

void mp_crypto_ed25519_fe_tobytes(uint8_t out[32], const fe a) {
	fe_to_bytes(out, a);
}

void mp_crypto_ed25519_fe_add(fe o, const fe a, const fe b) {
	fe_add(o, a, b);
}

void mp_crypto_ed25519_fe_sub(fe o, const fe a, const fe b) {
	fe_sub(o, a, b);
}

void mp_crypto_ed25519_fe_mul(fe o, const fe a, const fe b) {
	fe_mul(o, a, b);
}

void mp_crypto_ed25519_fe_sq(fe o, const fe a) {
	fe_sq(o, a);
}

void mp_crypto_ed25519_fe_neg(mp_crypto_ed25519_ws *ws, fe o, const fe a) {
	fe_neg(ws, o, a);
}

void mp_crypto_ed25519_fe_pow(mp_crypto_ed25519_ws *ws, fe o, const fe base, const uint8_t exp[32]) {
	fe_pow(ws, o, base, exp);
}

int mp_crypto_ed25519_fe_eq(const fe a, const fe b) {
	return(fe_eq(a, b));
}

int mp_crypto_ed25519_fe_is0(const fe a) {
	return(fe_is0(a));
}

int mp_crypto_ed25519_fe_isneg(const fe a) {
	uint8_t x[32];
	int n;

	fe_to_bytes(x, a);
	n = (int)(x[0] & 1);
	mp_crypto_wipe(x, sizeof(x));
	return(n);
}

void mp_crypto_ed25519_fe_cmov(fe d, const fe s, int bit) {
	fe_cmov(d, s, bit);
}

void mp_crypto_ed25519_fe_abs(mp_crypto_ed25519_ws *ws, fe o, const fe a) {
	fe n;

	memcpy(o, a, sizeof(fe));
	fe_neg(ws, n, o);
	fe_cmov(o, n, mp_crypto_ed25519_fe_isneg(o));
	mp_crypto_wipe(n, sizeof(n));
}

int mp_crypto_ed25519_lt_p(const uint8_t s[32]) {
	return((int)(_bytes_ge(s, _pbytes) ^ 1u));
}

void mp_crypto_ed25519_ident(ge *r) {
	fe_0(r->x);
	fe_1(r->y);
	fe_1(r->z);
	fe_0(r->t);
}

mp_crypto_lock_t mp_crypto_ed25519_ws_take(mp_crypto_ed25519_ws **out) {
	unsigned int slot;
	mp_crypto_lock_t key;

	key = mp_crypto_pool_take(&_ed25519_pool, &slot);
	*out = &_ed25519_ws[slot];
	return(key);
}

void mp_crypto_ed25519_ws_give(mp_crypto_ed25519_ws *ws, mp_crypto_lock_t key) {
	mp_crypto_pool_give(&_ed25519_pool, (unsigned int)(ws - _ed25519_ws), key);
}

#endif
