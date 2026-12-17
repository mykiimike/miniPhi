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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P256

#include <crypto/mask.h>
#include "../../../ecc/weierstrass/weierstrass.h"

/**
@defgroup mpCommonEcdsaP256 ECDSA P-256

@ingroup mpCommon

@brief ECDSA on NIST P-256, SHA-256, RFC 6979

Field elements use the NIST reduction (2^256 folds into the low half).
Points are Jacobian. A scalar multiplication is a fixed 256-step ladder
(double, add, cmov) and inverts once, at the end, by Fermat with exponent
p-2 or n-2. The 32x32 products in that arithmetic go through mp_ct_mul.
With MP_CRYPTO_SCA the stored private key is two additive shares of d mod n,
Boolean shares of int2octets(d), and the public key. Signing refreshes both
sharings and writes the destination in one pass. RFC 6979 runs on the
Boolean shares; only a candidate's accept bit is opened. The accepted k
stays shared: mp_crypto_mask_b2a_wide gives integer shares, each is reduced
mod n, and the public offset 2^(bits+MP_CRYPTO_MASK_WIDE_PAD) is subtracted
from one share, so k is not formed. R is k0*G + k1*G, each factor through
the 288-bit ladder (share + m*n, m a random 32-bit value) on a base point
(λ^2 x : λ^3 y : λ). Inversion opens t = (k0+k1)*b mod n, b random, then
multiplies by b again. s multiplies the stored additive shares, so r*d is
not one product and d is not rebuilt. Key generation and import split the
input into Boolean shares before any reduction and rebuild the encoding
from the additive shares. No entropy fails the operation and writes
nothing. Verification of a supplied signature, and the fuse path, are
unchanged.

The nonce is RFC 6979. Unless MP_CRYPTO_ECDSA_DETERMINISTIC is set, 32
bytes from mp_crypto_rng_bytes() are the section 3.6 additional input when
the RNG module is built and the draw succeeds. If the module is absent or
the draw fails, the nonce stays pure RFC 6979: a repeated message still
cannot repeat a nonce. MP_CRYPTO_ECDSA_VERIFY_SIGNED checks the signature
before it is returned and wipes it on a mismatch.

@{
*/

#define W 8

static const uint32_t _p[W] = {
	0xffffffff, 0xffffffff, 0xffffffff, 0x00000000, 0x00000000, 0x00000000, 0x00000001, 0xffffffff,
};
static const uint32_t _pm2[W] = {
	0xfffffffd, 0xffffffff, 0xffffffff, 0x00000000, 0x00000000, 0x00000000, 0x00000001, 0xffffffff,
};
static const uint32_t _n[W] = {
	0xfc632551, 0xf3b9cac2, 0xa7179e84, 0xbce6faad, 0xffffffff, 0xffffffff, 0x00000000, 0xffffffff,
};
static const uint32_t _nm2[W] = {
	0xfc63254f, 0xf3b9cac2, 0xa7179e84, 0xbce6faad, 0xffffffff, 0xffffffff, 0x00000000, 0xffffffff,
};
static const uint32_t _b[W] = {
	0x27d2604b, 0x3bce3c3e, 0xcc53b0f6, 0x651d06b0, 0x769886bc, 0xb3ebbd55, 0xaa3a93e7, 0x5ac635d8,
};
static const uint32_t _gx[W] = {
	0xd898c296, 0xf4a13945, 0x2deb33a0, 0x77037d81, 0x63a440f2, 0xf8bce6e5, 0xe12c4247, 0x6b17d1f2,
};
static const uint32_t _gy[W] = {
	0x37bf51f5, 0xcbb64068, 0x6b315ece, 0x2bce3357, 0x7c0f9e16, 0x8ee7eb4a, 0xfe1a7f9b, 0x4fe342e2,
};

typedef struct {
	uint32_t x[W], y[W], z[W];
	uint32_t inf;
} pt;

/* g_* are the mixed-addition candidates and do not alias R, T or Q. */
struct _ecdsa_p256_ws {
	uint32_t f[16][W];
	pt R, T, Q;
	pt g_add, g_dbl, g_inf, g_q;
};
static struct _ecdsa_p256_ws _ecdsa_p256_ws[MP_CRYPTO_ECDSA_P256_SLOTS];
MP_CRYPTO_POOL(_ecdsa_p256_pool, MP_CRYPTO_ECDSA_P256_SLOTS);

/* The static helpers name their slot ws. */
#define _f (ws->f)
#define _R (ws->R)
#define _T (ws->T)
#define _Q (ws->Q)
#define _g_add (ws->g_add)
#define _g_dbl (ws->g_dbl)
#define _g_inf (ws->g_inf)
#define _g_q (ws->g_q)

#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
static unsigned int _ecdsa_p256_held_now;
static unsigned int _ecdsa_p256_held_max;

