/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_CIPHER_CAMELLIA

#include "camellia.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonCamellia Camellia

@ingroup mpCommon

@brief Camellia block cipher (RFC 3713), one block at a time

The caller owns the context. The software cipher below is the only
path: no series declares a Camellia accelerator.

S1 is the NTT construction s1(x) = h(g(f(x xor 0xC5))) xor 0x6E.
f and h are linear. g inverts in the composite basis of
GF(2^8)/(x^8+x^6+x^5+x^3+1); a fixed linear change of basis reaches
the polynomial basis, where the inverse is x^254 and 0 stays 0.
Six multiplications do that power. Each multiplication is ANDs and
XORs, so the address stream does not depend on the key or the block.
S2, S3 and S4 are rotations of S1, applied as lane rotates on the
same eight bytes. The round count follows the key length, which is
public. Subkey rotations are public constants from RFC 3713, including
the asymmetric k10 of a 128-bit key (low half of KL rotated by 60).

With MP_CRYPTO_SCA the same circuit runs on Boolean shares. A missing
mask entropy fails the operation; the plain circuit is not used.

@{
*/

/* Output bit b of each matrix is the XOR of the input bits set in the mask.
 * The index is the bit number 0..7, visited for every byte. It is not an
 * S-box index. */
static const uint8_t _cam_f_m[8] = { 0x14, 0x81, 0x48, 0x12, 0x21, 0x29, 0x82, 0x44 };
static const uint8_t _cam_h_m[8] = { 0x24, 0x88, 0x81, 0x22, 0x41, 0x12, 0x44, 0x4c };
static const uint8_t _cam_to_m[8] = { 0x09, 0x9c, 0xca, 0xa2, 0x24, 0x42, 0x22, 0x20 };
static const uint8_t _cam_from_m[8] = { 0x6d, 0xc0, 0x90, 0x6c, 0xb6, 0x80, 0xe0, 0x48 };
static const uint8_t _cam_sq_m[8] = { 0x71, 0xc0, 0xe2, 0xf0, 0x04, 0x90, 0xb8, 0xe0 };

static const uint64_t _cam_sigma[6] = {
	0xA09E667F3BCC908Bull,
	0xB67AE8584CAA73B2ull,
	0xC6EF372FE94F82BEull,
	0x54FF53A5F1D36F1Cull,
	0x10E527FADE682D1Dull,
	0xB05688C2B3E6C1FDull,
};

/* reg: 0 KL, 1 KR, 2 KA, 3 KB. Then the public rotation, then 1 for the
 * left half. RFC 3713 section 2.2. k10 of a 128-bit key is the low half. */
static const uint8_t _cam_kw128[] = {
	0, 0, 1, 0, 0, 0, 2, 111, 1, 2, 111, 0,
};
static const uint8_t _cam_kw256[] = {
	0, 0, 1, 0, 0, 0, 3, 111, 1, 3, 111, 0,
};
static const uint8_t _cam_ke128[] = {
	2, 30, 1, 2, 30, 0, 0, 77, 1, 0, 77, 0,
};
static const uint8_t _cam_ke256[] = {
	1, 30, 1, 1, 30, 0, 0, 60, 1, 0, 60, 0, 2, 77, 1, 2, 77, 0,
};
static const uint8_t _cam_k128[] = {
	2, 0, 1, 2, 0, 0, 0, 15, 1, 0, 15, 0, 2, 15, 1, 2, 15, 0,
	0, 45, 1, 0, 45, 0, 2, 45, 1, 0, 60, 0, 2, 60, 1, 2, 60, 0,
	0, 94, 1, 0, 94, 0, 2, 94, 1, 2, 94, 0, 0, 111, 1, 0, 111, 0,
};
static const uint8_t _cam_k256[] = {
	3, 0, 1, 3, 0, 0, 1, 15, 1, 1, 15, 0, 2, 15, 1, 2, 15, 0,
	3, 30, 1, 3, 30, 0, 0, 45, 1, 0, 45, 0, 2, 45, 1, 2, 45, 0,
	1, 60, 1, 1, 60, 0, 3, 60, 1, 3, 60, 0, 0, 77, 1, 0, 77, 0,
	1, 94, 1, 1, 94, 0, 2, 94, 1, 2, 94, 0, 0, 111, 1, 0, 111, 0,
};

static int _cam_started(const mp_crypto_camellia_t *ctx) {
	return(ctx && (ctx->rounds == 18u || ctx->rounds == 24u));
}

static uint64_t _cam_load64(const uint8_t *p) {
	return(((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) | ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32)
		| ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) | ((uint64_t)p[6] << 8) | (uint64_t)p[7]);
}

