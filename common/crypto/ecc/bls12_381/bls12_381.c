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

#ifdef SUPPORT_COMMON_CRYPTO_ECC_BLS12_381

#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/mask.h>
#include "bls12_381.h"

/**
@defgroup mpCommonBls12381 BLS12-381

@ingroup mpCommon

@brief BLS12-381 G1, G2 and the optimal ate pairing

Fp is twelve little-endian limbs. Products go through mp_crypto_bn_mul
and mp_crypto_bn_mod. G1 and G2 use Jacobian coordinates for the group
law and homogeneous coordinates in the Miller loop. Decode rejects a
non-canonical field element. Subgroup membership is [r]P = O.

@{
*/

#define BLS_N 12
#define BLS_SN 8
#define BLS_X64 0xd201000000010000ULL

static const uint32_t _p[12] = {
	0xffffaaab, 0xb9feffff, 0xb153ffff, 0x1eabfffe, 0xf6b0f624, 0x6730d2a0,
	0xf38512bf, 0x64774b84, 0x434bacd7, 0x4b1ba7b6, 0x397fe69a, 0x1a0111ea,
};
static const uint32_t _r[8] = {
	0x00000001, 0xffffffff, 0xfffe5bfe, 0x53bda402, 0x09a1d805, 0x3339d808,
	0x299d7d48, 0x73eda753,
};
static const uint32_t _gx[12] = {
	0xdb22c6bb, 0xfb3af00a, 0xf97a1aef, 0x6c55e83f, 0x171bac58, 0xa14e3a3f,
	0x9774b905, 0xc3688c4f, 0x4fa9ac0f, 0x2695638c, 0x3197d794, 0x17f1d3a7,
};
static const uint32_t _gy[12] = {
	0x46c5e7e1, 0x0caa2329, 0xa2888ae4, 0xd03cc744, 0x2c04b3ed, 0x00db18cb,
	0xd5d00af6, 0xfcf5e095, 0x741d8ae4, 0xa09e30ed, 0xe3aaa0f1, 0x08b3f481,
};
static const uint32_t _g2x0[12] = {
	0xc121bdb8, 0xd48056c8, 0xa805bbef, 0x0bac0326, 0x7ae3d177, 0xb4510b64,
	0xfa403b02, 0xc6e47ad4, 0x2dc51051, 0x26080527, 0xf08f0a91, 0x024aa2b2,
};
static const uint32_t _g2x1[12] = {
	0x5d042b7e, 0xe5ac7d05, 0x13945d57, 0x334cf112, 0xdc7f5049, 0xb5da61bb,
	0x9920b61a, 0x596bd0d0, 0x88274f65, 0x7dacd3a0, 0x52719f60, 0x13e02b60,
};
static const uint32_t _g2y0[12] = {
	0x08b82801, 0xe1935486, 0x3baca289, 0x923ac9cc, 0x5160d12c, 0x6d429a69,
	0x8cbdd3a7, 0xadfd9baa, 0xda2e351a, 0x8cc9cdc6, 0x727d6e11, 0x0ce5d527,
};
static const uint32_t _g2y1[12] = {
	0xf05f79be, 0xaaa9075f, 0x5cec1da1, 0x3f370d27, 0x572e99ab, 0x267492ab,
	0x85a763af, 0xcb3e287e, 0x2bc28b99, 0x32acd2b0, 0x2ea734cc, 0x0606c4a0,
};
static const uint32_t _p_plus1_4[12] = {
	0xffffeaab, 0xee7fbfff, 0xac54ffff, 0x07aaffff, 0x3dac3d89, 0xd9cc34a8,
	0x3ce144af, 0xd91dd2e1, 0x90d2eb35, 0x92c6e9ed, 0x8e5ff9a6, 0x0680447a,
};
static const uint32_t _p_minus3_4[12] = {
	0xffffeaaa, 0xee7fbfff, 0xac54ffff, 0x07aaffff, 0x3dac3d89, 0xd9cc34a8,
	0x3ce144af, 0xd91dd2e1, 0x90d2eb35, 0x92c6e9ed, 0x8e5ff9a6, 0x0680447a,
};
static const uint32_t _p_minus1_2[12] = {
	0xffffd555, 0xdcff7fff, 0x58a9ffff, 0x0f55ffff, 0x7b587b12, 0xb3986950,
	0x79c2895f, 0xb23ba5c2, 0x21a5d66b, 0x258dd3db, 0x1cbff34d, 0x0d0088f5,
};
static const uint32_t _half_p1[12] = {
	0xffffd556, 0xdcff7fff, 0x58a9ffff, 0x0f55ffff, 0x7b587b12, 0xb3986950,
	0x79c2895f, 0xb23ba5c2, 0x21a5d66b, 0x258dd3db, 0x1cbff34d, 0x0d0088f5,
};
static const uint32_t _fp6_frob_c1_c1[12] = {
	0x0000aaac, 0x8bfd0000, 0x4f49fffd, 0x409427eb, 0x0fb85f9b, 0x897d2965,
	0x89759ad4, 0xaa0d857d, 0x63d4de85, 0xec024086, 0x397fe699, 0x1a0111ea,
};
static const uint32_t _fp6_frob_c2_c0[12] = {
	0x0000aaad, 0x8bfd0000, 0x4f49fffd, 0x409427eb, 0x0fb85f9b, 0x897d2965,
	0x89759ad4, 0xaa0d857d, 0x63d4de85, 0xec024086, 0x397fe699, 0x1a0111ea,
};
static const uint32_t _fp12_frob_c0[12] = {
	0x92235fb8, 0x8d0775ed, 0x63e7813d, 0xf67ea53d, 0x84bab9c4, 0x7b2443d7,
	0x3cbd5f4f, 0x0fd603fd, 0x202c0d1f, 0xc231beb4, 0x02bb0667, 0x1904d3bf,
};
static const uint32_t _fp12_frob_c1[12] = {
	0x6ddc4af3, 0x2cf78a12, 0x4d6c7ec2, 0x282d5ac1, 0x71f63c5f, 0xec0c8ec9,
	0xb6c7b36f, 0x54a14787, 0x231f9fb8, 0x88e9e902, 0x36c4e032, 0x00fc3e2b,
};
static const uint32_t _beta[12] = {
	0xfffefffe, 0x2e01ffff, 0x620a0002, 0xde17d813, 0xe6f89688, 0xddb3a93b,
	0x6a0f77ea, 0xba69c607, 0xdf76ce51, 0x5f19672f, 0x00000000, 0x00000000,
};

typedef uint32_t bls_fp[BLS_N];

typedef struct {
	bls_fp c0, c1;
} bls_fp2;

typedef struct {
	bls_fp2 c0, c1, c2;
} bls_fp6;

typedef struct {
	bls_fp6 c0, c1;
} bls_fp12;

typedef struct {
	bls_fp x, y, z;
	uint32_t inf;
} bls_g1;

typedef struct {
	bls_fp2 x, y, z;
	uint32_t inf;
} bls_g2;

struct _bls_ws {
	uint32_t prod[BLS_N * 2];
	bls_fp f[16];
	bls_fp2 e[16];
	bls_g1 p1, q1, r1, t1;
	bls_g2 p2, q2, r2, t2;
	bls_fp12 f12, t12, u12, v12;
	bls_fp6 f6, t6;
};
static struct _bls_ws _bls_ws[MP_CRYPTO_BLS12_381_SLOTS];
MP_CRYPTO_POOL(_bls_pool, MP_CRYPTO_BLS12_381_SLOTS);

#define _prod (ws->prod)
#define _f (ws->f)
#define _e (ws->e)

static void bls_wipe(struct _bls_ws *ws) {
	mp_crypto_wipe(ws, sizeof(*ws));
	mp_crypto_bn_clean();
}

static uint32_t fp_is_zero(const uint32_t *a) {
	uint32_t acc = 0;
	int i;

	for(i = 0; i < BLS_N; i++)
		acc |= a[i];
	return(mp_ct_is_zero(acc));
}

static uint32_t fp_eq(const uint32_t *a, const uint32_t *b) {
	uint32_t d = 0;
	int i;

	for(i = 0; i < BLS_N; i++)
		d |= a[i] ^ b[i];
	return(mp_ct_is_zero(d));
}

static void fp_cmov(uint32_t *dst, const uint32_t *src, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);
	int i;

	for(i = 0; i < BLS_N; i++)
		dst[i] = mp_ct_select(mask, src[i], dst[i]);
}

static void fp_copy(uint32_t *d, const uint32_t *s) {
	mp_crypto_bn_copy(d, s, BLS_N);
}

static void fp_zero(uint32_t *a) {
	mp_crypto_bn_zero(a, BLS_N);
}

static void fp_one(uint32_t *a) {
	fp_zero(a);
	a[0] = 1;
}

static void fp_add(uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_add_mod(r, a, b, _p, BLS_N);
}

static void fp_sub(uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_sub_mod(r, a, b, _p, BLS_N);
}

static void fp_neg(uint32_t *r, const uint32_t *a) {
	uint32_t z[BLS_N];

	fp_zero(z);
	fp_sub(r, z, a);
}

static void fp_mul(struct _bls_ws *ws, uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_mul(_prod, a, b, BLS_N);
	mp_crypto_bn_mod(r, _prod, BLS_N + BLS_N, _p, BLS_N);
	mp_crypto_wipe(_prod, sizeof(_prod));
}

static void fp_sqr(struct _bls_ws *ws, uint32_t *r, const uint32_t *a) {
	fp_mul(ws, r, a, a);
}

static uint32_t fp_below_p(const uint32_t *a) {
	uint32_t tmp[BLS_N];
	uint32_t br = mp_crypto_bn_sub(tmp, a, _p, BLS_N);

	mp_crypto_wipe(tmp, sizeof(tmp));
	return(br);
}

static uint32_t fp_lex_largest(const uint32_t *a) {
	uint32_t tmp[BLS_N];
	uint32_t br = mp_crypto_bn_sub(tmp, a, _half_p1, BLS_N);

	mp_crypto_wipe(tmp, sizeof(tmp));
	return(br ^ 1u);
}

static int fp_inv(uint32_t *r, const uint32_t *a) {
	uint32_t t[BLS_N];
	int ok;

	fp_copy(t, a);
	ok = mp_crypto_bn_modinv(r, t, _p, BLS_N) == TRUE;
	mp_crypto_wipe(t, sizeof(t));
	return(ok);
}