static void _ecdsa_p256_account_up(void) {
	unsigned int n, m;

	n = __atomic_add_fetch(&_ecdsa_p256_held_now, 1u, __ATOMIC_RELAXED);
	m = __atomic_load_n(&_ecdsa_p256_held_max, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&_ecdsa_p256_held_max, &m, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

static void _ecdsa_p256_account_down(void) {
	__atomic_sub_fetch(&_ecdsa_p256_held_now, 1u, __ATOMIC_RELAXED);
}
#endif

#ifdef MP_CRYPTO_ECDSA_TEST_FAULT
/* Set by the host test. Runs after r||s is written and before the fault check. */
void (*mp_crypto_ecdsa_p256_test_fault)(uint8_t *sig);
#endif

#ifndef MP_CRYPTO_SCA
static void _public_from_d(struct _ecdsa_p256_ws *ws, const uint32_t d[W], uint8_t *out);
#endif
static void _ecdsa_p256_public_locked(struct _ecdsa_p256_ws *ws, const void *priv, void *pub);
static mp_bool_t _ecdsa_p256_verify_locked(struct _ecdsa_p256_ws *ws, mp_crypto_lock_t *bn, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);

/* Every word is read. 1 when a is 0. */
static uint32_t w_is_zero(const uint32_t *a) {
	uint32_t acc = 0;
	int i;

	for(i = 0; i < W; i++)
		acc |= a[i];
	return(mp_ct_is_zero(acc));
}

static uint32_t w_eq(const uint32_t *a, const uint32_t *b) {
	uint32_t d = 0;
	int i;

	for(i = 0; i < W; i++)
		d |= a[i] ^ b[i];
	return(mp_ct_is_zero(d));
}

/* dst = src when bit is 1. The mask goes through mp_ct_barrier. */
static void w_cmov(uint32_t *dst, const uint32_t *src, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);
	int i;

	for(i = 0; i < W; i++)
		dst[i] = mp_ct_select(mask, src[i], dst[i]);
}

/* 1 when a < m. m is public; a may be secret. One subtraction, no compare loop. */
static uint32_t w_lt(const uint32_t *a, const uint32_t *m) {
	uint32_t tmp[W];
	uint32_t br = mp_crypto_bn_sub(tmp, a, m, W);

	mp_crypto_wipe(tmp, sizeof(tmp));
	return(br);
}

/* Schoolbook product. mp_ct_mul is the only 32x32->64; the carry is an add. */
static void w_mul(uint32_t r[W * 2], const uint32_t *a, const uint32_t *b) {
	int i, j, k;

	for(i = 0; i < W * 2; i++)
		r[i] = 0;
	for(i = 0; i < W; i++) {
		uint64_t c = 0;

		for(j = 0; j < W; j++) {
			uint64_t p = mp_ct_mul(a[j], b[i]);
			uint64_t sum = (uint64_t)r[i + j] + (uint32_t)p + (uint32_t)c;

			r[i + j] = (uint32_t)sum;
			c = (p >> 32) + (sum >> 32) + (c >> 32);
		}
		for(k = i + W; k < W * 2; k++) {
			uint64_t sum = (uint64_t)r[k] + (uint32_t)c;

			r[k] = (uint32_t)sum;
			c = (c >> 32) + (sum >> 32);
		}
	}
}

/* a and b reduced. The carry and the borrow select; both results are computed. */
static void w_add_mod(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m) {
	uint32_t sum[W], diff[W];
	uint32_t c = mp_crypto_bn_add(sum, a, b, W);
	uint32_t br = mp_crypto_bn_sub(diff, sum, m, W);

	mp_crypto_bn_copy(r, sum, W);
	w_cmov(r, diff, c | (br ^ 1u));
	mp_crypto_wipe(sum, sizeof(sum));
	mp_crypto_wipe(diff, sizeof(diff));
}

static void w_sub_mod(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m) {
	uint32_t diff[W], sum[W];
	uint32_t br = mp_crypto_bn_sub(diff, a, b, W);

	mp_crypto_bn_add(sum, diff, m, W);
	mp_crypto_bn_copy(r, diff, W);
	w_cmov(r, sum, br);
	mp_crypto_wipe(diff, sizeof(diff));
	mp_crypto_wipe(sum, sizeof(sum));
}

/* 2^256 ≡ 2^224 - 2^192 - 2^96 + 1, folded a fixed number of rounds.
 * k picks the public Solinas place (add at 224, subtract at 192 and 96).
 * The borrow is the high bit of the unsigned difference, not a compare. */
static void fe_reduce(uint32_t r[W], const uint32_t *c, int words) {
	uint32_t acc[20];
	uint32_t high[W];
	uint32_t tmp[W];
	uint64_t carry;
	int round, i, k;

	memset(acc, 0, sizeof(acc));
	for(i = 0; i < words && i < 20; i++)
		acc[i] = c[i];
	for(round = 0; round < 16; round++) {
		for(i = 0; i < W; i++) {
			high[i] = acc[W + i];
			acc[W + i] = 0;
		}
		carry = 0;
		for(i = 0; i < W; i++) {
			carry += (uint64_t)acc[i] + high[i];
			acc[i] = (uint32_t)carry;
			carry >>= 32;
		}
		acc[W] += (uint32_t)carry;
		for(k = 0; k < 3; k++) {
			int at = (k == 0) ? 7 : (k == 1) ? 6 : 3;
			int sub = (k != 0);
			uint32_t br = 0;

			carry = 0;
			for(i = 0; i < W; i++) {
				if(!sub) {
					carry += (uint64_t)acc[at + i] + high[i];
					acc[at + i] = (uint32_t)carry;
					carry >>= 32;
				}
				else {
					uint64_t d = (uint64_t)acc[at + i] - high[i] - br;

					acc[at + i] = (uint32_t)d;
					br = (uint32_t)(d >> 63);
				}
			}
			if(!sub)
				acc[at + W] += (uint32_t)carry;
			for(i = at + W; i < 20; i++) {
				uint64_t d = (uint64_t)acc[i] - br;

				acc[i] = (uint32_t)d;
				br = (uint32_t)(d >> 63);
			}
		}
	}
	/* One conditional subtract. A 512-bit P-256 product lands in [0, 2p). */
	{
		uint32_t br = mp_crypto_bn_sub(tmp, acc, _p, W);

		mp_crypto_bn_copy(r, acc, W);
		w_cmov(r, tmp, br ^ 1u);
	}
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(high, sizeof(high));
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static void fe_add(uint32_t r[W], const uint32_t a[W], const uint32_t b[W]) {
	w_add_mod(r, a, b, _p);
}

static void fe_sub(uint32_t r[W], const uint32_t a[W], const uint32_t b[W]) {
	w_sub_mod(r, a, b, _p);
}

static void fe_mul(uint32_t r[W], const uint32_t a[W], const uint32_t b[W]) {
	uint32_t t[W * 2];

	w_mul(t, a, b);
	fe_reduce(r, t, W * 2);
	mp_crypto_wipe(t, sizeof(t));
}

static void fe_sqr(uint32_t r[W], const uint32_t a[W]) {
	fe_mul(r, a, a);
}

/* Fixed exponent, so the bit only selects and the base does not change the length. */
static void fe_exp(uint32_t r[W], const uint32_t base_in[W], const uint32_t exp[W]) {
	uint32_t acc[W], base[W], tmp[W];
	int i;

	mp_crypto_bn_zero(acc, W);
	acc[0] = 1;
	mp_crypto_bn_copy(base, base_in, W);
	for(i = 255; i >= 0; i--) {
		uint32_t bit = (exp[i >> 5] >> (i & 31)) & 1u;

		fe_sqr(acc, acc);
		fe_mul(tmp, acc, base);
		w_cmov(acc, tmp, bit);
	}
	mp_crypto_bn_copy(r, acc, W);
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(base, sizeof(base));
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static void fe_inv(uint32_t r[W], const uint32_t a[W]) {
	fe_exp(r, a, _pm2);
}

/* One subtract. Callers pass a 256-bit value, and n > 2^255 so it is < 2n. */
static void sc_reduce(uint32_t r[W], const uint32_t a[W]) {
	uint32_t tmp[W];
	uint32_t br = mp_crypto_bn_sub(tmp, a, _n, W);

	mp_crypto_bn_copy(r, a, W);
	w_cmov(r, tmp, br ^ 1u);
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static void sc_add(uint32_t r[W], const uint32_t a[W], const uint32_t b[W]) {
	w_add_mod(r, a, b, _n);
}

static void sc_mul(uint32_t r[W], const uint32_t a[W], const uint32_t b[W]) {
	uint32_t t[W * 2];

	w_mul(t, a, b);
	mp_crypto_bn_mod(r, t, W * 2, _n, W);
	mp_crypto_wipe(t, sizeof(t));
}

static void sc_exp(uint32_t r[W], const uint32_t base_in[W], const uint32_t exp[W]) {
	uint32_t acc[W], base[W], tmp[W];
	int i;

	mp_crypto_bn_zero(acc, W);
	acc[0] = 1;
	mp_crypto_bn_copy(base, base_in, W);
	for(i = 255; i >= 0; i--) {
		uint32_t bit = (exp[i >> 5] >> (i & 31)) & 1u;

		sc_mul(acc, acc, acc);
		sc_mul(tmp, acc, base);
		w_cmov(acc, tmp, bit);
	}
	mp_crypto_bn_copy(r, acc, W);
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(base, sizeof(base));
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static void sc_inv(uint32_t r[W], const uint32_t a[W]) {
	sc_exp(r, a, _nm2);
}

static void pt_inf(pt *p) {
	memset(p, 0, sizeof(*p));
	p->inf = 1;
}

static void pt_cmov(pt *d, const pt *s, uint32_t bit) {
	uint32_t mask = mp_ct_mask(bit);

	w_cmov(d->x, s->x, bit);
	w_cmov(d->y, s->y, bit);
	w_cmov(d->z, s->z, bit);
	d->inf = mp_ct_select(mask, s->inf, d->inf);
}

static void pt_affine_G(pt *p) {
	mp_crypto_bn_copy(p->x, _gx, W);
	mp_crypto_bn_copy(p->y, _gy, W);
	mp_crypto_bn_zero(p->z, W);
	p->z[0] = 1;
	p->inf = 0;
}

static void pt_set_xy(pt *p, const uint32_t x[W], const uint32_t y[W]) {
	mp_crypto_bn_copy(p->x, x, W);
	mp_crypto_bn_copy(p->y, y, W);
	mp_crypto_bn_zero(p->z, W);
	p->z[0] = 1;
	p->inf = 0;
}

/* a = -3. Output may alias the input. The formula on the point at infinity
 * yields a zero point, so the inf flag just propagates. */
static void pt_dbl(struct _ecdsa_p256_ws *ws, pt *r, const pt *p) {
	pt src = *p;
	fe_sqr(_f[0], src.z);
	fe_sqr(_f[1], src.y);
	fe_mul(_f[2], src.x, _f[1]);
	fe_sub(_f[3], src.x, _f[0]);
	fe_add(_f[4], src.x, _f[0]);
	fe_mul(_f[3], _f[3], _f[4]);
	fe_add(_f[4], _f[3], _f[3]);
	fe_add(_f[3], _f[4], _f[3]);
	fe_add(_f[4], _f[2], _f[2]);
	fe_add(_f[4], _f[4], _f[4]);
	fe_add(_f[4], _f[4], _f[4]);
	fe_sqr(_f[5], _f[3]);
	fe_sub(r->x, _f[5], _f[4]);
	fe_sqr(_f[5], _f[1]);
	fe_add(_f[5], _f[5], _f[5]);
	fe_add(_f[5], _f[5], _f[5]);
	fe_add(_f[5], _f[5], _f[5]);
	/* 4*beta - X3, then * alpha, minus 8*gamma^2. beta was doubled to 8*beta in _f[4],
	 * so 4*beta is rebuilt from _f[2]. */
	fe_add(_f[6], _f[2], _f[2]);
	fe_add(_f[6], _f[6], _f[6]);
	fe_sub(_f[6], _f[6], r->x);
	fe_mul(_f[6], _f[3], _f[6]);
	fe_sub(r->y, _f[6], _f[5]);
	fe_add(_f[6], src.y, src.z);
	fe_sqr(_f[6], _f[6]);
	fe_sub(_f[6], _f[6], _f[1]);
	fe_sub(r->z, _f[6], _f[0]);
	r->inf = src.inf;
}

/* Jacobian p plus an affine q (Z = 1). The general add, the doubling (p == q)
 * and the inverse (p == -q) all run; cmov selects. q is never infinity. */
static void pt_add(struct _ecdsa_p256_ws *ws, pt *r, const pt *p, const pt *q) {
	pt src;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero;

	src = *p;
	fe_sqr(_f[0], src.z);
	fe_mul(_f[1], src.z, _f[0]);
	fe_mul(_f[2], q->x, _f[0]);
	fe_mul(_f[3], q->y, _f[1]);
	fe_sub(_f[4], _f[2], src.x);
	fe_sub(_f[5], _f[3], src.y);
	hzero = w_is_zero(_f[4]);
	rzero = w_is_zero(_f[5]);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;

	fe_sqr(_f[6], _f[4]);
	fe_add(_f[7], _f[6], _f[6]);
	fe_add(_f[7], _f[7], _f[7]);
	fe_mul(_f[8], _f[4], _f[7]);
	fe_mul(_f[9], src.x, _f[7]);
	fe_add(_f[5], _f[5], _f[5]);
	fe_sqr(_f[10], _f[5]);
	fe_sub(_f[10], _f[10], _f[8]);
	fe_sub(_f[10], _f[10], _f[9]);
	fe_sub(_g_add.x, _f[10], _f[9]);
	fe_sub(_f[10], _f[9], _g_add.x);
	fe_mul(_f[10], _f[5], _f[10]);
	fe_mul(_f[11], src.y, _f[8]);
	fe_add(_f[11], _f[11], _f[11]);
	fe_sub(_g_add.y, _f[10], _f[11]);
	fe_add(_f[10], src.z, _f[4]);
	fe_sqr(_f[10], _f[10]);
	fe_sub(_f[10], _f[10], _f[0]);
	fe_sub(_g_add.z, _f[10], _f[6]);
	_g_add.inf = 0;

	pt_dbl(ws, &_g_dbl, &src);
	pt_inf(&_g_inf);
	pt_set_xy(&_g_q, q->x, q->y);

	/* priority: pzero (-> q) over dbl over inverse over general */
	pt_cmov(&_g_add, &_g_inf, inv_case);
	pt_cmov(&_g_add, &_g_dbl, dbl_case);
	pt_cmov(&_g_add, &_g_q, pzero);
	*r = _g_add;
}

/* Every bit doubles, adds base, and cmovs. The shift count is the step index. */
static void pt_mul(struct _ecdsa_p256_ws *ws, pt *r, const uint8_t k[32], const pt *base) {
	int i;

	pt_inf(&_R);
	for(i = 0; i < 256; i++) {
		uint32_t bit = (k[i >> 3] >> (7 - (i & 7))) & 1u;

		pt_dbl(ws, &_R, &_R);
		pt_add(ws, &_T, &_R, base);
		pt_cmov(&_R, &_T, bit);
	}
	*r = _R;
}

#ifdef MP_CRYPTO_SCA
/* k + m*n fits in 288 bits when m < 2^32, because k + m*n < 2^32 * n < 2^288. */
#define _BLIND_BITS 288

static void fe_rand_nz(uint32_t out[W], mp_crypto_mask_rng_t *rng) {
	uint8_t raw[32];
	uint32_t tmp[W], one[W];
	uint32_t br;

	mp_crypto_mask_fill(rng, raw, 32);
	mp_crypto_bn_from_be(out, W, raw, 32);
	br = mp_crypto_bn_sub(tmp, out, _p, W);
	w_cmov(out, tmp, br ^ 1u);
	mp_crypto_bn_zero(one, W);
	one[0] = 1;
	w_cmov(out, one, w_is_zero(out));
	mp_crypto_wipe(raw, sizeof(raw));
	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(one, sizeof(one));
}

static void sc_rand(uint32_t out[W], mp_crypto_mask_rng_t *rng) {
	uint8_t raw[32];

	mp_crypto_mask_fill(rng, raw, 32);
	mp_crypto_bn_from_be(out, W, raw, 32);
	sc_reduce(out, out);
	mp_crypto_wipe(raw, sizeof(raw));
}

static void sc_rand_nz(uint32_t out[W], mp_crypto_mask_rng_t *rng) {
	uint32_t one[W];

	sc_rand(out, rng);
	mp_crypto_bn_zero(one, W);
	one[0] = 1;
	w_cmov(out, one, w_is_zero(out));
	mp_crypto_wipe(one, sizeof(one));
}

/** Big-endian k + m*n. m == 0 is replaced by 1, so the multiple is never zero. */
static void sc_blind_k(uint8_t be[36], const uint32_t k[W], uint32_t m) {
	uint32_t prod[9];
	uint64_t c = 0;
	int i;

	m |= (uint32_t)mp_ct_is_zero(m);
	for(i = 0; i < W; i++) {
		uint64_t p = mp_ct_mul(m, _n[i]);

		c += p + k[i];
		prod[i] = (uint32_t)c;
		c >>= 32;
	}
	prod[8] = (uint32_t)c;
	mp_crypto_bn_to_be(be, 36, prod, 9);
	mp_crypto_wipe(prod, sizeof(prod));
}

/** (λ^2 x : λ^3 y : λ) of the base point. λ is non-zero mod p. */
static void pt_rand_G(pt *p, const uint32_t lam[W]) {
	uint32_t l2[W];

	pt_affine_G(p);
	fe_sqr(l2, lam);
	fe_mul(p->x, p->x, l2);
	fe_mul(p->y, p->y, l2);
	fe_mul(p->y, p->y, lam);
	mp_crypto_bn_copy(p->z, lam, W);
	p->inf = 0;
	mp_crypto_wipe(l2, sizeof(l2));
}

/**
 * Jacobian + Jacobian. EFD add-2007-bl. The double, the inverse and either
 * infinity are computed as well; cmov selects. q is not modified.
 */
static void pt_add_jj(struct _ecdsa_p256_ws *ws, pt *r, const pt *p, const pt *q) {
	pt src;
	uint32_t hzero, rzero, dbl_case, inv_case, pzero, qzero;

	src = *p;
	fe_sqr(_f[0], src.z);
	fe_sqr(_f[1], q->z);
	fe_mul(_f[2], src.x, _f[1]);
	fe_mul(_f[3], q->x, _f[0]);
	fe_mul(_f[4], q->z, _f[1]);
	fe_mul(_f[4], src.y, _f[4]);
	fe_mul(_f[5], src.z, _f[0]);
	fe_mul(_f[5], q->y, _f[5]);
	fe_sub(_f[6], _f[3], _f[2]);
	fe_sub(_f[7], _f[5], _f[4]);
	hzero = w_is_zero(_f[6]);
	rzero = w_is_zero(_f[7]);
	dbl_case = hzero & rzero;
	inv_case = hzero & (rzero ^ 1u);
	pzero = src.inf & 1u;
	qzero = q->inf & 1u;

	fe_sqr(_f[8], _f[6]);
	fe_add(_f[8], _f[8], _f[8]);
	fe_add(_f[8], _f[8], _f[8]);
	fe_mul(_f[9], _f[6], _f[8]);
	fe_mul(_f[11], _f[2], _f[8]);
	fe_add(_f[10], _f[7], _f[7]);
	fe_sqr(_f[12], _f[10]);
	fe_sub(_f[12], _f[12], _f[9]);
	fe_sub(_f[12], _f[12], _f[11]);
	fe_sub(_g_add.x, _f[12], _f[11]);
	fe_sub(_f[12], _f[11], _g_add.x);
	fe_mul(_f[12], _f[10], _f[12]);
	fe_mul(_f[13], _f[4], _f[9]);
	fe_add(_f[13], _f[13], _f[13]);
	fe_sub(_g_add.y, _f[12], _f[13]);
	fe_add(_f[14], src.z, q->z);
	fe_sqr(_f[14], _f[14]);
	fe_sub(_f[14], _f[14], _f[0]);
	fe_sub(_f[14], _f[14], _f[1]);
	fe_mul(_g_add.z, _f[14], _f[6]);
	_g_add.inf = 0;

	pt_dbl(ws, &_g_dbl, &src);
	pt_inf(&_g_inf);
	_g_q = *q;
	pt_cmov(&_g_add, &_g_inf, inv_case);
	pt_cmov(&_g_add, &_g_dbl, dbl_case);
	pt_cmov(&_g_add, &_g_q, pzero);
	pt_cmov(&_g_add, &src, qzero);
	*r = _g_add;
}

/**
 * s = k^{-1} (e + r*d). k and d are additive shares mod n; neither sum is
 * formed. t = (k0+k1)*b mod n is uniform when k is not 0, so it is opened,
 * inverted, and multiplied by b again. The two r*d products are the masked
 * s probes. When MP_CRYPTO_SCA_SHUFFLE is set their order is a fresh
 * permutation. Every input share is in 0..n-1.
 */
static void s_blinded(struct _ecdsa_p256_ws *ws, uint32_t s[W], const uint32_t k0[W], const uint32_t k1[W], const uint32_t r[W], const uint32_t d0[W], const uint32_t d1[W], const uint32_t e[W], mp_crypto_mask_rng_t *rng) {
	uint32_t b[W], t[W], kb0[W], kb1[W], rd0[W], rd1[W];
	unsigned int first = 0;

	sc_rand_nz(b, rng);
	sc_mul(kb0, k0, b);
	sc_mul(kb1, k1, b);
	sc_add(t, kb0, kb1);
	mp_ct_public_mem(t, sizeof(t));
	sc_inv(_f[14], t);
	sc_mul(_f[14], _f[14], b);
#if MP_CRYPTO_SCA_SHUFFLE
	{
		uint16_t perm[2];

		mp_crypto_mask_shuffle(rng, perm, 2);
		first = perm[0];
	}
#endif
	if(first == 0) {
		sc_mul(rd0, r, d0);
		sc_mul(rd1, r, d1);
	}
	else {
		sc_mul(rd1, r, d1);
		sc_mul(rd0, r, d0);
	}
	MP_CRYPTO_MASK_PROBE(rd0[0]);
	MP_CRYPTO_MASK_PROBE(rd1[0]);
	sc_add(_f[15], rd0, rd1);
	sc_add(_f[15], _f[15], e);
	sc_mul(s, _f[14], _f[15]);
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(kb0, sizeof(kb0));
	mp_crypto_wipe(kb1, sizeof(kb1));
	mp_crypto_wipe(rd0, sizeof(rd0));
	mp_crypto_wipe(rd1, sizeof(rd1));
}

/** 288 steps, MSB first. bits above the scalar are zero and still run. */
static void pt_mul_blind(struct _ecdsa_p256_ws *ws, pt *r, const uint8_t k[36], const pt *base) {
	int i;

	pt_inf(&_R);
	for(i = 0; i < _BLIND_BITS; i++) {
		uint32_t bit = (k[i >> 3] >> (7 - (i & 7))) & 1u;

		pt_dbl(ws, &_R, &_R);
		pt_add_jj(ws, &_T, &_R, base);
		pt_cmov(&_R, &_T, bit);
		MP_CRYPTO_MASK_PROBE(_R.x[0]);
		MP_CRYPTO_MASK_PROBE(_R.z[0]);
	}
	*r = _R;
}
#endif

static int pt_x(struct _ecdsa_p256_ws *ws, uint32_t x[W], const pt *p) {
	uint32_t bad = (p->inf & 1u) | w_is_zero(p->z);

	fe_inv(_f[0], p->z);
	fe_sqr(_f[1], _f[0]);
	fe_mul(x, p->x, _f[1]);
	return((int)(bad ^ 1u));
}

static void hash_int(uint32_t e[W], const uint8_t digest[32]) {
	mp_crypto_bn_from_be(e, W, digest, 32);
	sc_reduce(e, e);
}

#ifdef MP_CRYPTO_SCA
static void b_refresh(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint32_t s[2];

		s[0] = a[i];
		s[1] = b[i];
		mp_crypto_mask_refresh(rng, s);
		a[i] = (uint8_t)s[0];
		b[i] = (uint8_t)s[1];
	}
}

static void b_split(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, const uint8_t *src, unsigned int n) {
	unsigned int i;

	mp_crypto_mask_fill(rng, b, n);
	for(i = 0; i < n; i++)
		a[i] = (uint8_t)(src[i] ^ b[i]);
	b_refresh(rng, a, b, n);
}

/* H((K^opad) || H((K^ipad) || m)). K and m stay two shares; so does the tag. */
static void hmac256(mp_crypto_mask_rng_t *rng, const uint8_t k0[32], const uint8_t k1[32], const uint8_t *m0, const uint8_t *m1, unsigned int mlen, uint8_t o0[32], uint8_t o1[32]) {
	mp_crypto_mask_sha256_t st;
	uint8_t ip0[64], ip1[64], op0[64], op1[64];
	uint8_t in0[32], in1[32];
	unsigned int i;

	for(i = 0; i < 32; i++) {
		ip0[i] = (uint8_t)(k0[i] ^ 0x36);
		ip1[i] = k1[i];
		op0[i] = (uint8_t)(k0[i] ^ 0x5c);
		op1[i] = k1[i];
	}
	mp_crypto_mask_fill(rng, ip1 + 32, 32);
	mp_crypto_mask_fill(rng, op1 + 32, 32);
	for(i = 32; i < 64; i++) {
		ip0[i] = (uint8_t)(0x36 ^ ip1[i]);
		op0[i] = (uint8_t)(0x5c ^ op1[i]);
	}
	b_refresh(rng, ip0, ip1, 64);
	b_refresh(rng, op0, op1, 64);
	mp_crypto_mask_sha256_init(&st);
	mp_crypto_mask_sha256_update(&st, rng, ip0, ip1, 64);
	if(mlen)
		mp_crypto_mask_sha256_update(&st, rng, m0, m1, mlen);
	mp_crypto_mask_sha256_final(&st, rng, in0, in1);
	b_refresh(rng, in0, in1, 32);
	mp_crypto_mask_sha256_init(&st);
	mp_crypto_mask_sha256_update(&st, rng, op0, op1, 64);
	mp_crypto_mask_sha256_update(&st, rng, in0, in1, 32);
	mp_crypto_mask_sha256_final(&st, rng, o0, o1);
	mp_crypto_wipe(ip0, sizeof(ip0));
	mp_crypto_wipe(ip1, sizeof(ip1));
	mp_crypto_wipe(op0, sizeof(op0));
	mp_crypto_wipe(op1, sizeof(op1));
	mp_crypto_wipe(in0, sizeof(in0));
	mp_crypto_wipe(in1, sizeof(in1));
}

static void put_pub(mp_crypto_mask_rng_t *rng, uint8_t *m0, uint8_t *m1, unsigned int off, const uint8_t *src, unsigned int n) {
	b_split(rng, m0 + off, m1 + off, src, n);
}

static void put_sec(mp_crypto_mask_rng_t *rng, uint8_t *m0, uint8_t *m1, unsigned int off, uint8_t *a, uint8_t *b, unsigned int n) {
	b_refresh(rng, a, b, n);
	memcpy(m0 + off, a, n);
	memcpy(m1 + off, b, n);
}

/* Little-endian limbs, same packing as mp_crypto_bn_from_be. */
static void v_limbs(uint32_t limb[W][2], const uint8_t *b0, const uint8_t *b1) {
	int i;

	for(i = 0; i < W; i++) {
		unsigned int o = (unsigned int)(28 - 4 * i);

		limb[i][0] = ((uint32_t)b0[o] << 24) | ((uint32_t)b0[o + 1] << 16) | ((uint32_t)b0[o + 2] << 8) | (uint32_t)b0[o + 3];
		limb[i][1] = ((uint32_t)b1[o] << 24) | ((uint32_t)b1[o + 1] << 16) | ((uint32_t)b1[o + 2] << 8) | (uint32_t)b1[o + 3];
	}
}

static void shares_or(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t a[2], const uint32_t b[2]) {
	uint32_t na[2], nb[2], t[2];

	na[0] = ~a[0];
	na[1] = a[1];
	nb[0] = ~b[0];
	nb[1] = b[1];
	mp_crypto_mask_and(rng, t, na, nb);
	z[0] = ~t[0];
	z[1] = t[1];
	mp_crypto_wipe(na, sizeof(na));
	mp_crypto_wipe(nb, sizeof(nb));
	mp_crypto_wipe(t, sizeof(t));
}

/* Low bit is 1 when x is 0. The bit stays shared. */
static void shares_is_zero(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2]) {
	uint32_t y[2], t[2];
	unsigned int sh;

	y[0] = ~x[0];
	y[1] = x[1];
	for(sh = 16; sh; sh >>= 1) {
		t[0] = y[0] >> sh;
		t[1] = y[1] >> sh;
		mp_crypto_mask_and(rng, y, y, t);
	}
	z[0] = y[0] & 1u;
	z[1] = y[1] & 1u;
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(t, sizeof(t));
}

/* a and b are sharings of a single bit. z may alias a. */
static void bit_or(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t a[2], const uint32_t b[2]) {
	uint32_t na[2], nb[2], t[2];

	na[0] = a[0] ^ 1u;
	na[1] = a[1];
	nb[0] = b[0] ^ 1u;
	nb[1] = b[1];
	mp_crypto_mask_and(rng, t, na, nb);
	z[0] = t[0] ^ 1u;
	z[1] = t[1];
	mp_crypto_wipe(na, sizeof(na));
	mp_crypto_wipe(nb, sizeof(nb));
	mp_crypto_wipe(t, sizeof(t));
}

/* 1 when 0 < value < n. Only this bit is unmasked: the retry is visible anyway. */
static uint32_t k_accept(mp_crypto_mask_rng_t *rng, uint32_t limb[W][2]) {
	uint32_t eq[2], lt[2], acc[2], zbit[2], nz[2], okb[2];
	uint32_t ok;
	int bit, i;

	eq[0] = 1u;
	eq[1] = 0u;
	lt[0] = 0u;
	lt[1] = 0u;
	mp_crypto_mask_refresh(rng, eq);
	mp_crypto_mask_refresh(rng, lt);
	for(bit = 255; bit >= 0; bit--) {
		uint32_t sb[2], nb[2], lt_bit[2], gt_bit[2], t[2];
		unsigned int li = (unsigned int)bit >> 5;
		unsigned int sh = (unsigned int)bit & 31u;
		uint32_t pb = (_n[li] >> sh) & 1u;

		sb[0] = (limb[li][0] >> sh) & 1u;
		sb[1] = (limb[li][1] >> sh) & 1u;
		nb[0] = pb;
		nb[1] = 0u;
		mp_crypto_mask_refresh(rng, nb);
		t[0] = sb[0] ^ 1u;
		t[1] = sb[1];
		mp_crypto_mask_and(rng, lt_bit, t, nb);
		mp_crypto_mask_and(rng, lt_bit, lt_bit, eq);
		t[0] = nb[0] ^ 1u;
		t[1] = nb[1];
		mp_crypto_mask_and(rng, gt_bit, sb, t);
		mp_crypto_mask_and(rng, gt_bit, gt_bit, eq);
		bit_or(rng, lt, lt, lt_bit);
		t[0] = lt_bit[0] ^ 1u;
		t[1] = lt_bit[1];
		mp_crypto_mask_and(rng, eq, eq, t);
		t[0] = gt_bit[0] ^ 1u;
		t[1] = gt_bit[1];
		mp_crypto_mask_and(rng, eq, eq, t);
		mp_crypto_wipe(sb, sizeof(sb));
		mp_crypto_wipe(nb, sizeof(nb));
		mp_crypto_wipe(lt_bit, sizeof(lt_bit));
		mp_crypto_wipe(gt_bit, sizeof(gt_bit));
		mp_crypto_wipe(t, sizeof(t));
	}
	acc[0] = limb[0][0];
	acc[1] = limb[0][1];
	mp_crypto_mask_refresh(rng, acc);
	for(i = 1; i < W; i++)
		shares_or(rng, acc, acc, limb[i]);
	shares_is_zero(rng, zbit, acc);
	nz[0] = zbit[0] ^ 1u;
	nz[1] = zbit[1];
	mp_crypto_mask_and(rng, okb, lt, nz);
	/* The retry is visible. Declassify here so a later branch is on a public bit. */
	ok = mp_ct_public((mp_ct_barrier(okb[0]) ^ mp_ct_barrier(okb[1])) & 1u);
	mp_crypto_wipe(eq, sizeof(eq));
	mp_crypto_wipe(lt, sizeof(lt));
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(zbit, sizeof(zbit));
	mp_crypto_wipe(nz, sizeof(nz));
	mp_crypto_wipe(okb, sizeof(okb));
	return(ok);
}

static void limb_cmov(uint32_t dst[W][2], const uint32_t src[W][2], uint32_t bit) {
	uint32_t m = mp_ct_mask(bit);
	int i;

	for(i = 0; i < W; i++) {
		dst[i][0] = mp_ct_select(m, src[i][0], dst[i][0]);
		dst[i][1] = mp_ct_select(m, src[i][1], dst[i][1]);
	}
}

/* d0 += r, d1 -= r mod n, and a Boolean refresh of the encoding. Same d. */
static void shares_refresh(mp_crypto_mask_rng_t *rng, uint32_t d0[W], uint32_t d1[W], uint8_t *x0, uint8_t *x1) {
	uint32_t r[W];

	sc_rand(r, rng);
	sc_add(d0, d0, r);
	w_sub_mod(d1, d1, r, _n);
	b_refresh(rng, x0, x1, 32);
	mp_crypto_wipe(r, sizeof(r));
}

/* 1 when the Boolean shares encode 0. Only that bit is opened. */
static uint32_t be_shares_zero(mp_crypto_mask_rng_t *rng, const uint8_t *a, const uint8_t *b) {
	uint32_t acc[2], w[2], z[2];
	uint32_t bit;
	unsigned int i;

	acc[0] = 0;
	acc[1] = 0;
	mp_crypto_mask_refresh(rng, acc);
	for(i = 0; i < 32; i++) {
		w[0] = a[i];
		w[1] = b[i];
		shares_or(rng, acc, acc, w);
	}
	shares_is_zero(rng, z, acc);
	bit = mp_ct_public((mp_ct_barrier(z[0]) ^ mp_ct_barrier(z[1])) & 1u);
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(z, sizeof(z));
	return(bit);
}

/* 2^exp mod n. exp is a public length, not a secret. */
static void pow2_mod_n(uint32_t out[W], unsigned int exp) {
	unsigned int i;

	mp_crypto_bn_zero(out, W);
	out[0] = 1;
	for(i = 0; i < exp; i++)
		sc_add(out, out, out);
}

/* Boolean limb shares of an integer below 2^bits to additive shares mod n.
 * After b2a_wide, x = x0 + x1 - 2^(bits+PAD) over the integers, so the
 * public offset is subtracted from the second reduced share. */
static int shares_mod_n(mp_crypto_mask_rng_t *rng, uint32_t d0[W], uint32_t d1[W], const uint32_t *b0, const uint32_t *b1, unsigned int vwords, unsigned int bits) {
	uint32_t a0[MP_CRYPTO_MASK_WIDE_MAX], a1[MP_CRYPTO_MASK_WIDE_MAX];
	uint32_t s0[W], s1[W], off[W];
	unsigned int words, i;

	words = (bits + MP_CRYPTO_MASK_WIDE_PAD + 1u + 31u) >> 5;
	if(!bits || words > MP_CRYPTO_MASK_WIDE_MAX || (words << 5) < bits + MP_CRYPTO_MASK_WIDE_PAD + 1u)
		return(0);
	for(i = 0; i < words; i++) {
		a0[i] = i < vwords ? b0[i] : 0;
		a1[i] = i < vwords ? b1[i] : 0;
	}
	if(mp_crypto_mask_b2a_wide(rng, a0, a1, bits, words) != TRUE) {
		mp_crypto_wipe(a0, sizeof(a0));
		mp_crypto_wipe(a1, sizeof(a1));
		return(0);
	}
	mp_crypto_bn_mod(s0, a0, (int)words, _n, W);
	mp_crypto_bn_mod(s1, a1, (int)words, _n, W);
	pow2_mod_n(off, bits + MP_CRYPTO_MASK_WIDE_PAD);
	mp_crypto_bn_copy(d0, s0, W);
	w_sub_mod(d1, s1, off, _n);
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(off, sizeof(off));
	return(1);
}

/* Big-endian byte shares to little-endian limb shares. Positions do not overlap, so OR is linear over XOR. */
static void bytes_to_limbs(uint32_t *w0, uint32_t *w1, const uint8_t *b0, const uint8_t *b1, unsigned int nbytes, unsigned int vwords) {
	unsigned int i;

	for(i = 0; i < vwords; i++) {
		w0[i] = 0;
		w1[i] = 0;
	}
	for(i = 0; i < nbytes; i++) {
		unsigned int from = nbytes - 1u - i;
		unsigned int wi = from >> 2;
		unsigned int sh = (from & 3u) << 3;

		w0[wi] |= (uint32_t)b0[i] << sh;
		w1[wi] |= (uint32_t)b1[i] << sh;
	}
}

static void limb_a2b(mp_crypto_mask_rng_t *rng, uint32_t out[2], uint32_t v) {
	out[0] = v;
	out[1] = 0;
	mp_crypto_mask_a2b(rng, out, 32);
}

/* diff = x - ypub - borrow, borrow updated. ypub is public; the borrow stays shared. */
static void sub_limb(mp_crypto_mask_rng_t *rng, uint32_t diff[2], uint32_t borrow[2], const uint32_t x[2], uint32_t ypub) {
	uint32_t y[2], ny[2], one[2], cin[2];
	uint64_t xs[2], ns[2], cs[2], ss[2];

	y[0] = ypub;
	y[1] = 0;
	mp_crypto_mask_refresh(rng, y);
	ny[0] = ~y[0];
	ny[1] = y[1];
	one[0] = 1u;
	one[1] = 0;
	mp_crypto_mask_sub(rng, cin, one, borrow);
	xs[0] = x[0];
	xs[1] = x[1];
	ns[0] = ny[0];
	ns[1] = ny[1];
	cs[0] = cin[0];
	cs[1] = cin[1];
	mp_crypto_mask_add64(rng, ss, xs, ns);
	mp_crypto_mask_add64(rng, ss, ss, cs);
	diff[0] = (uint32_t)ss[0];
	diff[1] = (uint32_t)ss[1];
	borrow[0] = (uint32_t)(ss[0] >> 32) ^ 1u;
	borrow[1] = (uint32_t)(ss[1] >> 32);
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(ny, sizeof(ny));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(cin, sizeof(cin));
}

/* int2octets(d0+d1 mod n) as Boolean shares. d0 and d1 are not added in the clear.
 * The limbs of each share are masked independently; MP_CRYPTO_SCA_SHUFFLE picks
 * that order. The carry chain and the subtraction of n stay in limb order. */
static void arith_to_be(mp_crypto_mask_rng_t *rng, uint8_t x0[32], uint8_t x1[32], const uint32_t d0[W], const uint32_t d1[W]) {
	uint32_t a[W][2], b[W][2], sum[9][2], diff[9][2];
	uint32_t borrow[2], nb[2], keep[2];
	uint16_t perm[W];
	int i;

	for(i = 0; i < W; i++)
		perm[i] = (uint16_t)i;
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, perm, W);
#endif
	for(i = 0; i < W; i++) {
		unsigned int j = perm[i];

		limb_a2b(rng, a[j], d0[j]);
		limb_a2b(rng, b[j], d1[j]);
	}
	{
		uint64_t c0 = 0, c1 = 0;

		for(i = 0; i < W; i++) {
			uint64_t x[2], y[2], s[2], cin[2];

			x[0] = a[i][0];
			x[1] = a[i][1];
			y[0] = b[i][0];
			y[1] = b[i][1];
			mp_crypto_mask_add64(rng, s, x, y);
			cin[0] = c0;
			cin[1] = c1;
			mp_crypto_mask_add64(rng, s, s, cin);
			sum[i][0] = (uint32_t)s[0];
			sum[i][1] = (uint32_t)s[1];
			c0 = s[0] >> 32;
			c1 = s[1] >> 32;
		}
		sum[8][0] = (uint32_t)c0;
		sum[8][1] = (uint32_t)c1;
	}
	borrow[0] = 0;
	borrow[1] = 0;
	for(i = 0; i < W; i++)
		sub_limb(rng, diff[i], borrow, sum[i], _n[i]);
	sub_limb(rng, diff[8], borrow, sum[8], 0);
	/* borrow is 1 when the sum is below n. Flip it and ask for the zero mask:
	 * all ones keeps the sum, zero keeps the difference. The bit stays shared. */
	nb[0] = borrow[0] ^ 1u;
	nb[1] = borrow[1];
	mp_crypto_mask_zero_mask(rng, keep, nb);
	for(i = 0; i < W; i++) {
		uint32_t inv[2], ks[2], kd[2];

		inv[0] = ~keep[0];
		inv[1] = keep[1];
		mp_crypto_mask_and(rng, ks, sum[i], keep);
		mp_crypto_mask_and(rng, kd, diff[i], inv);
		sum[i][0] = ks[0] ^ kd[0];
		sum[i][1] = ks[1] ^ kd[1];
		mp_crypto_wipe(inv, sizeof(inv));
		mp_crypto_wipe(ks, sizeof(ks));
		mp_crypto_wipe(kd, sizeof(kd));
	}
	for(i = 0; i < W; i++) {
		unsigned int o = (unsigned int)(28 - 4 * i);

		x0[o] = (uint8_t)(sum[i][0] >> 24);
		x0[o + 1] = (uint8_t)(sum[i][0] >> 16);
		x0[o + 2] = (uint8_t)(sum[i][0] >> 8);
		x0[o + 3] = (uint8_t)sum[i][0];
		x1[o] = (uint8_t)(sum[i][1] >> 24);
		x1[o + 1] = (uint8_t)(sum[i][1] >> 16);
		x1[o + 2] = (uint8_t)(sum[i][1] >> 8);
		x1[o + 3] = (uint8_t)sum[i][1];
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(sum, sizeof(sum));
	mp_crypto_wipe(diff, sizeof(diff));
	mp_crypto_wipe(borrow, sizeof(borrow));
	mp_crypto_wipe(nb, sizeof(nb));
	mp_crypto_wipe(keep, sizeof(keep));
	mp_crypto_wipe(perm, sizeof(perm));
}

/* One blinded ladder. The scalar is one share, plus a random multiple of n. */
static void pt_share(struct _ecdsa_p256_ws *ws, pt *r, const uint32_t k[W], mp_crypto_mask_rng_t *rng) {
	uint8_t klong[36];
	uint32_t lam[W];
	pt g;

	sc_blind_k(klong, k, mp_crypto_mask_word(rng));
	fe_rand_nz(lam, rng);
	pt_rand_G(&g, lam);
	pt_mul_blind(ws, r, klong, &g);
	mp_crypto_wipe(klong, sizeof(klong));
	mp_crypto_wipe(lam, sizeof(lam));
	mp_crypto_wipe(&g, sizeof(g));
}

/* R = k0*G + k1*G. The two ladders commute; the shuffle picks which runs first. */
static void pt_two(struct _ecdsa_p256_ws *ws, pt *r, const uint32_t k0[W], const uint32_t k1[W], mp_crypto_mask_rng_t *rng) {
	pt a, b;
	const uint32_t *sc[2];
	pt *dst[2];
	unsigned int ord0 = 0, ord1 = 1;

	sc[0] = k0;
	sc[1] = k1;
	dst[0] = &a;
	dst[1] = &b;
#if MP_CRYPTO_SCA_SHUFFLE
	{
		uint16_t perm[2];

		mp_crypto_mask_shuffle(rng, perm, 2);
		ord0 = perm[0];
		ord1 = perm[1];
	}
#endif
	pt_share(ws, dst[ord0], sc[ord0], rng);
	pt_share(ws, dst[ord1], sc[ord1], rng);
	pt_add_jj(ws, r, &a, &b);
	mp_crypto_wipe(&a, sizeof(a));
	mp_crypto_wipe(&b, sizeof(b));
}

/* Affine x||y of d0*G + d1*G. 0 when the sum is the point at infinity. */
static int pub_from_shares(struct _ecdsa_p256_ws *ws, const uint32_t d0[W], const uint32_t d1[W], uint8_t *out, mp_crypto_mask_rng_t *rng) {
	pt sum;
	uint32_t x[W], y[W];
	int ok;

	pt_two(ws, &sum, d0, d1, rng);
	ok = (int)mp_ct_public((uint32_t)pt_x(ws, x, &sum));
	if(ok) {
		fe_mul(y, sum.y, _f[0]);
		fe_mul(y, y, _f[1]);
		mp_crypto_bn_to_be(out, 32, x, W);
		mp_crypto_bn_to_be(out + 32, 32, y, W);
	}
	mp_crypto_wipe(&sum, sizeof(sum));
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(y, sizeof(y));
	return(ok);
}
#endif

/* RFC 6979 sections 3.2 and 3.6, HMAC-SHA-256, qlen = hlen = 256.
 * extra is the additional input, or empty. Eight rounds always run and the
 * first k in 1..n-1 is kept, which is the k the RFC would have returned.
 * With MP_CRYPTO_SCA, K, V and x are Boolean shares through every HMAC.
 * x0 and x1 are the stored sharing of int2octets(d); they are not split
 * from a clear scalar. The accept bit is the only unmasked bit of a
 * candidate. The accepted shares are converted to additive residues mod n
 * and returned in k0, k1; the function returns 0 when none was accepted or
 * the conversion cannot run. A missing generator does the same. */
#ifdef MP_CRYPTO_SCA
static int rfc6979(uint32_t k0[W], uint32_t k1[W], const uint8_t xshare0[32], const uint8_t xshare1[32], const uint8_t digest[32], const uint8_t *extra, unsigned int extralen, mp_crypto_mask_rng_t *rng)
#else
static void rfc6979(uint32_t k[W], const uint8_t priv[32], const uint8_t digest[32], const uint8_t *extra, unsigned int extralen)
#endif
{
#ifdef MP_CRYPTO_SCA
	uint8_t v0[32], v1[32], K0[32], K1[32], x0[32], x1[32], h1[32];
	uint8_t m0[129], m1[129], t0[32], t1[32], ones[32], sep;
	uint32_t acc[W][2], cand[W][2], words[W];
	uint32_t b0[W], b1[W];
	uint32_t taken = 0;
	unsigned int blen, elen;
	int guard, i, accepted = 0;

	mp_crypto_bn_zero(k0, W);
	mp_crypto_bn_zero(k1, W);
	if(!rng)
		return(0);
	if(extralen > 32)
		extralen = 32;
	elen = (extra && extralen) ? extralen : 0;
	mp_crypto_bn_from_be(words, W, digest, 32);
	sc_reduce(words, words);
	mp_crypto_bn_to_be(h1, 32, words, W);
	memcpy(x0, xshare0, 32);
	memcpy(x1, xshare1, 32);
	memset(ones, 0x01, 32);
	b_split(rng, v0, v1, ones, 32);
	memset(K0, 0, 32);
	mp_crypto_mask_fill(rng, K1, 32);
	for(i = 0; i < 32; i++)
		K0[i] = K1[i];
	b_refresh(rng, K0, K1, 32);
	sep = 0x00;
	put_sec(rng, m0, m1, 0, v0, v1, 32);
	put_pub(rng, m0, m1, 32, &sep, 1);
	put_sec(rng, m0, m1, 33, x0, x1, 32);
	put_pub(rng, m0, m1, 65, h1, 32);
	blen = 97;
	if(elen) {
		put_pub(rng, m0, m1, 97, extra, elen);
		blen += elen;
	}
	hmac256(rng, K0, K1, m0, m1, blen, t0, t1);
	memcpy(K0, t0, 32);
	memcpy(K1, t1, 32);
	b_refresh(rng, v0, v1, 32);
	hmac256(rng, K0, K1, v0, v1, 32, t0, t1);
	memcpy(v0, t0, 32);
	memcpy(v1, t1, 32);
	sep = 0x01;
	put_sec(rng, m0, m1, 0, v0, v1, 32);
	put_pub(rng, m0, m1, 32, &sep, 1);
	put_sec(rng, m0, m1, 33, x0, x1, 32);
	put_pub(rng, m0, m1, 65, h1, 32);
	if(elen)
		put_pub(rng, m0, m1, 97, extra, elen);
	hmac256(rng, K0, K1, m0, m1, blen, t0, t1);
	memcpy(K0, t0, 32);
	memcpy(K1, t1, 32);
	b_refresh(rng, v0, v1, 32);
	hmac256(rng, K0, K1, v0, v1, 32, t0, t1);
	memcpy(v0, t0, 32);
	memcpy(v1, t1, 32);
	for(i = 0; i < W; i++) {
		acc[i][0] = 0;
		acc[i][1] = 0;
	}
	sep = 0x00;
	for(guard = 0; guard < 8; guard++) {
		uint32_t ok;

		b_refresh(rng, v0, v1, 32);
		hmac256(rng, K0, K1, v0, v1, 32, t0, t1);
		memcpy(v0, t0, 32);
		memcpy(v1, t1, 32);
		v_limbs(cand, v0, v1);
		ok = k_accept(rng, cand);
		limb_cmov(acc, cand, ok & (taken ^ 1u));
		taken |= ok;
		put_sec(rng, m0, m1, 0, v0, v1, 32);
		put_pub(rng, m0, m1, 32, &sep, 1);
		hmac256(rng, K0, K1, m0, m1, 33, t0, t1);
		memcpy(K0, t0, 32);
		memcpy(K1, t1, 32);
		b_refresh(rng, v0, v1, 32);
		hmac256(rng, K0, K1, v0, v1, 32, t0, t1);
		memcpy(v0, t0, 32);
		memcpy(v1, t1, 32);
		mp_crypto_wipe(cand, sizeof(cand));
	}
	if(mp_ct_public(taken)) {
		for(i = 0; i < W; i++) {
			b0[i] = acc[i][0];
			b1[i] = acc[i][1];
		}
		if(shares_mod_n(rng, k0, k1, b0, b1, W, 256))
			accepted = 1;
	}
	if(!accepted) {
		mp_crypto_bn_zero(k0, W);
		mp_crypto_bn_zero(k1, W);
	}
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(v0, sizeof(v0));
	mp_crypto_wipe(v1, sizeof(v1));
	mp_crypto_wipe(K0, sizeof(K0));
	mp_crypto_wipe(K1, sizeof(K1));
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(h1, sizeof(h1));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(ones, sizeof(ones));
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(words, sizeof(words));
	return(accepted);
#else
	uint8_t v[32], K[32], h1[32];
	uint8_t block[32 + 1 + 32 + 32 + 32];
	uint32_t t[W];
	uint32_t taken = 0;
	unsigned int blen;
	int guard;
	int bad = 0;

	if(extralen > 32)
		extralen = 32;
	mp_crypto_bn_from_be(t, W, digest, 32);
	sc_reduce(t, t);
	mp_crypto_bn_to_be(h1, 32, t, W);
	memset(v, 0x01, 32);
	memset(K, 0x00, 32);
	memcpy(block, v, 32);
	block[32] = 0x00;
	memcpy(block + 33, priv, 32);
	memcpy(block + 65, h1, 32);
	blen = 97;
	if(extra && extralen) {
		memcpy(block + 97, extra, extralen);
		blen += extralen;
	}
	bad |= mp_crypto_hmac("SHA256", K, 32, block, blen, K) != 32;
	bad |= mp_crypto_hmac("SHA256", K, 32, v, 32, v) != 32;
	memcpy(block, v, 32);
	block[32] = 0x01;
	bad |= mp_crypto_hmac("SHA256", K, 32, block, blen, K) != 32;
	bad |= mp_crypto_hmac("SHA256", K, 32, v, 32, v) != 32;
	mp_crypto_bn_zero(k, W);
	for(guard = 0; guard < 8; guard++) {
		uint32_t cand[W], tmp[W];
		uint32_t br, ok;

		bad |= mp_crypto_hmac("SHA256", K, 32, v, 32, v) != 32;
		mp_crypto_bn_from_be(cand, W, v, 32);
		br = mp_crypto_bn_sub(tmp, cand, _n, W);
		ok = (w_is_zero(cand) ^ 1u) & br;
		w_cmov(k, cand, ok & (taken ^ 1u));
		taken |= ok;
		memcpy(block, v, 32);
		block[32] = 0x00;
		bad |= mp_crypto_hmac("SHA256", K, 32, block, 33, K) != 32;
		bad |= mp_crypto_hmac("SHA256", K, 32, v, 32, v) != 32;
		mp_crypto_wipe(cand, sizeof(cand));
		mp_crypto_wipe(tmp, sizeof(tmp));
	}
	if(bad)
		mp_crypto_bn_zero(k, W);
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(K, sizeof(K));
	mp_crypto_wipe(h1, sizeof(h1));
	mp_crypto_wipe(block, sizeof(block));
	mp_crypto_wipe(t, sizeof(t));
#endif
}

#ifdef MP_CRYPTO_SCA
/* d0 || d1 || x0 || x1 || public key. Limb images, then the encoding shares. */
#define _D0 0
#define _D1 32
#define _X0 64
#define _X1 96
#define _PK 128

static void _load_shares(const uint8_t *priv, uint32_t d0[W], uint32_t d1[W], uint8_t x0[32], uint8_t x1[32], uint8_t pub[64]) {
	memcpy(d0, priv + _D0, 32);
	memcpy(d1, priv + _D1, 32);
	memcpy(x0, priv + _X0, 32);
	memcpy(x1, priv + _X1, 32);
	memcpy(pub, priv + _PK, 64);
}

/* One copy into priv. The scratch is the only place the new shares meet. */
static void _commit_shares(uint8_t *priv, const uint32_t d0[W], const uint32_t d1[W], const uint8_t x0[32], const uint8_t x1[32], const uint8_t pub[64]) {
	uint8_t out[MP_CRYPTO_ECDSA_P256_PRIV];

	memcpy(out + _D0, d0, 32);
	memcpy(out + _D1, d1, 32);
	memcpy(out + _X0, x0, 32);
	memcpy(out + _X1, x1, 32);
	memcpy(out + _PK, pub, 64);
	memcpy(priv, out, sizeof(out));
	mp_crypto_wipe(out, sizeof(out));
}

/* Reduce Boolean limb shares and store the masked key. pub may be NULL.
 * Writes nothing when the scalar is 0, the point is infinity, or the wide
 * conversion refuses. The encoding is rebuilt from the additive shares. */
static mp_ret_t seal(struct _ecdsa_p256_ws *ws, mp_crypto_mask_rng_t *rng, const uint32_t *limb0, const uint32_t *limb1, unsigned int vwords, unsigned int bits, uint8_t *priv, uint8_t *pub) {
	uint32_t d0[W], d1[W];
	uint8_t x0[32], x1[32], pk[64];
	mp_ret_t ret = FALSE;

	if(!shares_mod_n(rng, d0, d1, limb0, limb1, vwords, bits))
		goto out;
	arith_to_be(rng, x0, x1, d0, d1);
	if(mp_ct_public(be_shares_zero(rng, x0, x1)))
		goto out;
	if(!pub_from_shares(ws, d0, d1, pk, rng))
		goto out;
	_commit_shares(priv, d0, d1, x0, x1, pk);
	if(pub)
		memcpy(pub, pk, 64);
	ret = TRUE;
out:
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(pk, sizeof(pk));
	return(ret);
}
#endif

#ifndef MP_CRYPTO_SCA
/* 0 when d is 0 or d >= n. The subtraction visits every word either way. */
static int load_priv(uint32_t d[W], const uint8_t priv[32]) {
	uint32_t tmp[W];
	uint32_t br;

	mp_crypto_bn_from_be(d, W, priv, 32);
	br = mp_crypto_bn_sub(tmp, d, _n, W);
	mp_crypto_wipe(tmp, sizeof(tmp));
	/* an invalid key is refused: the caller sees that outcome anyway */
	if(mp_ct_public(w_is_zero(d) | (br ^ 1u)))
		return(0);
	return(1);
}
#endif

static void _wipe(struct _ecdsa_p256_ws *ws) {
	mp_crypto_wipe(_f, sizeof(_f));
	mp_crypto_wipe(&_R, sizeof(_R));
	mp_crypto_wipe(&_T, sizeof(_T));
	mp_crypto_wipe(&_Q, sizeof(_Q));
	mp_crypto_wipe(&_g_add, sizeof(_g_add));
	mp_crypto_wipe(&_g_dbl, sizeof(_g_dbl));
	mp_crypto_wipe(&_g_inf, sizeof(_g_inf));
	mp_crypto_wipe(&_g_q, sizeof(_g_q));
	mp_crypto_bn_clean();
}

#ifndef MP_CRYPTO_SCA
/* seedlen is the caller's length. A short seed is the first 32 bytes, one
 * subtract, which is mod n because the integer is below 2n. A longer seed
 * is reduced as 16 words, 512 steps, whatever the exact length in 40..64. */
static void seed_to_d(uint32_t d[W], const uint8_t *seed, unsigned int seedlen) {
	if(seedlen < 40) {
		mp_crypto_bn_from_be(d, W, seed, 32);
		sc_reduce(d, d);
		return;
	}
	{
		uint32_t wide[16];
		unsigned int n = seedlen;

		if(n > 64)
			n = 64;
		mp_crypto_bn_from_be(wide, 16, seed, n);
		mp_crypto_bn_mod(d, wide, 16, _n, W);
		mp_crypto_wipe(wide, sizeof(wide));
	}
}

static void _public_from_d(struct _ecdsa_p256_ws *ws, const uint32_t d[W], uint8_t *out) {
	uint8_t k[32];
	pt g, r;

	mp_crypto_bn_to_be(k, 32, d, W);
	pt_affine_G(&g);
	pt_mul(ws, &r, k, &g);
	pt_x(ws, _f[12], &r);
	/* pt_x left Z^{-2} in _f[1] and Z^{-1} in _f[0]; y = Y * Z^{-3} */
	fe_mul(_f[13], r.y, _f[0]);
	fe_mul(_f[13], _f[13], _f[1]);
	mp_crypto_bn_to_be(out, 32, _f[12], W);
	mp_crypto_bn_to_be(out + 32, 32, _f[13], W);
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(&g, sizeof(g));
	mp_crypto_wipe(&r, sizeof(r));
}
#endif

static mp_ret_t _ecdsa_p256_keypair_locked(struct _ecdsa_p256_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	if(!seed || !priv || !pub || seedlen < 32)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	{
		mp_crypto_mask_rng_t rng;
		uint8_t b0[64], b1[64];
		uint32_t limb0[16], limb1[16];
		unsigned int n, vwords;
		mp_ret_t ret;

		if(mp_crypto_mask_start(&rng) != TRUE)
			return(FALSE);
		n = seedlen < 40u ? 32u : seedlen;
		if(n > 64u)
			n = 64u;
		b_split(&rng, b0, b1, seed, n);
		vwords = (n + 3u) >> 2;
		bytes_to_limbs(limb0, limb1, b0, b1, n, vwords);
		ret = seal(ws, &rng, limb0, limb1, vwords, n << 3, priv, pub);
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(b0, sizeof(b0));
		mp_crypto_wipe(b1, sizeof(b1));
		mp_crypto_wipe(limb0, sizeof(limb0));
		mp_crypto_wipe(limb1, sizeof(limb1));
		return(ret);
	}
#else
	{
		uint32_t d[W];
		uint8_t pk[64];

		seed_to_d(d, seed, seedlen);
		/* a seed that collapses to 0 is refused; the caller sees that */
		if(mp_ct_public(w_is_zero(d))) {
			mp_crypto_wipe(d, sizeof(d));
			return(FALSE);
		}
		_public_from_d(ws, d, pk);
		mp_crypto_bn_to_be(priv, 32, d, W);
		memcpy(pub, pk, 64);
		mp_crypto_wipe(d, sizeof(d));
		mp_crypto_wipe(pk, sizeof(pk));
		return(TRUE);
	}
#endif
}


/**
 * @brief Key pair from a seed
 *
 * 32 to 39 bytes use the first 32, reduced mod n. 40 or more use the first
 * min(seedlen, 64) bytes as a big-endian integer mod n. A seed that
 * collapses to 0 is refused. With MP_CRYPTO_SCA, priv is the masked layout
 * and this needs mask entropy; none leaves priv unwritten.
 *
 * @param[in] seed Seed bytes
 * @param[in] seedlen Length of seed, at least 32
 * @param[out] priv MP_CRYPTO_ECDSA_P256_PRIV bytes
 * @param[out] pub 64 bytes, x then y
 * @return FALSE when the seed is shorter than 32, reduces to 0, or no mask entropy is available
 */
mp_ret_t mp_crypto_ecdsa_p256_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _ecdsa_p256_ws *ws;
	mp_ret_t ret;

	key = mp_crypto_pool_take(&_ecdsa_p256_pool, &slot);
	ws = &_ecdsa_p256_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_up();
#endif
	ret = _ecdsa_p256_keypair_locked(ws, seed, seedlen, priv, pub);
	_wipe(ws);
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_ecdsa_p256_pool, slot, key);
	return(ret);
}

static void _ecdsa_p256_public_locked(struct _ecdsa_p256_ws *ws, const void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	/* Stored with the shares, so this does not multiply by d. */
	(void)ws;
	memcpy(pub, (const uint8_t *)priv + _PK, 64);
#else
	uint32_t d[W];

	mp_crypto_bn_from_be(d, W, priv, 32);
	_public_from_d(ws, d, pub);
	mp_crypto_wipe(d, sizeof(d));
#endif
}



/**
 * @brief Public key, x then y, 32 bytes each
 */
void mp_crypto_ecdsa_p256_public(const void *priv, void *pub) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _ecdsa_p256_ws *ws;

	key = mp_crypto_pool_take(&_ecdsa_p256_pool, &slot);
	ws = &_ecdsa_p256_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_up();
#endif
	_ecdsa_p256_public_locked(ws, priv, pub);
	_wipe(ws);
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_ecdsa_p256_pool, slot, key);
}