static void _cam_store64(uint8_t *p, uint64_t x) {
	p[0] = (uint8_t)(x >> 56);
	p[1] = (uint8_t)(x >> 48);
	p[2] = (uint8_t)(x >> 40);
	p[3] = (uint8_t)(x >> 32);
	p[4] = (uint8_t)(x >> 24);
	p[5] = (uint8_t)(x >> 16);
	p[6] = (uint8_t)(x >> 8);
	p[7] = (uint8_t)x;
}

/* lane is the public byte index, 0 the leftmost byte. */
static uint8_t _cam_byte(uint64_t x, unsigned int lane) {
	switch(lane) {
	case 0: return((uint8_t)(x >> 56));
	case 1: return((uint8_t)(x >> 48));
	case 2: return((uint8_t)(x >> 40));
	case 3: return((uint8_t)(x >> 32));
	case 4: return((uint8_t)(x >> 24));
	case 5: return((uint8_t)(x >> 16));
	case 6: return((uint8_t)(x >> 8));
	default: return((uint8_t)x);
	}
}

static uint64_t _cam_put(uint8_t b, unsigned int lane) {
	uint64_t v = b;

	switch(lane) {
	case 0: return(v << 56);
	case 1: return(v << 48);
	case 2: return(v << 40);
	case 3: return(v << 32);
	case 4: return(v << 24);
	case 5: return(v << 16);
	case 6: return(v << 8);
	default: return(v);
	}
}

static void _cam_load(uint32_t *p, uint64_t x) {
	unsigned int lane, bit;

	for(bit = 0; bit < 8u; bit++)
		p[bit] = 0;
	for(lane = 0; lane < 8u; lane++) {
		uint8_t b = _cam_byte(x, lane);

		p[0] |= (uint32_t)(b & 1u) << lane;
		p[1] |= (uint32_t)((b >> 1) & 1u) << lane;
		p[2] |= (uint32_t)((b >> 2) & 1u) << lane;
		p[3] |= (uint32_t)((b >> 3) & 1u) << lane;
		p[4] |= (uint32_t)((b >> 4) & 1u) << lane;
		p[5] |= (uint32_t)((b >> 5) & 1u) << lane;
		p[6] |= (uint32_t)((b >> 6) & 1u) << lane;
		p[7] |= (uint32_t)((b >> 7) & 1u) << lane;
	}
}

static uint64_t _cam_store(const uint32_t *p) {
	uint64_t x = 0;
	unsigned int lane;

	for(lane = 0; lane < 8u; lane++) {
		uint8_t b = (uint8_t)(((p[0] >> lane) & 1u)
			| (((p[1] >> lane) & 1u) << 1)
			| (((p[2] >> lane) & 1u) << 2)
			| (((p[3] >> lane) & 1u) << 3)
			| (((p[4] >> lane) & 1u) << 4)
			| (((p[5] >> lane) & 1u) << 5)
			| (((p[6] >> lane) & 1u) << 6)
			| (((p[7] >> lane) & 1u) << 7));

		x |= _cam_put(b, lane);
	}
	return(x);
}