static void fp_pow(uint32_t *r, const uint32_t *a, const uint32_t *e) {
	uint32_t t[BLS_N];

	fp_copy(t, a);
	if(mp_crypto_bn_modexp(r, t, e, BLS_N, _p, BLS_N) != TRUE)
		fp_zero(r);
	mp_crypto_wipe(t, sizeof(t));
}

static int fp_sqrt(struct _bls_ws *ws, uint32_t *r, const uint32_t *a) {
	uint32_t s[BLS_N];
	uint32_t chk[BLS_N];
	uint32_t ok;

	fp_pow(s, a, _p_plus1_4);
	fp_sqr(ws, chk, s);
	ok = fp_eq(chk, a);
	fp_cmov(r, s, ok);
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(chk, sizeof(chk));
	return((int)ok);
}

static void fp2_copy(bls_fp2 *d, const bls_fp2 *s) {
	fp_copy(d->c0, s->c0);
	fp_copy(d->c1, s->c1);
}

static void fp2_zero(bls_fp2 *a) {
	fp_zero(a->c0);
	fp_zero(a->c1);
}

static void fp2_one(bls_fp2 *a) {
	fp_one(a->c0);
	fp_zero(a->c1);
}

static uint32_t fp2_is_zero(const bls_fp2 *a) {
	return(fp_is_zero(a->c0) & fp_is_zero(a->c1));
}

static uint32_t fp2_eq(const bls_fp2 *a, const bls_fp2 *b) {
	return(fp_eq(a->c0, b->c0) & fp_eq(a->c1, b->c1));
}

static void fp2_cmov(bls_fp2 *d, const bls_fp2 *s, uint32_t bit) {
	fp_cmov(d->c0, s->c0, bit);
	fp_cmov(d->c1, s->c1, bit);
}

static void fp2_add(bls_fp2 *r, const bls_fp2 *a, const bls_fp2 *b) {
	fp_add(r->c0, a->c0, b->c0);
	fp_add(r->c1, a->c1, b->c1);
}

static void fp2_sub(bls_fp2 *r, const bls_fp2 *a, const bls_fp2 *b) {
	fp_sub(r->c0, a->c0, b->c0);
	fp_sub(r->c1, a->c1, b->c1);
}

static void fp2_neg(bls_fp2 *r, const bls_fp2 *a) {
	fp_neg(r->c0, a->c0);
	fp_neg(r->c1, a->c1);
}

static void fp2_conj(bls_fp2 *r, const bls_fp2 *a) {
	fp_copy(r->c0, a->c0);
	fp_neg(r->c1, a->c1);
}

static void fp2_mul(struct _bls_ws *ws, bls_fp2 *r, const bls_fp2 *a, const bls_fp2 *b) {
	bls_fp t0, t1, t2, t3;

	fp_mul(ws, t0, a->c0, b->c0);
	fp_mul(ws, t1, a->c1, b->c1);
	fp_mul(ws, t2, a->c0, b->c1);
	fp_mul(ws, t3, a->c1, b->c0);
	fp_sub(r->c0, t0, t1);
	fp_add(r->c1, t2, t3);
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(t2, sizeof(t2));
	mp_crypto_wipe(t3, sizeof(t3));
}

static void fp2_sqr(struct _bls_ws *ws, bls_fp2 *r, const bls_fp2 *a) {
	bls_fp t0, t1, t2;

	fp_add(t0, a->c0, a->c1);
	fp_sub(t1, a->c0, a->c1);
	fp_add(t2, a->c0, a->c0);
	fp_mul(ws, r->c0, t0, t1);
	fp_mul(ws, r->c1, t2, a->c1);
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(t2, sizeof(t2));
}

static void fp2_mul_fp(struct _bls_ws *ws, bls_fp2 *r, const bls_fp2 *a, const uint32_t *b) {
	fp_mul(ws, r->c0, a->c0, b);
	fp_mul(ws, r->c1, a->c1, b);
}

/* (a + bu) * (1 + u) = (a - b) + (a + b)u */
static void fp2_mul_xi(bls_fp2 *r, const bls_fp2 *a) {
	bls_fp t0, t1;

	fp_sub(t0, a->c0, a->c1);
	fp_add(t1, a->c0, a->c1);
	fp_copy(r->c0, t0);
	fp_copy(r->c1, t1);
}

static int fp2_inv(struct _bls_ws *ws, bls_fp2 *r, const bls_fp2 *a) {
	bls_fp t0, t1, n;
	int ok;

	fp_sqr(ws, t0, a->c0);
	fp_sqr(ws, t1, a->c1);
	fp_add(n, t0, t1);
	ok = fp_inv(t0, n);
	if(ok) {
		fp_mul(ws, r->c0, a->c0, t0);
		fp_neg(t1, a->c1);
		fp_mul(ws, r->c1, t1, t0);
	}
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(n, sizeof(n));
	return(ok);
}

static void fp2_pow(struct _bls_ws *ws, bls_fp2 *r, const bls_fp2 *a, const uint32_t *e) {
	bls_fp2 acc, base;
	int i, b;

	fp2_one(&acc);
	fp2_copy(&base, a);
	for(i = 0; i < BLS_N * 32; i++) {
		b = (int)((e[i >> 5] >> (i & 31)) & 1u);
		if(b)
			fp2_mul(ws, &acc, &acc, &base);
		fp2_sqr(ws, &base, &base);
	}
	fp2_copy(r, &acc);
	mp_crypto_wipe(&acc, sizeof(acc));
	mp_crypto_wipe(&base, sizeof(base));
}

static uint32_t fp2_lex_largest(const bls_fp2 *a) {
	uint32_t c1z = fp_is_zero(a->c1);
	uint32_t c1l = fp_lex_largest(a->c1);
	uint32_t c0l = fp_lex_largest(a->c0);

	return(c1l | (c1z & c0l));
}

/* Algorithm 9, eprint 2012/685, constant-time form of zkcrypto Fp2::sqrt. */
static int fp2_sqrt(struct _bls_ws *ws, bls_fp2 *r, const bls_fp2 *a) {
	bls_fp2 a1, alpha, x0, t, out, chk, neg1;
	uint32_t z, is_neg1, ok;

	z = fp2_is_zero(a);
	fp2_pow(ws, &a1, a, _p_minus3_4);
	fp2_sqr(ws, &alpha, &a1);
	fp2_mul(ws, &alpha, &alpha, a);
	fp2_mul(ws, &x0, &a1, a);
	fp2_one(&neg1);
	fp2_neg(&neg1, &neg1);
	is_neg1 = fp2_eq(&alpha, &neg1);
	fp_neg(out.c0, x0.c1);
	fp_copy(out.c1, x0.c0);
	{
		bls_fp2 one;

		fp2_one(&one);
		fp2_add(&t, &alpha, &one);
	}
	fp2_pow(ws, &t, &t, _p_minus1_2);
	fp2_mul(ws, &t, &t, &x0);
	fp2_cmov(&out, &t, is_neg1 ^ 1u);
	fp2_sqr(ws, &chk, &out);
	ok = fp2_eq(&chk, a) | z;
	fp2_cmov(r, &out, ok);
	fp2_zero(&t);
	fp2_cmov(r, &t, z);
	mp_crypto_wipe(&a1, sizeof(a1));
	mp_crypto_wipe(&alpha, sizeof(alpha));
	mp_crypto_wipe(&x0, sizeof(x0));
	mp_crypto_wipe(&t, sizeof(t));
	mp_crypto_wipe(&out, sizeof(out));
	mp_crypto_wipe(&chk, sizeof(chk));
	return((int)ok);
}

static void fp6_copy(bls_fp6 *d, const bls_fp6 *s) {
	fp2_copy(&d->c0, &s->c0);
	fp2_copy(&d->c1, &s->c1);
	fp2_copy(&d->c2, &s->c2);
}

static void fp6_zero(bls_fp6 *a) {
	fp2_zero(&a->c0);
	fp2_zero(&a->c1);
	fp2_zero(&a->c2);
}

static void fp6_one(bls_fp6 *a) {
	fp2_one(&a->c0);
	fp2_zero(&a->c1);
	fp2_zero(&a->c2);
}

static void fp6_add(bls_fp6 *r, const bls_fp6 *a, const bls_fp6 *b) {
	fp2_add(&r->c0, &a->c0, &b->c0);
	fp2_add(&r->c1, &a->c1, &b->c1);
	fp2_add(&r->c2, &a->c2, &b->c2);
}

static void fp6_sub(bls_fp6 *r, const bls_fp6 *a, const bls_fp6 *b) {
	fp2_sub(&r->c0, &a->c0, &b->c0);
	fp2_sub(&r->c1, &a->c1, &b->c1);
	fp2_sub(&r->c2, &a->c2, &b->c2);
}

static void fp6_neg(bls_fp6 *r, const bls_fp6 *a) {
	fp2_neg(&r->c0, &a->c0);
	fp2_neg(&r->c1, &a->c1);
	fp2_neg(&r->c2, &a->c2);
}

static void fp6_mul_nr(bls_fp6 *r, const bls_fp6 *a) {
	bls_fp2 t;

	fp2_mul_xi(&t, &a->c2);
	fp2_copy(&r->c2, &a->c1);
	fp2_copy(&r->c1, &a->c0);
	fp2_copy(&r->c0, &t);
}

static void fp6_mul(struct _bls_ws *ws, bls_fp6 *r, const bls_fp6 *a, const bls_fp6 *b) {
	bls_fp2 t0, t1, t2, t3, t4, t5, s0, s1;

	fp2_mul(ws, &t0, &a->c0, &b->c0);
	fp2_mul(ws, &t1, &a->c1, &b->c1);
	fp2_mul(ws, &t2, &a->c2, &b->c2);
	fp2_add(&s0, &a->c1, &a->c2);
	fp2_add(&s1, &b->c1, &b->c2);
	fp2_mul(ws, &t3, &s0, &s1);
	fp2_sub(&t3, &t3, &t1);
	fp2_sub(&t3, &t3, &t2);
	fp2_mul_xi(&t3, &t3);
	fp2_add(&t3, &t3, &t0);
	fp2_add(&s0, &a->c0, &a->c1);
	fp2_add(&s1, &b->c0, &b->c1);
	fp2_mul(ws, &t4, &s0, &s1);
	fp2_sub(&t4, &t4, &t0);
	fp2_sub(&t4, &t4, &t1);
	fp2_mul_xi(&t5, &t2);
	fp2_add(&t4, &t4, &t5);
	fp2_add(&s0, &a->c0, &a->c2);
	fp2_add(&s1, &b->c0, &b->c2);
	fp2_mul(ws, &t5, &s0, &s1);
	fp2_sub(&t5, &t5, &t0);
	fp2_sub(&t5, &t5, &t2);
	fp2_add(&t5, &t5, &t1);
	fp2_copy(&r->c0, &t3);
	fp2_copy(&r->c1, &t4);
	fp2_copy(&r->c2, &t5);
}