static mp_ret_t _ecdsa_p256_import_locked(struct _ecdsa_p256_ws *ws, const uint8_t *raw, uint8_t *priv) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	uint8_t b0[32], b1[32];
	uint32_t limb0[W], limb1[W], limb[W][2];
	mp_ret_t ret;
	int i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	b_split(&rng, b0, b1, raw, 32);
	bytes_to_limbs(limb0, limb1, b0, b1, 32, W);
	for(i = 0; i < W; i++) {
		limb[i][0] = limb0[i];
		limb[i][1] = limb1[i];
	}
	/* 0 < d < n. Only this bit is opened; an out-of-range scalar is not reduced. */
	if(!k_accept(&rng, limb)) {
		mp_crypto_mask_stop(&rng);
		mp_crypto_wipe(b0, sizeof(b0));
		mp_crypto_wipe(b1, sizeof(b1));
		mp_crypto_wipe(limb0, sizeof(limb0));
		mp_crypto_wipe(limb1, sizeof(limb1));
		mp_crypto_wipe(limb, sizeof(limb));
		return(FALSE);
	}
	ret = seal(ws, &rng, limb0, limb1, W, 256, priv, NULL);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(limb0, sizeof(limb0));
	mp_crypto_wipe(limb1, sizeof(limb1));
	mp_crypto_wipe(limb, sizeof(limb));
	return(ret);