static void _cam_apply(uint32_t *p, const uint8_t *m) {
	uint32_t a[8];
	unsigned int b, i;

	for(i = 0; i < 8u; i++)
		a[i] = p[i];
	for(b = 0; b < 8u; b++) {
		uint32_t x = 0;
		uint8_t bits = m[b];

		for(i = 0; i < 8u; i++) {
			uint32_t sel = 0u - (uint32_t)((bits >> i) & 1u);

			x ^= a[i] & sel;
		}
		p[b] = x;
	}
	mp_crypto_wipe(a, sizeof(a));
}

static void _cam_rot_lanes(uint32_t *p, uint32_t mask, unsigned int left) {
	uint32_t n[8];
	unsigned int i;

	for(i = 0; i < 8u; i++) {
		unsigned int src = left ? ((i + 7u) & 7u) : ((i + 1u) & 7u);

		n[i] = (p[i] & ~mask) | (p[src] & mask);
	}
	for(i = 0; i < 8u; i++)
		p[i] = n[i];
	mp_crypto_wipe(n, sizeof(n));
}

/* RFC 3713 P. Lane 0 is t1, the leftmost byte. One bit plane at a time. */
static void _cam_p(uint32_t *t) {
	uint32_t y[8];
	unsigned int bit;

	for(bit = 0; bit < 8u; bit++) {
		uint32_t w = t[bit];
		uint32_t b0 = (w >> 0) & 1u;
		uint32_t b1 = (w >> 1) & 1u;
		uint32_t b2 = (w >> 2) & 1u;
		uint32_t b3 = (w >> 3) & 1u;
		uint32_t b4 = (w >> 4) & 1u;
		uint32_t b5 = (w >> 5) & 1u;
		uint32_t b6 = (w >> 6) & 1u;
		uint32_t b7 = (w >> 7) & 1u;
		uint32_t y0 = b0 ^ b2 ^ b3 ^ b5 ^ b6 ^ b7;
		uint32_t y1 = b0 ^ b1 ^ b3 ^ b4 ^ b6 ^ b7;
		uint32_t y2 = b0 ^ b1 ^ b2 ^ b4 ^ b5 ^ b7;
		uint32_t y3 = b1 ^ b2 ^ b3 ^ b4 ^ b5 ^ b6;
		uint32_t y4 = b0 ^ b1 ^ b5 ^ b6 ^ b7;
		uint32_t y5 = b1 ^ b2 ^ b4 ^ b6 ^ b7;
		uint32_t y6 = b2 ^ b3 ^ b4 ^ b5 ^ b7;
		uint32_t y7 = b0 ^ b3 ^ b4 ^ b5 ^ b6;

		y[bit] = y0 | (y1 << 1) | (y2 << 2) | (y3 << 3) | (y4 << 4) | (y5 << 5) | (y6 << 6) | (y7 << 7);
	}
	for(bit = 0; bit < 8u; bit++)
		t[bit] = y[bit];
	mp_crypto_wipe(y, sizeof(y));
}

static void _cam_sq(uint32_t *dst, const uint32_t *src) {
	uint32_t t[8];
	unsigned int i;

	for(i = 0; i < 8u; i++)
		t[i] = src[i];
	_cam_apply(t, _cam_sq_m);
	for(i = 0; i < 8u; i++)
		dst[i] = t[i];
	mp_crypto_wipe(t, sizeof(t));
}

/* n is a public rotation from the RFC tables. */
static void _cam_rot128(uint64_t *hi, uint64_t *lo, unsigned int n) {
	uint64_t h = *hi;
	uint64_t l = *lo;

	switch(n) {
	case 0:
		break;
	case 15:
		*hi = (h << 15) | (l >> 49);
		*lo = (l << 15) | (h >> 49);
		break;
	case 30:
		*hi = (h << 30) | (l >> 34);
		*lo = (l << 30) | (h >> 34);
		break;
	case 45:
		*hi = (h << 45) | (l >> 19);
		*lo = (l << 45) | (h >> 19);
		break;
	case 60:
		*hi = (h << 60) | (l >> 4);
		*lo = (l << 60) | (h >> 4);
		break;
	case 77:
		*hi = (l << 13) | (h >> 51);
		*lo = (h << 13) | (l >> 51);
		break;
	case 94:
		*hi = (l << 30) | (h >> 34);
		*lo = (h << 30) | (l >> 34);
		break;
	case 111:
		*hi = (l << 47) | (h >> 17);
		*lo = (h << 47) | (l >> 17);
		break;
	default:
		*hi = 0;
		*lo = 0;
		break;
	}
	mp_crypto_wipe(&h, sizeof(h));
	mp_crypto_wipe(&l, sizeof(l));
}