static void fp6_sqr(struct _bls_ws *ws, bls_fp6 *r, const bls_fp6 *a) {
	bls_fp2 s0, s1, s2, s3, s4, t;

	fp2_sqr(ws, &s0, &a->c0);
	fp2_mul(ws, &t, &a->c0, &a->c1);
	fp2_add(&s1, &t, &t);
	fp2_sub(&t, &a->c0, &a->c1);
	fp2_add(&t, &t, &a->c2);
	fp2_sqr(ws, &s2, &t);
	fp2_mul(ws, &t, &a->c1, &a->c2);
	fp2_add(&s3, &t, &t);
	fp2_sqr(ws, &s4, &a->c2);
	fp2_mul_xi(&t, &s3);
	fp2_add(&r->c0, &t, &s0);
	fp2_mul_xi(&t, &s4);
	fp2_add(&r->c1, &t, &s1);
	fp2_add(&t, &s1, &s2);
	fp2_add(&t, &t, &s3);
	fp2_sub(&t, &t, &s0);
	fp2_sub(&r->c2, &t, &s4);
}

static void fp6_frob(struct _bls_ws *ws, bls_fp6 *r, const bls_fp6 *a) {
	bls_fp2 t, c;

	fp2_conj(&r->c0, &a->c0);
	fp2_conj(&t, &a->c1);
	fp_zero(c.c0);
	fp_copy(c.c1, _fp6_frob_c1_c1);
	fp2_mul(ws, &r->c1, &t, &c);
	fp2_conj(&t, &a->c2);
	fp_copy(c.c0, _fp6_frob_c2_c0);
	fp_zero(c.c1);
	fp2_mul(ws, &r->c2, &t, &c);
}

static int fp6_inv(struct _bls_ws *ws, bls_fp6 *r, const bls_fp6 *a) {
	bls_fp2 c0, c1, c2, t, t2;
	int ok;

	fp2_mul(ws, &t, &a->c1, &a->c2);
	fp2_mul_xi(&t, &t);
	fp2_sqr(ws, &c0, &a->c0);
	fp2_sub(&c0, &c0, &t);
	fp2_sqr(ws, &t, &a->c2);
	fp2_mul_xi(&t, &t);
	fp2_mul(ws, &t2, &a->c0, &a->c1);
	fp2_sub(&c1, &t, &t2);
	fp2_sqr(ws, &c2, &a->c1);
	fp2_mul(ws, &t, &a->c0, &a->c2);
	fp2_sub(&c2, &c2, &t);
	fp2_mul(ws, &t, &a->c1, &c2);
	fp2_mul(ws, &t2, &a->c2, &c1);
	fp2_add(&t, &t, &t2);
	fp2_mul_xi(&t, &t);
	fp2_mul(ws, &t2, &a->c0, &c0);
	fp2_add(&t, &t, &t2);
	ok = fp2_inv(ws, &t, &t);
	if(ok) {
		fp2_mul(ws, &r->c0, &t, &c0);
		fp2_mul(ws, &r->c1, &t, &c1);
		fp2_mul(ws, &r->c2, &t, &c2);
	}
	return(ok);
}

static void fp12_copy(bls_fp12 *d, const bls_fp12 *s) {
	fp6_copy(&d->c0, &s->c0);
	fp6_copy(&d->c1, &s->c1);
}

static void fp12_zero(bls_fp12 *a) {
	fp6_zero(&a->c0);
	fp6_zero(&a->c1);
}

static void fp12_one(bls_fp12 *a) {
	fp6_one(&a->c0);
	fp6_zero(&a->c1);
}

static uint32_t fp12_is_zero(const bls_fp12 *a) {
	return(fp2_is_zero(&a->c0.c0) & fp2_is_zero(&a->c0.c1) & fp2_is_zero(&a->c0.c2)
		& fp2_is_zero(&a->c1.c0) & fp2_is_zero(&a->c1.c1) & fp2_is_zero(&a->c1.c2));
}

static void fp12_conj(bls_fp12 *r, const bls_fp12 *a) {
	fp6_copy(&r->c0, &a->c0);
	fp6_neg(&r->c1, &a->c1);
}

static void fp12_mul(struct _bls_ws *ws, bls_fp12 *r, const bls_fp12 *a, const bls_fp12 *b) {
	bls_fp6 aa, bb, o, c1, t;

	fp6_mul(ws, &aa, &a->c0, &b->c0);
	fp6_mul(ws, &bb, &a->c1, &b->c1);
	fp6_add(&o, &b->c0, &b->c1);
	fp6_add(&c1, &a->c1, &a->c0);
	fp6_mul(ws, &c1, &c1, &o);
	fp6_sub(&c1, &c1, &aa);
	fp6_sub(&c1, &c1, &bb);
	fp6_mul_nr(&t, &bb);
	fp6_add(&r->c0, &t, &aa);
	fp6_copy(&r->c1, &c1);
}

static void fp12_sqr(struct _bls_ws *ws, bls_fp12 *r, const bls_fp12 *a) {
	bls_fp6 ab, c0c1, t, c0, c1;

	fp6_mul(ws, &ab, &a->c0, &a->c1);
	fp6_add(&c0c1, &a->c0, &a->c1);
	fp6_mul_nr(&t, &a->c1);
	fp6_add(&t, &t, &a->c0);
	fp6_mul(ws, &c0, &t, &c0c1);
	fp6_sub(&c0, &c0, &ab);
	fp6_add(&c1, &ab, &ab);
	fp6_mul_nr(&t, &ab);
	fp6_sub(&c0, &c0, &t);
	fp6_copy(&r->c0, &c0);
	fp6_copy(&r->c1, &c1);
}

static void fp12_frob(struct _bls_ws *ws, bls_fp12 *r, const bls_fp12 *a) {
	bls_fp6 t;
	bls_fp2 c;

	fp6_frob(ws, &r->c0, &a->c0);
	fp6_frob(ws, &t, &a->c1);
	fp_copy(c.c0, _fp12_frob_c0);
	fp_copy(c.c1, _fp12_frob_c1);
	fp2_mul(ws, &t.c0, &t.c0, &c);
	fp2_mul(ws, &t.c1, &t.c1, &c);
	fp2_mul(ws, &t.c2, &t.c2, &c);
	fp6_copy(&r->c1, &t);
}

static void fp12_frob2(struct _bls_ws *ws, bls_fp12 *r, const bls_fp12 *a) {
	bls_fp gamma, delta, ng, nd;
	bls_fp2 t;

	fp_copy(gamma, _beta);
	fp_one(delta);
	fp_add(delta, gamma, delta);
	fp_neg(ng, gamma);
	fp_neg(nd, delta);
	fp2_copy(&r->c0.c0, &a->c0.c0);
	fp2_mul_fp(ws, &r->c0.c1, &a->c0.c1, gamma);
	fp2_mul_fp(ws, &r->c0.c2, &a->c0.c2, nd);
	fp2_mul_fp(ws, &r->c1.c0, &a->c1.c0, delta);
	fp2_neg(&r->c1.c1, &a->c1.c1);
	fp2_mul_fp(ws, &t, &a->c1.c2, ng);
	fp2_copy(&r->c1.c2, &t);
}

static int fp12_inv(struct _bls_ws *ws, bls_fp12 *r, const bls_fp12 *a) {
	bls_fp6 t, t2;
	int ok;

	fp6_sqr(ws, &t, &a->c0);
	fp6_sqr(ws, &t2, &a->c1);
	fp6_mul_nr(&t2, &t2);
	fp6_sub(&t, &t, &t2);
	ok = fp6_inv(ws, &t, &t);
	if(ok) {
		fp6_mul(ws, &r->c0, &a->c0, &t);
		fp6_neg(&t2, &a->c1);
		fp6_mul(ws, &r->c1, &t2, &t);
	}
	return(ok);
}

static void fp4_square(struct _bls_ws *ws, bls_fp2 *c0, bls_fp2 *c1, const bls_fp2 *a, const bls_fp2 *b) {
	bls_fp2 t0, t1, t2;

	fp2_sqr(ws, &t0, a);
	fp2_sqr(ws, &t1, b);
	fp2_mul_xi(&t2, &t1);
	fp2_add(c0, &t2, &t0);
	fp2_add(&t2, a, b);
	fp2_sqr(ws, &t2, &t2);
	fp2_sub(&t2, &t2, &t0);
	fp2_sub(c1, &t2, &t1);
}

static void cyclotomic_square(struct _bls_ws *ws, bls_fp12 *r, const bls_fp12 *f) {
	bls_fp2 z0, z1, z2, z3, z4, z5, t0, t1, t2, t3;

	fp2_copy(&z0, &f->c0.c0);
	fp2_copy(&z4, &f->c0.c1);
	fp2_copy(&z3, &f->c0.c2);
	fp2_copy(&z2, &f->c1.c0);
	fp2_copy(&z1, &f->c1.c1);
	fp2_copy(&z5, &f->c1.c2);
	fp4_square(ws, &t0, &t1, &z0, &z1);
	fp2_sub(&z0, &t0, &z0);
	fp2_add(&z0, &z0, &z0);
	fp2_add(&z0, &z0, &t0);
	fp2_add(&z1, &t1, &z1);
	fp2_add(&z1, &z1, &z1);
	fp2_add(&z1, &z1, &t1);
	fp4_square(ws, &t0, &t1, &z2, &z3);
	fp4_square(ws, &t2, &t3, &z4, &z5);
	fp2_sub(&z4, &t0, &z4);
	fp2_add(&z4, &z4, &z4);
	fp2_add(&z4, &z4, &t0);
	fp2_add(&z5, &t1, &z5);
	fp2_add(&z5, &z5, &z5);
	fp2_add(&z5, &z5, &t1);
	fp2_mul_xi(&t0, &t3);
	fp2_add(&z2, &t0, &z2);
	fp2_add(&z2, &z2, &z2);
	fp2_add(&z2, &z2, &t0);
	fp2_sub(&z3, &t2, &z3);
	fp2_add(&z3, &z3, &z3);
	fp2_add(&z3, &z3, &t2);
	fp2_copy(&r->c0.c0, &z0);
	fp2_copy(&r->c0.c1, &z4);
	fp2_copy(&r->c0.c2, &z3);
	fp2_copy(&r->c1.c0, &z2);
	fp2_copy(&r->c1.c1, &z1);
	fp2_copy(&r->c1.c2, &z5);
}