#else
	(void)ws;
	memcpy(priv, raw, 32);
	return(TRUE);
#endif
}

static mp_ret_t _ecdsa_p256_export_locked(const uint8_t *priv, uint8_t *raw) {
#ifdef MP_CRYPTO_SCA
	uint32_t d0[W], d1[W], d[W];

	/* Adding the shares is the unmasking this export exists to perform. */
	memcpy(d0, priv + _D0, 32);
	memcpy(d1, priv + _D1, 32);
	sc_add(d, d0, d1);
	mp_crypto_bn_to_be(raw, 32, d, W);
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(d, sizeof(d));
	return(TRUE);
#else
	memcpy(raw, priv, 32);
	return(TRUE);
#endif
}

/**
 * @brief 32-byte scalar to the stored private key
 *
 * Without MP_CRYPTO_SCA this copies. With it, priv holds additive shares,
 * Boolean shares of the 32-byte encoding, and the public key. A scalar of
 * 0 or not below n is refused, as is a missing mask entropy, and priv is
 * not written.
 *
 * @param[in] raw32 32-byte big-endian scalar
 * @param[out] priv MP_CRYPTO_ECDSA_P256_PRIV bytes
 * @return FALSE when a pointer is missing, the scalar is unusable, or no mask entropy is available
 */