static void _cam_xor_const(uint32_t *p, uint8_t c) {
	unsigned int i;

	for(i = 0; i < 8u; i++)
		p[i] ^= 0xFFu & (0u - (uint32_t)((c >> i) & 1u));
}

#ifndef MP_CRYPTO_SCA

static void _cam_mul(uint32_t *dst, const uint32_t *a, const uint32_t *b) {
	uint32_t pp[15];
	uint32_t out[8];
	unsigned int i, k;

	for(k = 0; k < 15u; k++) {
		uint32_t acc = 0;

		for(i = 0; i < 8u; i++) {
			if(i <= k && (k - i) < 8u)
				acc ^= a[i] & b[k - i];
		}
		pp[k] = acc;
	}
	for(k = 14; k >= 8u; k--) {
		pp[k - 8u] ^= pp[k];
		pp[k - 5u] ^= pp[k];
		pp[k - 3u] ^= pp[k];
		pp[k - 2u] ^= pp[k];
	}
	for(i = 0; i < 8u; i++)
		out[i] = pp[i];
	for(i = 0; i < 8u; i++)
		dst[i] = out[i];
	mp_crypto_wipe(pp, sizeof(pp));
	mp_crypto_wipe(out, sizeof(out));
}

static void _cam_inv(uint32_t *p) {
	uint32_t x2[8], x4[8], x8[8], x16[8], x32[8], x64[8], x128[8], acc[8];
	unsigned int i;

	_cam_sq(x2, p);
	_cam_sq(x4, x2);
	_cam_sq(x8, x4);
	_cam_sq(x16, x8);
	_cam_sq(x32, x16);
	_cam_sq(x64, x32);
	_cam_sq(x128, x64);
	_cam_mul(acc, x128, x64);
	_cam_mul(acc, acc, x32);
	_cam_mul(acc, acc, x16);
	_cam_mul(acc, acc, x8);
	_cam_mul(acc, acc, x4);
	_cam_mul(acc, acc, x2);
	for(i = 0; i < 8u; i++)
		p[i] = acc[i];
	mp_crypto_wipe(x2, sizeof(x2));
	mp_crypto_wipe(x4, sizeof(x4));
	mp_crypto_wipe(x8, sizeof(x8));
	mp_crypto_wipe(x16, sizeof(x16));
	mp_crypto_wipe(x32, sizeof(x32));
	mp_crypto_wipe(x64, sizeof(x64));
	mp_crypto_wipe(x128, sizeof(x128));
	mp_crypto_wipe(acc, sizeof(acc));
}

static void _cam_s1(uint32_t *p) {
	_cam_xor_const(p, 0xC5u);
	_cam_apply(p, _cam_f_m);
	_cam_apply(p, _cam_to_m);
	_cam_inv(p);
	_cam_apply(p, _cam_from_m);
	_cam_apply(p, _cam_h_m);
	_cam_xor_const(p, 0x6Eu);
}

/* Lanes 3 and 6 are S4 (rotate the input). After S1, lanes 1 and 4 are S2
 * and lanes 2 and 5 are S3. */
static void _cam_sbox_p(uint32_t *p) {
	_cam_rot_lanes(p, 0x48u, 1u);
	_cam_s1(p);
	_cam_rot_lanes(p, 0x12u, 1u);
	_cam_rot_lanes(p, 0x24u, 0u);
	_cam_p(p);
}