/* λ3 = (x - 1)^2 / 3, 126 bits, big-endian. Hard-part base exponent. */
static const uint8_t _lambda3[16] = {
	0x39, 0x6c, 0x8c, 0x00, 0x55, 0x55, 0xe1, 0x56,
	0x8c, 0x00, 0xaa, 0xab, 0x00, 0x00, 0xaa, 0xab,
};

static void cyclotomic_pow_be(struct _bls_ws *ws, bls_fp12 *r, const bls_fp12 *f, const uint8_t *exp, unsigned int nbytes) {
	bls_fp12 tmp;
	uint32_t found = 0;
	unsigned int i;

	fp12_one(&tmp);
	for(i = 0; i < nbytes * 8; i++) {
		uint32_t bit = (uint32_t)((exp[i >> 3] >> (7 - (i & 7))) & 1u);

		if(found)
			cyclotomic_square(ws, &tmp, &tmp);
		else
			found = bit;
		if(bit)
			fp12_mul(ws, &tmp, &tmp, f);
	}
	fp12_copy(r, &tmp);
	mp_crypto_wipe(&tmp, sizeof(tmp));
}

static void cyclotomic_exp(struct _bls_ws *ws, bls_fp12 *r, const bls_fp12 *f) {
	bls_fp12 tmp;
	uint32_t found = 0;
	int i;

	fp12_one(&tmp);
	for(i = 63; i >= 0; i--) {
		uint32_t bit = (uint32_t)((BLS_X64 >> i) & 1u);

		if(found)
			cyclotomic_square(ws, &tmp, &tmp);
		else
			found = bit;
		if(bit)
			fp12_mul(ws, &tmp, &tmp, f);
	}
	fp12_conj(r, &tmp);
	mp_crypto_wipe(&tmp, sizeof(tmp));
}

static int final_exp(struct _bls_ws *ws, bls_fp12 *r, const bls_fp12 *f) {
	bls_fp12 inv, unitary, t2, y, y1, y2, t;

	if(fp12_is_zero(f) || !fp12_inv(ws, &inv, f))
		return(0);
	/* Easy part: f^((p^6-1)(p^2+1)). */
	fp12_conj(&unitary, f);
	fp12_mul(ws, &unitary, &unitary, &inv);
	fp12_frob2(ws, &t, &unitary);
	fp12_mul(ws, &t2, &t, &unitary);
	/* Hard part: m^((p^4-p^2+1)/r) = m * y2, with
	 * (p^4-p^2+1)/r = λ3 (p+x)(p^2+x^2-1) + 1 and x negative. */
	cyclotomic_pow_be(ws, &y, &t2, _lambda3, 16);
	fp12_frob(ws, &t, &y);
	cyclotomic_exp(ws, &y1, &y);
	fp12_mul(ws, &y1, &t, &y1);
	fp12_frob2(ws, &y2, &y1);
	cyclotomic_exp(ws, &t, &y1);
	cyclotomic_exp(ws, &t, &t);
	fp12_mul(ws, &y2, &y2, &t);
	fp12_conj(&t, &y1);
	fp12_mul(ws, &y2, &y2, &t);
	fp12_mul(ws, r, &t2, &y2);
	mp_crypto_wipe(&inv, sizeof(inv));
	mp_crypto_wipe(&unitary, sizeof(unitary));
	mp_crypto_wipe(&t2, sizeof(t2));
	mp_crypto_wipe(&y, sizeof(y));
	mp_crypto_wipe(&y1, sizeof(y1));
	mp_crypto_wipe(&y2, sizeof(y2));
	mp_crypto_wipe(&t, sizeof(t));
	return(1);
}

static void g1_inf(bls_g1 *p) {
	memset(p, 0, sizeof(*p));
	p->inf = 1;
}

static void g1_set(bls_g1 *p, const uint32_t *x, const uint32_t *y) {
	memset(p, 0, sizeof(*p));
	fp_copy(p->x, x);
	fp_copy(p->y, y);
	fp_one(p->z);
}

static void g1_cmov(bls_g1 *d, const bls_g1 *s, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);

	fp_cmov(d->x, s->x, bit);
	fp_cmov(d->y, s->y, bit);
	fp_cmov(d->z, s->z, bit);
	d->inf = mp_ct_select(mask, s->inf, d->inf);
}

static void g1_dbl(struct _bls_ws *ws, bls_g1 *r, const bls_g1 *p) {
	bls_g1 src = *p;
	bls_fp t0, t1, t2, t3, t4;

	fp_sqr(ws, t0, src.x);
	fp_sqr(ws, t1, src.y);
	fp_mul(ws, t2, src.x, t1);
	fp_add(t2, t2, t2);
	fp_add(t2, t2, t2);
	fp_add(t3, t0, t0);
	fp_add(t0, t3, t0);
	fp_sqr(ws, t4, t0);
	fp_sub(r->x, t4, t2);
	fp_sub(r->x, r->x, t2);
	fp_sub(t2, t2, r->x);
	fp_mul(ws, t2, t0, t2);
	fp_sqr(ws, t1, t1);
	fp_add(t1, t1, t1);
	fp_add(t1, t1, t1);
	fp_add(t1, t1, t1);
	fp_sub(r->y, t2, t1);
	fp_mul(ws, r->z, src.y, src.z);
	fp_add(r->z, r->z, r->z);
	r->inf = src.inf;
	mp_crypto_wipe(&src, sizeof(src));
}

static void g1_add_jj(struct _bls_ws *ws, bls_g1 *r, const bls_g1 *p, const bls_g1 *q) {
	bls_g1 src = *p, qq = *q, add, dbl, inf;
	bls_fp z1z1, z2z2, u1, u2, s1, s2, h, i, j, rr, v;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero, qzero;

	fp_sqr(ws, z1z1, src.z);
	fp_sqr(ws, z2z2, qq.z);
	fp_mul(ws, u1, src.x, z2z2);
	fp_mul(ws, u2, qq.x, z1z1);
	fp_mul(ws, s1, qq.z, z2z2);
	fp_mul(ws, s1, src.y, s1);
	fp_mul(ws, s2, src.z, z1z1);
	fp_mul(ws, s2, qq.y, s2);
	fp_sub(h, u2, u1);
	fp_sub(rr, s2, s1);
	hzero = fp_is_zero(h);
	rzero = fp_is_zero(rr);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;
	qzero = qq.inf & 1u;
	fp_add(i, h, h);
	fp_sqr(ws, i, i);
	fp_mul(ws, j, h, i);
	fp_mul(ws, v, u1, i);
	fp_add(rr, rr, rr);
	fp_sqr(ws, add.x, rr);
	fp_sub(add.x, add.x, j);
	fp_sub(add.x, add.x, v);
	fp_sub(add.x, add.x, v);
	fp_sub(v, v, add.x);
	fp_mul(ws, v, rr, v);
	fp_mul(ws, s1, s1, j);
	fp_add(s1, s1, s1);
	fp_sub(add.y, v, s1);
	fp_add(add.z, src.z, qq.z);
	fp_sqr(ws, add.z, add.z);
	fp_sub(add.z, add.z, z1z1);
	fp_sub(add.z, add.z, z2z2);
	fp_mul(ws, add.z, add.z, h);
	add.inf = 0;
	g1_dbl(ws, &dbl, &src);
	g1_inf(&inf);
	g1_cmov(&add, &inf, inv_case);
	g1_cmov(&add, &dbl, dbl_case);
	g1_cmov(&add, &qq, pzero);
	g1_cmov(&add, &src, qzero);
	*r = add;
	mp_crypto_wipe(&src, sizeof(src));
	mp_crypto_wipe(&qq, sizeof(qq));
	mp_crypto_wipe(&add, sizeof(add));
	mp_crypto_wipe(&dbl, sizeof(dbl));
}

static int g1_affine(struct _bls_ws *ws, uint32_t *x, uint32_t *y, const bls_g1 *p) {
	bls_fp zi, zuse, one;
	uint32_t inf, bad;

	/* Identity substitutes Z = 1 so inversion always runs. The caller encodes infinity. */
	inf = (p->inf & 1u) | fp_is_zero(p->z);
	bad = 0;
	fp_one(one);
	fp_copy(zuse, p->z);
	fp_cmov(zuse, one, inf);
	if(!fp_inv(zi, zuse))
		bad = 1;
	fp_sqr(ws, one, zi);
	fp_mul(ws, x, p->x, one);
	fp_mul(ws, one, one, zi);
	fp_mul(ws, y, p->y, one);
	mp_crypto_wipe(zi, sizeof(zi));
	mp_crypto_wipe(zuse, sizeof(zuse));
	return((int)mp_ct_public(bad ^ 1u));
}

static uint32_t g1_on_curve(struct _bls_ws *ws, const uint32_t *x, const uint32_t *y) {
	bls_fp t0, t1, four;

	fp_sqr(ws, t0, y);
	fp_sqr(ws, t1, x);
	fp_mul(ws, t1, t1, x);
	fp_zero(four);
	four[0] = 4;
	fp_add(t1, t1, four);
	return(fp_eq(t0, t1));
}

static void g2_inf(bls_g2 *p) {
	memset(p, 0, sizeof(*p));
	p->inf = 1;
}

static void g2_set(bls_g2 *p, const bls_fp2 *x, const bls_fp2 *y) {
	memset(p, 0, sizeof(*p));
	fp2_copy(&p->x, x);
	fp2_copy(&p->y, y);
	fp2_one(&p->z);
}

static void g2_cmov(bls_g2 *d, const bls_g2 *s, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);

	fp2_cmov(&d->x, &s->x, bit);
	fp2_cmov(&d->y, &s->y, bit);
	fp2_cmov(&d->z, &s->z, bit);
	d->inf = mp_ct_select(mask, s->inf, d->inf);
}