mp_ret_t mp_crypto_ecdsa_p256_priv_import(const void *raw32, void *priv) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _ecdsa_p256_ws *ws;
	mp_ret_t ret;

	if(!raw32 || !priv)
		return(FALSE);
	key = mp_crypto_pool_take(&_ecdsa_p256_pool, &slot);
	ws = &_ecdsa_p256_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_up();
#endif
	ret = _ecdsa_p256_import_locked(ws, raw32, priv);
	_wipe(ws);
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_ecdsa_p256_pool, slot, key);
	return(ret);
}

/**
 * @brief Stored private key to the 32-byte scalar
 *
 * Without MP_CRYPTO_SCA this copies. With it, the additive shares are added mod n.
 *
 * @param[in] priv MP_CRYPTO_ECDSA_P256_PRIV bytes
 * @param[out] raw32 32 bytes
 * @return FALSE when a pointer is missing
 */
mp_ret_t mp_crypto_ecdsa_p256_priv_export(const void *priv, void *raw32) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _ecdsa_p256_ws *ws;
	mp_ret_t ret;

	if(!priv || !raw32)
		return(FALSE);
	key = mp_crypto_pool_take(&_ecdsa_p256_pool, &slot);
	ws = &_ecdsa_p256_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_up();
#endif
	ret = _ecdsa_p256_export_locked(priv, raw32);
	_wipe(ws);
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_ecdsa_p256_pool, slot, key);
	return(ret);
}