static uint64_t _cam_f(uint64_t x, uint64_t ke) {
	uint32_t p[8];
	uint64_t y;

	_cam_load(p, x ^ ke);
	_cam_sbox_p(p);
	y = _cam_store(p);
	mp_crypto_wipe(p, sizeof(p));
	return(y);
}

static uint64_t _cam_fl(uint64_t x, uint64_t ke) {
	uint32_t x1 = (uint32_t)(x >> 32);
	uint32_t x2 = (uint32_t)x;
	uint32_t k1 = (uint32_t)(ke >> 32);
	uint32_t k2 = (uint32_t)ke;
	uint32_t t = x1 & k1;
	uint64_t y;

	t = (t << 1) | (t >> 31);
	x2 ^= t;
	x1 ^= x2 | k2;
	y = ((uint64_t)x1 << 32) | x2;
	mp_crypto_wipe(&x1, sizeof(x1));
	mp_crypto_wipe(&x2, sizeof(x2));
	mp_crypto_wipe(&k1, sizeof(k1));
	mp_crypto_wipe(&k2, sizeof(k2));
	mp_crypto_wipe(&t, sizeof(t));
	return(y);
}

static uint64_t _cam_flinv(uint64_t x, uint64_t ke) {
	uint32_t x1 = (uint32_t)(x >> 32);
	uint32_t x2 = (uint32_t)x;
	uint32_t k1 = (uint32_t)(ke >> 32);
	uint32_t k2 = (uint32_t)ke;
	uint32_t t;
	uint64_t y;

	x1 ^= x2 | k2;
	t = x1 & k1;
	t = (t << 1) | (t >> 31);
	x2 ^= t;
	y = ((uint64_t)x1 << 32) | x2;
	mp_crypto_wipe(&x1, sizeof(x1));
	mp_crypto_wipe(&x2, sizeof(x2));
	mp_crypto_wipe(&k1, sizeof(k1));
	mp_crypto_wipe(&k2, sizeof(k2));
	mp_crypto_wipe(&t, sizeof(t));
	return(y);
}

static uint64_t _cam_pick(const mp_crypto_camellia_t *ctx, unsigned int reg, unsigned int rot, unsigned int hi) {
	uint64_t h = 0;
	uint64_t l = 0;
	uint64_t o;

	switch(reg) {
	case 0:
		h = ctx->kl[0];
		l = ctx->kl[1];
		break;
	case 1:
		h = ctx->kr[0];
		l = ctx->kr[1];
		break;
	case 2:
		h = ctx->ka[0];
		l = ctx->ka[1];
		break;
	default:
		h = ctx->kb[0];
		l = ctx->kb[1];
		break;
	}
	_cam_rot128(&h, &l, rot);
	o = hi ? h : l;
	mp_crypto_wipe(&h, sizeof(h));
	mp_crypto_wipe(&l, sizeof(l));
	return(o);
}

static uint64_t _cam_tab(const mp_crypto_camellia_t *ctx, const uint8_t *tab, unsigned int index) {
	const uint8_t *e = tab + 3u * index;

	return(_cam_pick(ctx, e[0], e[1], e[2]));
}