static void g2_dbl(struct _bls_ws *ws, bls_g2 *r, const bls_g2 *p) {
	bls_g2 src = *p;
	bls_fp2 t0, t1, t2, t3, t4;

	fp2_sqr(ws, &t0, &src.x);
	fp2_sqr(ws, &t1, &src.y);
	fp2_mul(ws, &t2, &src.x, &t1);
	fp2_add(&t2, &t2, &t2);
	fp2_add(&t2, &t2, &t2);
	fp2_add(&t3, &t0, &t0);
	fp2_add(&t0, &t3, &t0);
	fp2_sqr(ws, &t4, &t0);
	fp2_sub(&r->x, &t4, &t2);
	fp2_sub(&r->x, &r->x, &t2);
	fp2_sub(&t2, &t2, &r->x);
	fp2_mul(ws, &t2, &t0, &t2);
	fp2_sqr(ws, &t1, &t1);
	fp2_add(&t1, &t1, &t1);
	fp2_add(&t1, &t1, &t1);
	fp2_add(&t1, &t1, &t1);
	fp2_sub(&r->y, &t2, &t1);
	fp2_mul(ws, &r->z, &src.y, &src.z);
	fp2_add(&r->z, &r->z, &r->z);
	r->inf = src.inf;
	mp_crypto_wipe(&src, sizeof(src));
}

static void g2_add_jj(struct _bls_ws *ws, bls_g2 *r, const bls_g2 *p, const bls_g2 *q) {
	bls_g2 src = *p, qq = *q, add, dbl, inf;
	bls_fp2 z1z1, z2z2, u1, u2, s1, s2, h, i, j, rr, v;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero, qzero;

	fp2_sqr(ws, &z1z1, &src.z);
	fp2_sqr(ws, &z2z2, &qq.z);
	fp2_mul(ws, &u1, &src.x, &z2z2);
	fp2_mul(ws, &u2, &qq.x, &z1z1);
	fp2_mul(ws, &s1, &qq.z, &z2z2);
	fp2_mul(ws, &s1, &src.y, &s1);
	fp2_mul(ws, &s2, &src.z, &z1z1);
	fp2_mul(ws, &s2, &qq.y, &s2);
	fp2_sub(&h, &u2, &u1);
	fp2_sub(&rr, &s2, &s1);
	hzero = fp2_is_zero(&h);
	rzero = fp2_is_zero(&rr);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;
	qzero = qq.inf & 1u;
	fp2_add(&i, &h, &h);
	fp2_sqr(ws, &i, &i);
	fp2_mul(ws, &j, &h, &i);
	fp2_mul(ws, &v, &u1, &i);
	fp2_add(&rr, &rr, &rr);
	fp2_sqr(ws, &add.x, &rr);
	fp2_sub(&add.x, &add.x, &j);
	fp2_sub(&add.x, &add.x, &v);
	fp2_sub(&add.x, &add.x, &v);
	fp2_sub(&v, &v, &add.x);
	fp2_mul(ws, &v, &rr, &v);
	fp2_mul(ws, &s1, &s1, &j);
	fp2_add(&s1, &s1, &s1);
	fp2_sub(&add.y, &v, &s1);
	fp2_add(&add.z, &src.z, &qq.z);
	fp2_sqr(ws, &add.z, &add.z);
	fp2_sub(&add.z, &add.z, &z1z1);
	fp2_sub(&add.z, &add.z, &z2z2);
	fp2_mul(ws, &add.z, &add.z, &h);
	add.inf = 0;
	g2_dbl(ws, &dbl, &src);
	g2_inf(&inf);
	g2_cmov(&add, &inf, inv_case);
	g2_cmov(&add, &dbl, dbl_case);
	g2_cmov(&add, &qq, pzero);
	g2_cmov(&add, &src, qzero);
	*r = add;
	mp_crypto_wipe(&src, sizeof(src));
	mp_crypto_wipe(&qq, sizeof(qq));
	mp_crypto_wipe(&add, sizeof(add));
	mp_crypto_wipe(&dbl, sizeof(dbl));
}

static int g2_affine(struct _bls_ws *ws, bls_fp2 *x, bls_fp2 *y, const bls_g2 *p) {
	bls_fp2 zi, zuse, one;
	uint32_t inf, bad;

	inf = (p->inf & 1u) | fp2_is_zero(&p->z);
	bad = 0;
	fp2_one(&one);
	fp2_copy(&zuse, &p->z);
	fp2_cmov(&zuse, &one, inf);
	if(!fp2_inv(ws, &zi, &zuse))
		bad = 1;
	fp2_sqr(ws, &one, &zi);
	fp2_mul(ws, x, &p->x, &one);
	fp2_mul(ws, &one, &one, &zi);
	fp2_mul(ws, y, &p->y, &one);
	mp_crypto_wipe(&zi, sizeof(zi));
	mp_crypto_wipe(&zuse, sizeof(zuse));
	return((int)mp_ct_public(bad ^ 1u));
}

static uint32_t g2_on_curve(struct _bls_ws *ws, const bls_fp2 *x, const bls_fp2 *y) {
	bls_fp2 t0, t1, b;

	fp2_sqr(ws, &t0, y);
	fp2_sqr(ws, &t1, x);
	fp2_mul(ws, &t1, &t1, x);
	fp_zero(b.c0);
	fp_zero(b.c1);
	b.c0[0] = 4;
	b.c1[0] = 4;
	fp2_add(&t1, &t1, &b);
	return(fp2_eq(&t0, &t1));
}

static void g1_ladder(struct _bls_ws *ws, bls_g1 *r, const uint8_t *be, int nbits, const bls_g1 *base) {
	int i;

	g1_inf(&ws->r1);
	for(i = 0; i < nbits; i++) {
		uint32_t bit = (be[i >> 3] >> (7 - (i & 7))) & 1u;

		g1_dbl(ws, &ws->r1, &ws->r1);
		g1_add_jj(ws, &ws->t1, &ws->r1, base);
		g1_cmov(&ws->r1, &ws->t1, bit);
		MP_CRYPTO_MASK_PROBE(ws->r1.x[0]);
	}
	*r = ws->r1;
}

static void g2_ladder(struct _bls_ws *ws, bls_g2 *r, const uint8_t *be, int nbits, const bls_g2 *base) {
	int i;

	g2_inf(&ws->r2);
	for(i = 0; i < nbits; i++) {
		uint32_t bit = (be[i >> 3] >> (7 - (i & 7))) & 1u;

		g2_dbl(ws, &ws->r2, &ws->r2);
		g2_add_jj(ws, &ws->t2, &ws->r2, base);
		g2_cmov(&ws->r2, &ws->t2, bit);
		MP_CRYPTO_MASK_PROBE(ws->r2.x.c0[0]);
	}
	*r = ws->r2;
}

static int scalar_ok(const uint8_t *k, uint32_t *out) {
	uint32_t sc[BLS_SN];
	uint32_t tmp[BLS_SN];
	uint32_t br;

	mp_crypto_bn_from_be(sc, BLS_SN, k, 32);
	br = mp_crypto_bn_sub(tmp, sc, _r, BLS_SN);
	mp_crypto_bn_copy(out, sc, BLS_SN);
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_wipe(tmp, sizeof(tmp));
	/* Rejection of a scalar outside 0..r-1 is the API result. */
	return((int)mp_ct_public(br));
}

static int g1_decode_raw(struct _bls_ws *ws, const uint8_t *in, unsigned int len, bls_g1 *p, uint32_t *x, uint32_t *y) {
	uint8_t buf[96];
	uint32_t flags, compressed, inf, sign, bad;
	bls_fp yy, rhs, ny;

	if(!in || (len != 48 && len != 96))
		return(0);
	memcpy(buf, in, len);
	flags = buf[0];
	compressed = (flags >> 7) & 1u;
	inf = (flags >> 6) & 1u;
	sign = (flags >> 5) & 1u;
	bad = compressed ^ (len == 48);
	buf[0] &= 0x1f;
	if(len == 48) {
		mp_crypto_bn_from_be(x, BLS_N, buf, 48);
		bad |= fp_below_p(x) ^ 1u;
		if(inf) {
			uint32_t i, nz = buf[0];

			for(i = 1; i < 48; i++)
				nz |= buf[i];
			bad |= sign | mp_ct_neq(nz, 0);
			g1_inf(p);
			fp_zero(y);
		}
		else {
			fp_sqr(ws, rhs, x);
			fp_mul(ws, rhs, rhs, x);
			fp_zero(yy);
			yy[0] = 4;
			fp_add(rhs, rhs, yy);
			if(!fp_sqrt(ws, yy, rhs))
				bad = 1;
			fp_neg(ny, yy);
			fp_cmov(yy, ny, fp_lex_largest(yy) ^ sign);
			fp_copy(y, yy);
			g1_set(p, x, y);
			bad |= g1_on_curve(ws, x, y) ^ 1u;
		}
	}
	else {
		mp_crypto_bn_from_be(x, BLS_N, buf, 48);
		mp_crypto_bn_from_be(y, BLS_N, buf + 48, 48);
		bad |= (fp_below_p(x) ^ 1u) | (fp_below_p(y) ^ 1u) | sign | compressed;
		if(inf) {
			uint32_t i, nz = buf[0];

			for(i = 1; i < 96; i++)
				nz |= buf[i];
			bad |= mp_ct_neq(nz, 0);
			g1_inf(p);
		}
		else {
			bad |= g1_on_curve(ws, x, y) ^ 1u;
			g1_set(p, x, y);
		}
	}
	mp_crypto_wipe(buf, sizeof(buf));
	mp_crypto_wipe(yy, sizeof(yy));
	mp_crypto_wipe(rhs, sizeof(rhs));
	mp_crypto_wipe(ny, sizeof(ny));
	return(bad == 0);
}