/* 1 when the two ranges share a byte. Pointers are converted to integers so the comparison is defined. */
static int _overlap(const void *a, size_t na, const void *b, size_t nb) {
	uintptr_t aa = (uintptr_t)a, bb = (uintptr_t)b;

	if(!a || !b)
		return(1);
	if(aa <= bb)
		return((bb - aa) < na);
	return((aa - bb) < nb);
}

static unsigned int _ecdsa_p256_sign_locked(struct _ecdsa_p256_ws *ws, mp_crypto_lock_t *bn, const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	const uint8_t *keyb = priv;
#ifndef MP_CRYPTO_ECDSA_VERIFY_SIGNED
	(void)bn;
#endif
	uint8_t digest[32], kbe[32], extra[32];
	uint32_t e[W], r[W], s[W];
#ifndef MP_CRYPTO_SCA
	uint32_t d[W], k[W];
#endif
	unsigned int extralen = 0;
	unsigned int ret = 0;
	pt g, point;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	uint32_t d0[W], d1[W], k0[W], k1[W];
	uint8_t x0[32], x1[32], pk[64];
	int rng_on = 0;
#endif

	if(!priv || !priv_out || !sig || (len && !msg))
		goto out;
#ifndef MP_CRYPTO_SCA
	if(priv_out != priv)
		memcpy(priv_out, priv, MP_CRYPTO_ECDSA_P256_PRIV);
	keyb = priv_out;
#endif
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		goto out;
	rng_on = 1;
	_load_shares(keyb, d0, d1, x0, x1, pk);
	/* a zero scalar is refused; the caller sees that */
	if(be_shares_zero(&rng, x0, x1))
		goto out;
	shares_refresh(&rng, d0, d1, x0, x1);
#else
	if(!load_priv(d, keyb))
		goto out;
#endif
	mp_crypto_sha256(msg, len, digest);
	hash_int(e, digest);
#ifndef MP_CRYPTO_ECDSA_DETERMINISTIC
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	/* A failed draw leaves extralen at 0: pure RFC 6979, not a refused signature. */
	if(mp_crypto_rng_bytes(extra, sizeof(extra)) == TRUE)
		extralen = sizeof(extra);
#endif
#endif
#ifdef MP_CRYPTO_SCA
	if(!rfc6979(k0, k1, x0, x1, digest, extralen ? extra : NULL, extralen, &rng))
		goto out;
	pt_two(ws, &point, k0, k1, &rng);
#else
	mp_crypto_bn_to_be(kbe, 32, d, W);
	rfc6979(k, kbe, digest, extralen ? extra : NULL, extralen);
	if(mp_ct_public(w_is_zero(k)))
		goto out;
	mp_crypto_bn_to_be(kbe, 32, k, W);
	pt_affine_G(&g);
	pt_mul(ws, &point, kbe, &g);
#endif
	/* r and s are the signature */
	if(!mp_ct_public((uint32_t)pt_x(ws, r, &point)))
		goto out;
	sc_reduce(r, r);
	mp_ct_public_mem(r, sizeof(r));
	if(w_is_zero(r))
		goto out;
#ifdef MP_CRYPTO_SCA
	s_blinded(ws, s, k0, k1, r, d0, d1, e, &rng);
#else
	sc_inv(_f[14], k);
	sc_mul(_f[15], r, d);
	sc_add(_f[15], _f[15], e);
	sc_mul(s, _f[14], _f[15]);
#endif
	mp_ct_public_mem(s, sizeof(s));
	if(w_is_zero(s))
		goto out;
	mp_crypto_bn_to_be(sig, 32, r, W);
	mp_crypto_bn_to_be(sig + 32, 32, s, W);
#ifdef MP_CRYPTO_ECDSA_TEST_FAULT
	if(mp_crypto_ecdsa_p256_test_fault)
		mp_crypto_ecdsa_p256_test_fault(sig);
#endif
#ifdef MP_CRYPTO_ECDSA_VERIFY_SIGNED
	{
#ifdef MP_CRYPTO_SCA
		if(_ecdsa_p256_verify_locked(ws, bn, pk, msg, len, sig, MP_CRYPTO_ECDSA_P256_SIG) != YES) {
			mp_crypto_wipe(sig, MP_CRYPTO_ECDSA_P256_SIG);
			goto out;
		}
#else
		uint8_t pub[64];

		_ecdsa_p256_public_locked(ws, keyb, pub);
		if(_ecdsa_p256_verify_locked(ws, bn, pub, msg, len, sig, MP_CRYPTO_ECDSA_P256_SIG) != YES) {
			mp_crypto_wipe(sig, MP_CRYPTO_ECDSA_P256_SIG);
			mp_crypto_wipe(pub, sizeof(pub));
			goto out;
		}
		mp_crypto_wipe(pub, sizeof(pub));
#endif
	}
#endif
#ifdef MP_CRYPTO_SCA
	_commit_shares(priv_out, d0, d1, x0, x1, pk);
#endif
	ret = MP_CRYPTO_ECDSA_P256_SIG;
out:
	mp_crypto_wipe(digest, sizeof(digest));
	mp_crypto_wipe(kbe, sizeof(kbe));
	mp_crypto_wipe(extra, sizeof(extra));
#ifndef MP_CRYPTO_SCA
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(k, sizeof(k));
#endif
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(&g, sizeof(g));
	mp_crypto_wipe(&point, sizeof(point));
#ifdef MP_CRYPTO_SCA
	if(rng_on)
		mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(pk, sizeof(pk));
#endif
	return(ret);
}