static void _cam_expand(mp_crypto_camellia_t *ctx, const uint8_t *key, unsigned int keylen) {
	uint64_t d1, d2;

	ctx->kl[0] = _cam_load64(key);
	ctx->kl[1] = _cam_load64(key + 8);
	ctx->kr[0] = 0;
	ctx->kr[1] = 0;
	ctx->kb[0] = 0;
	ctx->kb[1] = 0;
	if(keylen == 24u) {
		uint64_t kr = _cam_load64(key + 16);

		ctx->kr[0] = kr;
		ctx->kr[1] = ~kr;
		mp_crypto_wipe(&kr, sizeof(kr));
	}
	else if(keylen == 32u) {
		ctx->kr[0] = _cam_load64(key + 16);
		ctx->kr[1] = _cam_load64(key + 24);
	}
	d1 = ctx->kl[0] ^ ctx->kr[0];
	d2 = ctx->kl[1] ^ ctx->kr[1];
	d2 ^= _cam_f(d1, _cam_sigma[0]);
	d1 ^= _cam_f(d2, _cam_sigma[1]);
	d1 ^= ctx->kl[0];
	d2 ^= ctx->kl[1];
	d2 ^= _cam_f(d1, _cam_sigma[2]);
	d1 ^= _cam_f(d2, _cam_sigma[3]);
	ctx->ka[0] = d1;
	ctx->ka[1] = d2;
	if(keylen != 16u) {
		d1 ^= ctx->kr[0];
		d2 ^= ctx->kr[1];
		d2 ^= _cam_f(d1, _cam_sigma[4]);
		d1 ^= _cam_f(d2, _cam_sigma[5]);
		ctx->kb[0] = d1;
		ctx->kb[1] = d2;
	}
	mp_crypto_wipe(&d1, sizeof(d1));
	mp_crypto_wipe(&d2, sizeof(d2));
}

static void _cam_block(mp_crypto_camellia_t *ctx, const uint8_t *in, uint8_t *out, int inv) {
	const uint8_t *kw = ctx->rounds == 18u ? _cam_kw128 : _cam_kw256;
	const uint8_t *ke = ctx->rounds == 18u ? _cam_ke128 : _cam_ke256;
	const uint8_t *kk = ctx->rounds == 18u ? _cam_k128 : _cam_k256;
	unsigned int rounds = ctx->rounds;
	/* 18 and 24 are the only started lengths. A divide would be a long multiply. */
	unsigned int groups = rounds == 18u ? 3u : 4u;
	unsigned int nke = (groups - 1u) * 2u;
	unsigned int g, step, r;
	unsigned int pre = inv ? 2u : 0u;
	unsigned int post = inv ? 0u : 2u;
	uint64_t d1 = _cam_load64(in);
	uint64_t d2 = _cam_load64(in + 8);
	uint64_t sk;

	sk = _cam_tab(ctx, kw, pre);
	d1 ^= sk;
	mp_crypto_wipe(&sk, sizeof(sk));
	sk = _cam_tab(ctx, kw, pre + 1u);
	d2 ^= sk;
	mp_crypto_wipe(&sk, sizeof(sk));
	r = 0;
	for(g = 0; g < groups; g++) {
		for(step = 0; step < 3u; step++) {
			unsigned int i0 = inv ? rounds - 1u - r : r;
			unsigned int i1;

			r++;
			i1 = inv ? rounds - 1u - r : r;
			r++;
			sk = _cam_tab(ctx, kk, i0);
			d2 ^= _cam_f(d1, sk);
			mp_crypto_wipe(&sk, sizeof(sk));
			sk = _cam_tab(ctx, kk, i1);
			d1 ^= _cam_f(d2, sk);
			mp_crypto_wipe(&sk, sizeof(sk));
		}
		if(g + 1u < groups) {
			unsigned int fl = inv ? nke - 1u - 2u * g : 2u * g;
			unsigned int fi = inv ? fl - 1u : fl + 1u;

			sk = _cam_tab(ctx, ke, fl);
			d1 = _cam_fl(d1, sk);
			mp_crypto_wipe(&sk, sizeof(sk));
			sk = _cam_tab(ctx, ke, fi);
			d2 = _cam_flinv(d2, sk);
			mp_crypto_wipe(&sk, sizeof(sk));
		}
	}
	sk = _cam_tab(ctx, kw, post);
	d2 ^= sk;
	mp_crypto_wipe(&sk, sizeof(sk));
	sk = _cam_tab(ctx, kw, post + 1u);
	d1 ^= sk;
	mp_crypto_wipe(&sk, sizeof(sk));
	_cam_store64(out, d2);
	_cam_store64(out + 8, d1);
	mp_crypto_wipe(&d1, sizeof(d1));
	mp_crypto_wipe(&d2, sizeof(d2));
}

#endif /* !MP_CRYPTO_SCA */