static int g2_decode_raw(struct _bls_ws *ws, const uint8_t *in, unsigned int len, bls_g2 *p, bls_fp2 *x, bls_fp2 *y) {
	uint8_t buf[192];
	uint32_t flags, compressed, inf, sign, bad;
	bls_fp2 yy, rhs, ny, b;

	if(!in || (len != 96 && len != 192))
		return(0);
	memcpy(buf, in, len);
	flags = buf[0];
	compressed = (flags >> 7) & 1u;
	inf = (flags >> 6) & 1u;
	sign = (flags >> 5) & 1u;
	bad = compressed ^ (len == 96);
	buf[0] &= 0x1f;
	if(len == 96) {
		mp_crypto_bn_from_be(x->c1, BLS_N, buf, 48);
		mp_crypto_bn_from_be(x->c0, BLS_N, buf + 48, 48);
		bad |= (fp_below_p(x->c0) ^ 1u) | (fp_below_p(x->c1) ^ 1u);
		if(inf) {
			uint32_t i, nz = buf[0];

			for(i = 1; i < 96; i++)
				nz |= buf[i];
			bad |= sign | mp_ct_neq(nz, 0);
			g2_inf(p);
			fp2_zero(y);
		}
		else {
			fp2_sqr(ws, &rhs, x);
			fp2_mul(ws, &rhs, &rhs, x);
			fp2_zero(&b);
			b.c0[0] = 4;
			b.c1[0] = 4;
			fp2_add(&rhs, &rhs, &b);
			if(!fp2_sqrt(ws, &yy, &rhs))
				bad = 1;
			fp2_neg(&ny, &yy);
			fp2_cmov(&yy, &ny, fp2_lex_largest(&yy) ^ sign);
			fp2_copy(y, &yy);
			g2_set(p, x, y);
			bad |= g2_on_curve(ws, x, y) ^ 1u;
		}
	}
	else {
		mp_crypto_bn_from_be(x->c1, BLS_N, buf, 48);
		mp_crypto_bn_from_be(x->c0, BLS_N, buf + 48, 48);
		mp_crypto_bn_from_be(y->c1, BLS_N, buf + 96, 48);
		mp_crypto_bn_from_be(y->c0, BLS_N, buf + 144, 48);
		bad |= (fp_below_p(x->c0) ^ 1u) | (fp_below_p(x->c1) ^ 1u)
			| (fp_below_p(y->c0) ^ 1u) | (fp_below_p(y->c1) ^ 1u) | sign | compressed;
		if(inf) {
			uint32_t i, nz = buf[0];

			for(i = 1; i < 192; i++)
				nz |= buf[i];
			bad |= mp_ct_neq(nz, 0);
			g2_inf(p);
		}
		else {
			bad |= g2_on_curve(ws, x, y) ^ 1u;
			g2_set(p, x, y);
		}
	}
	mp_crypto_wipe(buf, sizeof(buf));
	return(bad == 0);
}