/**
 * @brief Sign, r and s concatenated
 *
 * The nonce is RFC 6979. With the RNG module built and
 * MP_CRYPTO_ECDSA_DETERMINISTIC unset, 32 fresh bytes are the section 3.6
 * additional input; a missing RNG or a failed draw keeps the pure
 * deterministic nonce. When MP_CRYPTO_ECDSA_VERIFY_SIGNED is set, the
 * signature is checked against the public key and wiped if it does not match.
 * With MP_CRYPTO_SCA the nonce stays in shares: two blinded ladders compute
 * k0*G + k1*G, and the inversion opens (k0+k1)*b rather than k. s uses the
 * stored additive shares. On success the refreshed shares are written back
 * through priv in one pass. A caller that persists priv must persist a copy.
 * No entropy returns 0, writes no signature and leaves priv as it was.
 *
 * @param[in,out] priv MP_CRYPTO_ECDSA_P256_PRIV bytes. With MP_CRYPTO_SCA the refreshed shares are committed at the end of a successful call.
 * @return 64, or 0 when the private key is unusable, entropy is missing, or the check fails
 */
unsigned int mp_crypto_ecdsa_p256_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _ecdsa_p256_ws *ws;
	unsigned int ret;

	key = mp_crypto_pool_take(&_ecdsa_p256_pool, &slot);
	ws = &_ecdsa_p256_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_up();