#ifdef MP_CRYPTO_SCA
#include "camellia_sca.c"
#endif

static int _cam_keylen_ok(unsigned int keylen) {
	switch(keylen) {
	case 16:
	case 24:
	case 32:
		return(1);
	default:
		return(0);
	}
}

/**
 * @brief Start a Camellia context
 *
 * @param[in] ctx Uninitialised context, or one already started
 * @param[in] key Key bytes (16, 24 or 32)
 * @param[in] keylen Length of key
 * @return TRUE when the key length is 16, 24 or 32. Under MP_CRYPTO_SCA,
 * FALSE when the mask generator has no entropy; the context is then wiped.
 * A rejected length leaves the context as it was.
 */
mp_ret_t mp_crypto_camellia_init(mp_crypto_camellia_t *ctx, const void *key, unsigned int keylen) {
	uint8_t raw[32];
	unsigned int i;

	if(!ctx || !key || !_cam_keylen_ok(keylen))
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
		_cam_expand_sca(ctx, raw, keylen, &rng);
		mp_crypto_mask_stop(&rng);
	}
#else
	_cam_expand(ctx, raw, keylen);
#endif
	ctx->keylen = keylen;
	ctx->rounds = keylen == 16u ? 18u : 24u;
	mp_crypto_wipe(raw, sizeof(raw));
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA
static unsigned int _cam_pub(mp_crypto_camellia_t *ctx, const void *in, unsigned int inlen, uint8_t *out, int inv) {
	uint8_t raw[16], o0[16], o1[16];
	mp_crypto_mask_rng_t rng;
	unsigned int n, i;

	if(!_cam_started(ctx) || !in || !out || inlen != 16u)
		return(0);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	for(i = 0; i < 16u; i++)
		raw[i] = ((const uint8_t *)in)[i];
	n = inv ? mp_crypto_camellia_block_inv_shares(ctx, &rng, raw, NULL, o0, o1)
		: mp_crypto_camellia_block_shares(ctx, &rng, raw, NULL, o0, o1);
	if(n == 16u) {
		/* One share of the published block. The XOR below is the
		 * ciphertext or plaintext the API returns. */
		MP_CRYPTO_MASK_PROBE((uint32_t)o0[0] | ((uint32_t)o0[1] << 8) | ((uint32_t)o0[2] << 16) | ((uint32_t)o0[3] << 24));
		for(i = 0; i < 16u; i++)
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
 * the mask generator has no entropy
 */
unsigned int mp_crypto_camellia_update_block(mp_crypto_camellia_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!_cam_started(ctx) || !in || !out || inlen != 16u)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_cam_pub(ctx, in, inlen, out, 0));
#else
	{
		uint8_t raw[16];
		unsigned int i;

		for(i = 0; i < 16u; i++)
			raw[i] = ((const uint8_t *)in)[i];
		_cam_block(ctx, raw, out, 0);
		mp_crypto_wipe(raw, sizeof(raw));
		return(16);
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
 * the mask generator has no entropy
 */
unsigned int mp_crypto_camellia_update_block_inv(mp_crypto_camellia_t *ctx, const void *in, unsigned int inlen, uint8_t *out) {
	if(!_cam_started(ctx) || !in || !out || inlen != 16u)
		return(0);
#ifdef MP_CRYPTO_SCA
	return(_cam_pub(ctx, in, inlen, out, 1));
#else
	{
		uint8_t raw[16];
		unsigned int i;

		for(i = 0; i < 16u; i++)
			raw[i] = ((const uint8_t *)in)[i];
		_cam_block(ctx, raw, out, 1);
		mp_crypto_wipe(raw, sizeof(raw));
		return(16);
	}
#endif
}

/**
 * @brief Drop a Camellia context
 *
 * @param[in] ctx Started context, or NULL
 */
void mp_crypto_camellia_free(mp_crypto_camellia_t *ctx) {
	if(!ctx)
		return;
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

/**@}*/

#endif