static void g1_encode_raw(uint8_t *out, unsigned int len, const uint32_t *x, const uint32_t *y, uint32_t inf) {
	uint8_t tmp[96];
	uint32_t mask = mp_ct_mask(inf & 1u);
	unsigned int i;
	uint8_t inf0 = (len == 48) ? 0xc0 : 0x40;

	memset(tmp, 0, len);
	if(x && y) {
		if(len == 48) {
			mp_crypto_bn_to_be(tmp, 48, x, BLS_N);
			tmp[0] |= 0x80;
			tmp[0] |= (uint8_t)(fp_lex_largest(y) << 5);
		}
		else {
			mp_crypto_bn_to_be(tmp, 48, x, BLS_N);
			mp_crypto_bn_to_be(tmp + 48, 48, y, BLS_N);
		}
	}
	for(i = 0; i < len; i++) {
		uint8_t ib = (i == 0) ? inf0 : 0;

		out[i] = (uint8_t)mp_ct_select(mask, ib, tmp[i]);
	}
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static void g2_encode_raw(uint8_t *out, unsigned int len, const bls_fp2 *x, const bls_fp2 *y, uint32_t inf) {
	uint8_t tmp[192];
	uint32_t mask = mp_ct_mask(inf & 1u);
	unsigned int i;
	uint8_t inf0 = (len == 96) ? 0xc0 : 0x40;

	memset(tmp, 0, len);
	if(x && y) {
		if(len == 96) {
			mp_crypto_bn_to_be(tmp, 48, x->c1, BLS_N);
			mp_crypto_bn_to_be(tmp + 48, 48, x->c0, BLS_N);
			tmp[0] |= 0x80;
			tmp[0] |= (uint8_t)(fp2_lex_largest(y) << 5);
		}
		else {
			mp_crypto_bn_to_be(tmp, 48, x->c1, BLS_N);
			mp_crypto_bn_to_be(tmp + 48, 48, x->c0, BLS_N);
			mp_crypto_bn_to_be(tmp + 96, 48, y->c1, BLS_N);
			mp_crypto_bn_to_be(tmp + 144, 48, y->c0, BLS_N);
		}
	}
	for(i = 0; i < len; i++) {
		uint8_t ib = (i == 0) ? inf0 : 0;

		out[i] = (uint8_t)mp_ct_select(mask, ib, tmp[i]);
	}
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static int g1_is_inf_jac(const bls_g1 *p) {
	return((int)((p->inf & 1u) | fp_is_zero(p->z)));
}

static int g2_is_inf_jac(const bls_g2 *p) {
	return((int)((p->inf & 1u) | fp2_is_zero(&p->z)));
}

static int g1_subgroup_pt(struct _bls_ws *ws, const bls_g1 *p) {
	uint8_t be[32];
	bls_g1 r;
	uint32_t sc[BLS_SN];
	int inf;

	if(p->inf)
		return(1);
	mp_crypto_bn_copy(sc, _r, BLS_SN);
	mp_crypto_bn_to_be(be, 32, sc, BLS_SN);
	g1_ladder(ws, &r, be, 256, p);
	inf = g1_is_inf_jac(&r);
	mp_crypto_wipe(be, sizeof(be));
	mp_crypto_wipe(&r, sizeof(r));
	return(inf);
}

static int g2_subgroup_pt(struct _bls_ws *ws, const bls_g2 *p) {
	uint8_t be[32];
	bls_g2 r;
	uint32_t sc[BLS_SN];
	int inf;

	if(p->inf)
		return(1);
	mp_crypto_bn_copy(sc, _r, BLS_SN);
	mp_crypto_bn_to_be(be, 32, sc, BLS_SN);
	g2_ladder(ws, &r, be, 256, p);
	inf = g2_is_inf_jac(&r);
	mp_crypto_wipe(be, sizeof(be));
	mp_crypto_wipe(&r, sizeof(r));
	return(inf);
}

/* Homogeneous G2 doubling, Algorithm 26 of eprint 2010/354. */
static void miller_dbl(struct _bls_ws *ws, bls_g2 *r, bls_fp2 *c0, bls_fp2 *c1, bls_fp2 *c2) {
	bls_fp2 tmp0, tmp1, tmp2, tmp3, tmp4, tmp5, tmp6, zsquared;

	fp2_sqr(ws, &tmp0, &r->x);
	fp2_sqr(ws, &tmp1, &r->y);
	fp2_sqr(ws, &tmp2, &tmp1);
	fp2_add(&tmp3, &tmp1, &r->x);
	fp2_sqr(ws, &tmp3, &tmp3);
	fp2_sub(&tmp3, &tmp3, &tmp0);
	fp2_sub(&tmp3, &tmp3, &tmp2);
	fp2_add(&tmp3, &tmp3, &tmp3);
	fp2_add(&tmp4, &tmp0, &tmp0);
	fp2_add(&tmp4, &tmp4, &tmp0);
	fp2_add(&tmp6, &r->x, &tmp4);
	fp2_sqr(ws, &tmp5, &tmp4);
	fp2_sqr(ws, &zsquared, &r->z);
	fp2_sub(&r->x, &tmp5, &tmp3);
	fp2_sub(&r->x, &r->x, &tmp3);
	fp2_add(&r->z, &r->z, &r->y);
	fp2_sqr(ws, &r->z, &r->z);
	fp2_sub(&r->z, &r->z, &tmp1);
	fp2_sub(&r->z, &r->z, &zsquared);
	fp2_sub(&r->y, &tmp3, &r->x);
	fp2_mul(ws, &r->y, &r->y, &tmp4);
	fp2_add(&tmp2, &tmp2, &tmp2);
	fp2_add(&tmp2, &tmp2, &tmp2);
	fp2_add(&tmp2, &tmp2, &tmp2);
	fp2_sub(&r->y, &r->y, &tmp2);
	fp2_mul(ws, &tmp3, &tmp4, &zsquared);
	fp2_add(&tmp3, &tmp3, &tmp3);
	fp2_neg(&tmp3, &tmp3);
	fp2_sqr(ws, &tmp6, &tmp6);
	fp2_sub(&tmp6, &tmp6, &tmp0);
	fp2_sub(&tmp6, &tmp6, &tmp5);
	fp2_add(&tmp1, &tmp1, &tmp1);
	fp2_add(&tmp1, &tmp1, &tmp1);
	fp2_sub(&tmp6, &tmp6, &tmp1);
	fp2_mul(ws, &tmp0, &r->z, &zsquared);
	fp2_add(&tmp0, &tmp0, &tmp0);
	fp2_copy(c0, &tmp0);
	fp2_copy(c1, &tmp3);
	fp2_copy(c2, &tmp6);
}

static void miller_add(struct _bls_ws *ws, bls_g2 *r, const bls_fp2 *qx, const bls_fp2 *qy, bls_fp2 *c0, bls_fp2 *c1, bls_fp2 *c2) {
	bls_fp2 zsquared, ysquared, t0, t1, t2, t3, t4, t5, t6, t7, t8, t9, t10, ztsquared;

	fp2_sqr(ws, &zsquared, &r->z);
	fp2_sqr(ws, &ysquared, qy);
	fp2_mul(ws, &t0, &zsquared, qx);
	fp2_add(&t1, qy, &r->z);
	fp2_sqr(ws, &t1, &t1);
	fp2_sub(&t1, &t1, &ysquared);
	fp2_sub(&t1, &t1, &zsquared);
	fp2_mul(ws, &t1, &t1, &zsquared);
	fp2_sub(&t2, &t0, &r->x);
	fp2_sqr(ws, &t3, &t2);
	fp2_add(&t4, &t3, &t3);
	fp2_add(&t4, &t4, &t4);
	fp2_mul(ws, &t5, &t4, &t2);
	fp2_sub(&t6, &t1, &r->y);
	fp2_sub(&t6, &t6, &r->y);
	fp2_mul(ws, &t9, &t6, qx);
	fp2_mul(ws, &t7, &t4, &r->x);
	fp2_sqr(ws, &r->x, &t6);
	fp2_sub(&r->x, &r->x, &t5);
	fp2_sub(&r->x, &r->x, &t7);
	fp2_sub(&r->x, &r->x, &t7);
	fp2_add(&r->z, &r->z, &t2);
	fp2_sqr(ws, &r->z, &r->z);
	fp2_sub(&r->z, &r->z, &zsquared);
	fp2_sub(&r->z, &r->z, &t3);
	fp2_add(&t10, qy, &r->z);
	fp2_sub(&t8, &t7, &r->x);
	fp2_mul(ws, &t8, &t8, &t6);
	fp2_mul(ws, &t0, &r->y, &t5);
	fp2_add(&t0, &t0, &t0);
	fp2_sub(&r->y, &t8, &t0);
	fp2_sqr(ws, &t10, &t10);
	fp2_sub(&t10, &t10, &ysquared);
	fp2_sqr(ws, &ztsquared, &r->z);
	fp2_sub(&t10, &t10, &ztsquared);
	fp2_add(&t9, &t9, &t9);
	fp2_sub(&t9, &t9, &t10);
	fp2_add(&t10, &r->z, &r->z);
	fp2_neg(&t6, &t6);
	fp2_add(&t1, &t6, &t6);
	fp2_copy(c0, &t10);
	fp2_copy(c1, &t1);
	fp2_copy(c2, &t9);
}

static void miller_ell(struct _bls_ws *ws, bls_fp12 *f, const bls_fp2 *c0, const bls_fp2 *c1, const bls_fp2 *c2, const uint32_t *px, const uint32_t *py) {
	bls_fp12 line;
	bls_fp2 t;

	fp12_zero(&line);
	fp2_copy(&line.c0.c0, c2);
	fp2_mul_fp(ws, &t, c1, px);
	fp2_copy(&line.c0.c1, &t);
	fp2_mul_fp(ws, &t, c0, py);
	fp2_copy(&line.c1.c1, &t);
	fp12_mul(ws, f, f, &line);
}

static int miller(struct _bls_ws *ws, bls_fp12 *f, const uint32_t *px, const uint32_t *py, const bls_fp2 *qx, const bls_fp2 *qy) {
	bls_g2 t;
	bls_fp2 c0, c1, c2;
	uint32_t found = 0;
	int i;

	fp12_one(f);
	g2_set(&t, qx, qy);
	for(i = 63; i >= 0; i--) {
		uint32_t bit = (uint32_t)(((BLS_X64 >> 1) >> i) & 1u);

		if(!found) {
			found = bit;
			continue;
		}
		miller_dbl(ws, &t, &c0, &c1, &c2);
		miller_ell(ws, f, &c0, &c1, &c2, px, py);
		if(bit) {
			miller_add(ws, &t, qx, qy, &c0, &c1, &c2);
			miller_ell(ws, f, &c0, &c1, &c2, px, py);
		}
		fp12_sqr(ws, f, f);
	}
	miller_dbl(ws, &t, &c0, &c1, &c2);
	miller_ell(ws, f, &c0, &c1, &c2, px, py);
	fp12_conj(f, f);
	mp_crypto_wipe(&t, sizeof(t));
	return(1);
}

static void gt_encode(uint8_t *out, const bls_fp12 *f) {
	mp_crypto_bn_to_be(out + 0, 48, f->c0.c0.c0, BLS_N);
	mp_crypto_bn_to_be(out + 48, 48, f->c0.c0.c1, BLS_N);
	mp_crypto_bn_to_be(out + 96, 48, f->c0.c1.c0, BLS_N);
	mp_crypto_bn_to_be(out + 144, 48, f->c0.c1.c1, BLS_N);
	mp_crypto_bn_to_be(out + 192, 48, f->c0.c2.c0, BLS_N);
	mp_crypto_bn_to_be(out + 240, 48, f->c0.c2.c1, BLS_N);
	mp_crypto_bn_to_be(out + 288, 48, f->c1.c0.c0, BLS_N);
	mp_crypto_bn_to_be(out + 336, 48, f->c1.c0.c1, BLS_N);
	mp_crypto_bn_to_be(out + 384, 48, f->c1.c1.c0, BLS_N);
	mp_crypto_bn_to_be(out + 432, 48, f->c1.c1.c1, BLS_N);
	mp_crypto_bn_to_be(out + 480, 48, f->c1.c2.c0, BLS_N);
	mp_crypto_bn_to_be(out + 528, 48, f->c1.c2.c1, BLS_N);
}

static void gt_one(uint8_t *out) {
	bls_fp12 f;

	fp12_one(&f);
	gt_encode(out, &f);
}

#ifdef MP_CRYPTO_SCA
static void bls_blind_scalar(uint8_t *be, int nbytes, const uint32_t *k, uint32_t m) {
	uint32_t wide[BLS_SN + 2];
	uint64_t c = 0;
	int i;

	m |= (uint32_t)mp_ct_is_zero(m);
	mp_crypto_bn_zero(wide, BLS_SN + 2);
	for(i = 0; i < BLS_SN; i++) {
		uint64_t p = mp_ct_mul(m, _r[i]);

		c += p + k[i];
		wide[i] = (uint32_t)c;
		c >>= 32;
	}
	wide[BLS_SN] = (uint32_t)c;
	mp_crypto_bn_to_be(be, (unsigned int)nbytes, wide, BLS_SN + 1);
	mp_crypto_wipe(wide, sizeof(wide));
}

static void g1_scale(struct _bls_ws *ws, bls_g1 *p, const uint32_t *lam) {
	bls_fp l2;

	fp_sqr(ws, l2, lam);
	fp_mul(ws, p->x, p->x, l2);
	fp_mul(ws, p->y, p->y, l2);
	fp_mul(ws, p->y, p->y, lam);
	fp_copy(p->z, lam);
	p->inf = 0;
}

static void g1_lambda(uint32_t *lam, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[48];
	bls_fp one;

	mp_crypto_mask_fill(rng, raw, 48);
	raw[0] &= 0x1f;
	mp_crypto_bn_from_be(lam, BLS_N, raw, 48);
	mp_crypto_bn_mod(lam, lam, BLS_N, _p, BLS_N);
	fp_one(one);
	fp_cmov(lam, one, fp_is_zero(lam));
	mp_crypto_wipe(raw, sizeof(raw));
}

static void g2_scale(struct _bls_ws *ws, bls_g2 *p, const bls_fp2 *lam) {
	bls_fp2 l2;

	fp2_sqr(ws, &l2, lam);
	fp2_mul(ws, &p->x, &p->x, &l2);
	fp2_mul(ws, &p->y, &p->y, &l2);
	fp2_mul(ws, &p->y, &p->y, lam);
	fp2_copy(&p->z, lam);
	p->inf = 0;
}

static void g2_lambda(bls_fp2 *lam, mp_crypto_mask_rng_t *rng) {
	uint8_t raw[96];
	bls_fp2 one;

	mp_crypto_mask_fill(rng, raw, 96);
	raw[0] &= 0x1f;
	raw[48] &= 0x1f;
	mp_crypto_bn_from_be(lam->c1, BLS_N, raw, 48);
	mp_crypto_bn_from_be(lam->c0, BLS_N, raw + 48, 48);
	mp_crypto_bn_mod(lam->c0, lam->c0, BLS_N, _p, BLS_N);
	mp_crypto_bn_mod(lam->c1, lam->c1, BLS_N, _p, BLS_N);
	fp2_one(&one);
	fp2_cmov(lam, &one, fp2_is_zero(lam));
	mp_crypto_wipe(raw, sizeof(raw));
}
#endif

/* public wrappers take the pool */

#define BLS_ENTER() \
	mp_crypto_lock_t key, bn; \
	unsigned int slot; \
	struct _bls_ws *ws; \
	key = mp_crypto_pool_take(&_bls_pool, &slot); \
	ws = &_bls_ws[slot]; \
	bn = mp_crypto_bn_enter()

#define BLS_LEAVE() \
	bls_wipe(ws); \
	mp_crypto_bn_leave(bn); \
	mp_crypto_pool_give(&_bls_pool, slot, key)

void mp_crypto_bls12_381_g1_generator(uint8_t *out) {
	if(out)
		g1_encode_raw(out, 48, _gx, _gy, 0);
}

void mp_crypto_bls12_381_g2_generator(uint8_t *out) {
	bls_fp2 x, y;

	if(!out)
		return;
	fp_copy(x.c0, _g2x0);
	fp_copy(x.c1, _g2x1);
	fp_copy(y.c0, _g2y0);
	fp_copy(y.c1, _g2y1);
	g2_encode_raw(out, 96, &x, &y, 0);
}

mp_bool_t mp_crypto_bls12_381_g1_decode(const uint8_t *in, unsigned int len, uint8_t *x, uint8_t *y, mp_bool_t *inf) {
	BLS_ENTER();
	bls_g1 p;
	bls_fp xl, yl;
	mp_bool_t ret = NO;

	if(g1_decode_raw(ws, in, len, &p, xl, yl)) {
		if(x)
			mp_crypto_bn_to_be(x, 48, xl, BLS_N);
		if(y)
			mp_crypto_bn_to_be(y, 48, yl, BLS_N);
		if(inf)
			*inf = p.inf ? YES : NO;
		ret = YES;
	}
	BLS_LEAVE();
	return(ret);
}

mp_bool_t mp_crypto_bls12_381_g2_decode(const uint8_t *in, unsigned int len, uint8_t *x, uint8_t *y, mp_bool_t *inf) {
	BLS_ENTER();
	bls_g2 p;
	bls_fp2 xl, yl;
	mp_bool_t ret = NO;

	if(g2_decode_raw(ws, in, len, &p, &xl, &yl)) {
		if(x) {
			mp_crypto_bn_to_be(x, 48, xl.c1, BLS_N);
			mp_crypto_bn_to_be(x + 48, 48, xl.c0, BLS_N);
		}
		if(y) {
			mp_crypto_bn_to_be(y, 48, yl.c1, BLS_N);
			mp_crypto_bn_to_be(y + 48, 48, yl.c0, BLS_N);
		}
		if(inf)
			*inf = p.inf ? YES : NO;
		ret = YES;
	}
	BLS_LEAVE();
	return(ret);
}

mp_bool_t mp_crypto_bls12_381_g1_encode(uint8_t *out, unsigned int len, const uint8_t *x, const uint8_t *y, mp_bool_t inf) {
	BLS_ENTER();
	bls_fp xl, yl;
	mp_bool_t ret = NO;

	if(!out || (len != 48 && len != 96))
		goto out;
	if(inf == YES) {
		g1_encode_raw(out, len, NULL, NULL, 1);
		ret = YES;
		goto out;
	}
	if(!x || !y)
		goto out;
	mp_crypto_bn_from_be(xl, BLS_N, x, 48);
	mp_crypto_bn_from_be(yl, BLS_N, y, 48);
	if(!fp_below_p(xl) || !fp_below_p(yl) || !g1_on_curve(ws, xl, yl))
		goto out;
	g1_encode_raw(out, len, xl, yl, 0);
	ret = YES;
out:
	BLS_LEAVE();
	return(ret);
}

mp_bool_t mp_crypto_bls12_381_g2_encode(uint8_t *out, unsigned int len, const uint8_t *x, const uint8_t *y, mp_bool_t inf) {
	BLS_ENTER();
	bls_fp2 xl, yl;
	mp_bool_t ret = NO;

	if(!out || (len != 96 && len != 192))
		goto out;
	if(inf == YES) {
		g2_encode_raw(out, len, NULL, NULL, 1);
		ret = YES;
		goto out;
	}
	if(!x || !y)
		goto out;
	mp_crypto_bn_from_be(xl.c1, BLS_N, x, 48);
	mp_crypto_bn_from_be(xl.c0, BLS_N, x + 48, 48);
	mp_crypto_bn_from_be(yl.c1, BLS_N, y, 48);
	mp_crypto_bn_from_be(yl.c0, BLS_N, y + 48, 48);
	if(!fp_below_p(xl.c0) || !fp_below_p(xl.c1) || !fp_below_p(yl.c0) || !fp_below_p(yl.c1) || !g2_on_curve(ws, &xl, &yl))
		goto out;
	g2_encode_raw(out, len, &xl, &yl, 0);
	ret = YES;
out:
	BLS_LEAVE();
	return(ret);
}

mp_bool_t mp_crypto_bls12_381_g1_on_curve(const uint8_t *in, unsigned int len) {
	return(mp_crypto_bls12_381_g1_decode(in, len, NULL, NULL, NULL));
}

mp_bool_t mp_crypto_bls12_381_g2_on_curve(const uint8_t *in, unsigned int len) {
	return(mp_crypto_bls12_381_g2_decode(in, len, NULL, NULL, NULL));
}

mp_bool_t mp_crypto_bls12_381_g1_subgroup(const uint8_t *in, unsigned int len) {
	BLS_ENTER();
	bls_g1 p;
	bls_fp x, y;
	mp_bool_t ret = NO;

	if(g1_decode_raw(ws, in, len, &p, x, y) && g1_subgroup_pt(ws, &p))
		ret = YES;
	BLS_LEAVE();
	return(ret);
}

mp_bool_t mp_crypto_bls12_381_g2_subgroup(const uint8_t *in, unsigned int len) {
	BLS_ENTER();
	bls_g2 p;
	bls_fp2 x, y;
	mp_bool_t ret = NO;

	if(g2_decode_raw(ws, in, len, &p, &x, &y) && g2_subgroup_pt(ws, &p))
		ret = YES;
	BLS_LEAVE();
	return(ret);
}

mp_bool_t mp_crypto_bls12_381_g1_add(uint8_t *out, const uint8_t *a, unsigned int alen, const uint8_t *b, unsigned int blen) {
	BLS_ENTER();
	bls_g1 p, q, r;
	bls_fp x, y, ox, oy;
	mp_bool_t ret = NO;

	if(!out || !g1_decode_raw(ws, a, alen, &p, x, y) || !g1_decode_raw(ws, b, blen, &q, x, y))
		goto out;
	g1_add_jj(ws, &r, &p, &q);
	if(g1_is_inf_jac(&r))
		g1_encode_raw(out, 48, NULL, NULL, 1);
	else if(g1_affine(ws, ox, oy, &r))
		g1_encode_raw(out, 48, ox, oy, 0);
	else
		goto out;
	ret = YES;
out:
	BLS_LEAVE();
	return(ret);
}

mp_bool_t mp_crypto_bls12_381_g2_add(uint8_t *out, const uint8_t *a, unsigned int alen, const uint8_t *b, unsigned int blen) {
	BLS_ENTER();
	bls_g2 p, q, r;
	bls_fp2 x, y, ox, oy;
	mp_bool_t ret = NO;

	if(!out || !g2_decode_raw(ws, a, alen, &p, &x, &y) || !g2_decode_raw(ws, b, blen, &q, &x, &y))
		goto out;
	g2_add_jj(ws, &r, &p, &q);
	if(g2_is_inf_jac(&r))
		g2_encode_raw(out, 96, NULL, NULL, 1);
	else if(g2_affine(ws, &ox, &oy, &r))
		g2_encode_raw(out, 96, &ox, &oy, 0);
	else
		goto out;
	ret = YES;
out:
	BLS_LEAVE();
	return(ret);
}

static mp_bool_t g1_mul(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen, int secret) {
	BLS_ENTER();
	bls_g1 base, r;
	bls_fp x, y, ox, oy;
	uint32_t sc[BLS_SN];
	uint8_t be[36];
	mp_bool_t ret = NO;

	fp_zero(ox);
	fp_zero(oy);
	memset(&r, 0, sizeof(r));
	if(!out || !k || !g1_decode_raw(ws, p, plen, &base, x, y) || !scalar_ok(k, sc))
		goto out;
#ifdef MP_CRYPTO_SCA
	if(secret) {
		mp_crypto_mask_rng_t rng;
		bls_fp lam;

		if(mp_crypto_mask_start(&rng) != TRUE)
			goto out;
		if(!base.inf) {
			g1_lambda(lam, &rng);
			g1_scale(ws, &base, lam);
		}
		bls_blind_scalar(be, 36, sc, mp_crypto_mask_word(&rng));
		g1_ladder(ws, &r, be, 288, &base);
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(lam, sizeof(lam));
	}
	else
#endif
	{
		(void)secret;
		mp_crypto_bn_to_be(be, 32, sc, BLS_SN);
		g1_ladder(ws, &r, be, 256, &base);
	}
	{
		uint32_t inf = (uint32_t)g1_is_inf_jac(&r) | (uint32_t)mp_crypto_bn_is_zero_ct(sc, BLS_SN);

		if(!g1_affine(ws, ox, oy, &r))
			goto out;
		g1_encode_raw(out, 48, ox, oy, inf);
		mp_ct_public_mem(out, 48);
	}
	ret = YES;
out:
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_wipe(be, sizeof(be));
	mp_crypto_wipe(&r, sizeof(r));
	mp_crypto_wipe(ox, sizeof(ox));
	mp_crypto_wipe(oy, sizeof(oy));
	BLS_LEAVE();
	return(ret);
}

static mp_bool_t g2_mul(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen, int secret) {
	BLS_ENTER();
	bls_g2 base, r;
	bls_fp2 x, y, ox, oy;
	uint32_t sc[BLS_SN];
	uint8_t be[36];
	mp_bool_t ret = NO;

	fp2_zero(&ox);
	fp2_zero(&oy);
	memset(&r, 0, sizeof(r));
	if(!out || !k || !g2_decode_raw(ws, p, plen, &base, &x, &y) || !scalar_ok(k, sc))
		goto out;
#ifdef MP_CRYPTO_SCA
	if(secret) {
		mp_crypto_mask_rng_t rng;
		bls_fp2 lam;

		if(mp_crypto_mask_start(&rng) != TRUE)
			goto out;
		if(!base.inf) {
			g2_lambda(&lam, &rng);
			g2_scale(ws, &base, &lam);
		}
		bls_blind_scalar(be, 36, sc, mp_crypto_mask_word(&rng));
		g2_ladder(ws, &r, be, 288, &base);
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(&lam, sizeof(lam));
	}
	else
#endif
	{
		(void)secret;
		mp_crypto_bn_to_be(be, 32, sc, BLS_SN);
		g2_ladder(ws, &r, be, 256, &base);
	}
	{
		uint32_t inf = (uint32_t)g2_is_inf_jac(&r) | (uint32_t)mp_crypto_bn_is_zero_ct(sc, BLS_SN);

		if(!g2_affine(ws, &ox, &oy, &r))
			goto out;
		g2_encode_raw(out, 96, &ox, &oy, inf);
		mp_ct_public_mem(out, 96);
	}
	ret = YES;
out:
	mp_crypto_wipe(sc, sizeof(sc));
	mp_crypto_wipe(be, sizeof(be));
	mp_crypto_wipe(&r, sizeof(r));
	mp_crypto_wipe(&ox, sizeof(ox));
	mp_crypto_wipe(&oy, sizeof(oy));
	BLS_LEAVE();
	return(ret);
}

mp_bool_t mp_crypto_bls12_381_g1_mul_public(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen) {
	return(g1_mul(out, k, p, plen, 0));
}

mp_bool_t mp_crypto_bls12_381_g2_mul_public(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen) {
	return(g2_mul(out, k, p, plen, 0));
}

mp_bool_t mp_crypto_bls12_381_g1_mul_secret(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen) {
	return(g1_mul(out, k, p, plen, 1));
}

mp_bool_t mp_crypto_bls12_381_g2_mul_secret(uint8_t *out, const uint8_t *k, const uint8_t *p, unsigned int plen) {
	return(g2_mul(out, k, p, plen, 1));
}

mp_bool_t mp_crypto_bls12_381_pairing(uint8_t *gt, const uint8_t *p, unsigned int plen, const uint8_t *q, unsigned int qlen) {
	BLS_ENTER();
	bls_g1 gp;
	bls_g2 gq;
	bls_fp px, py;
	bls_fp2 qx, qy;
	bls_fp12 f, gt12;
	mp_bool_t ret = NO;

	if(!gt || !g1_decode_raw(ws, p, plen, &gp, px, py) || !g2_decode_raw(ws, q, qlen, &gq, &qx, &qy))
		goto out;
	if(!g1_subgroup_pt(ws, &gp) || !g2_subgroup_pt(ws, &gq))
		goto out;
	if(gp.inf || gq.inf) {
		gt_one(gt);
		ret = YES;
		goto out;
	}
	if(!miller(ws, &f, px, py, &qx, &qy) || !final_exp(ws, &gt12, &f))
		goto out;
	gt_encode(gt, &gt12);
	ret = YES;
out:
	mp_crypto_wipe(&f, sizeof(f));
	mp_crypto_wipe(&gt12, sizeof(gt12));
	BLS_LEAVE();
	return(ret);
}

/** @} */

#endif