#endif
	ret = _ecdsa_p256_sign_locked(ws, &bn, priv, (void *)priv, msg, len, sig);
	_wipe(ws);
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_ecdsa_p256_pool, slot, key);
	return(ret);
}

/**
 * @brief Sign into a second key slot
 *
 * Same signature as mp_crypto_ecdsa_p256_sign(). priv is only read. With
 * MP_CRYPTO_SCA the refreshed shares are written to priv_out and priv is
 * left as it was. Without it, priv is copied to priv_out and that copy is
 * signed. Overlapping priv, priv_out and sig is refused and nothing is written.
 *
 * @param[in] priv MP_CRYPTO_ECDSA_P256_PRIV bytes
 * @param[out] priv_out MP_CRYPTO_ECDSA_P256_PRIV bytes, not overlapping priv or sig
 * @return 64, or 0 when a pointer is missing, the buffers overlap, the key is unusable, entropy is missing, or the check fails
 */
unsigned int mp_crypto_ecdsa_p256_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _ecdsa_p256_ws *ws;
	unsigned int ret;

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	if(_overlap(priv, MP_CRYPTO_ECDSA_P256_PRIV, priv_out, MP_CRYPTO_ECDSA_P256_PRIV))
		return(0);
	if(_overlap(sig, MP_CRYPTO_ECDSA_P256_SIG, priv, MP_CRYPTO_ECDSA_P256_PRIV))
		return(0);
	if(_overlap(sig, MP_CRYPTO_ECDSA_P256_SIG, priv_out, MP_CRYPTO_ECDSA_P256_PRIV))
		return(0);
	key = mp_crypto_pool_take(&_ecdsa_p256_pool, &slot);
	ws = &_ecdsa_p256_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_up();
#endif
	ret = _ecdsa_p256_sign_locked(ws, &bn, priv, priv_out, msg, len, sig);
	_wipe(ws);
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_ecdsa_p256_pool, slot, key);
	return(ret);
}

static mp_bool_t _ecdsa_p256_verify_locked(struct _ecdsa_p256_ws *ws, mp_crypto_lock_t *bn, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	const uint8_t *in = sig;
	const uint8_t *pk = pub;
	uint8_t digest[32];
	uint32_t e[W], r[W], s[W], w[W], u1[W], u2[W], x[W], y[W], v[W];
	uint32_t bad;
	pt g, q, p1, p2;

	if(!pub || !sig || siglen != MP_CRYPTO_ECDSA_P256_SIG || (len && !msg))
		return(NO);
	mp_crypto_bn_from_be(x, W, pk, 32);
	mp_crypto_bn_from_be(y, W, pk + 32, 32);
	mp_crypto_bn_from_be(r, W, in, 32);
	mp_crypto_bn_from_be(s, W, in + 32, 32);
	bad = w_is_zero(r) | (w_lt(r, _n) ^ 1u);
	bad |= w_is_zero(s) | (w_lt(s, _n) ^ 1u);
	/* Same accept set as the old range and curve test: SEC1 3.2.2.1, cofactor 1.
	 * Weierstrass takes its own pool, then BN. This slot must not be holding BN. */
	mp_crypto_bn_leave(*bn);
	if(bad || mp_crypto_weierstrass_affine_ok(mp_crypto_weierstrass_p256(), pk, pk + 32) != YES) {
		*bn = mp_crypto_bn_enter();
		return(NO);
	}
	*bn = mp_crypto_bn_enter();
	mp_crypto_sha256(msg, len, digest);
	hash_int(e, digest);
	sc_inv(w, s);
	sc_mul(u1, e, w);
	sc_mul(u2, r, w);
	pt_affine_G(&g);
	{
		uint8_t be[32];

		mp_crypto_bn_to_be(be, 32, u1, W);
		pt_mul(ws, &p1, be, &g);
		pt_set_xy(&q, x, y);
		mp_crypto_bn_to_be(be, 32, u2, W);
		pt_mul(ws, &p2, be, &q);
		mp_crypto_wipe(be, sizeof(be));
	}
	if(!pt_x(ws, _f[12], &p2))
		return(NO);
	fe_mul(_f[13], p2.y, _f[0]);
	fe_mul(_f[13], _f[13], _f[1]);
	pt_set_xy(&_Q, _f[12], _f[13]);
	pt_add(ws, &p1, &p1, &_Q);
	if(!pt_x(ws, v, &p1))
		return(NO);
	sc_reduce(v, v);
	return(w_eq(v, r) ? YES : NO);
}



/**
 * @brief Check r||s against the public key x||y
 */
mp_bool_t mp_crypto_ecdsa_p256_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _ecdsa_p256_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&_ecdsa_p256_pool, &slot);
	ws = &_ecdsa_p256_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_up();
#endif
	ret = _ecdsa_p256_verify_locked(ws, &bn, pub, msg, len, sig, siglen);
	_wipe(ws);
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_ecdsa_p256_pool, slot, key);
	return(ret);
}

static unsigned int _ecdsa_p256_sign_fuse_locked(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	static mp_bool_t said;

	if(!sig || (len && !msg))
		return(0);
#ifdef MP_ARCH_ECDSA_P256
	unsigned int n;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_ECDSA_P256) != YES)
		return(0);
#endif
	n = mp_arch_ecdsa_p256_sign_fuse(fuse, wrapped, wrappedlen, msg, len, sig);
	if(!n && __atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("ECDSA P-256: the accelerator refused the fuse");
	}
	return(n);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("ECDSA P-256: this build has no fuse");
	}
	return(0);
#endif
}



/**
 * @brief Sign with a fuse slot
 *
 * A series that declares an ECDSA P-256 accelerator provides
 * mp_arch_ecdsa_p256_sign_fuse(). wrapped is the blob that arch defines.
 *
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_ECDSA_P256
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig 64 bytes
 * @return 64, or 0 when this series has no such accelerator
 */
unsigned int mp_crypto_ecdsa_p256_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	struct _ecdsa_p256_ws *ws;
	unsigned int ret;

	key = mp_crypto_pool_take(&_ecdsa_p256_pool, &slot);
	ws = &_ecdsa_p256_ws[slot];
	bn = mp_crypto_bn_enter();
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_up();
#endif
	ret = _ecdsa_p256_sign_fuse_locked(fuse, wrapped, wrappedlen, msg, len, sig);
	_wipe(ws);
#ifdef MP_CRYPTO_ECDSA_P256_ACCOUNT
	if(_ecdsa_p256_pool_slots[slot].depth == 1)
		_ecdsa_p256_account_down();
#endif
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_ecdsa_p256_pool, slot, key);
	return(ret);
}


/**@}*/

#endif
