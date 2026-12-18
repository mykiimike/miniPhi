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

#ifdef SUPPORT_COMMON_CRYPTO_HASH_SM3

#ifndef _HAVE_MP_COMMON_SM3_H
	#include <crypto/sm3.h>
#endif
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonSm3 SM3

@ingroup mpCommon

@brief SM3 digest (GB/T 32905-2016)

The caller owns the context. The feed-forward is XOR, not the addition
SHA-256 uses. The schedule is a 16-word ring: slot (n & 15) holds W[n]
for the last 16 words, and round j expands W[j + 4] when it is not in
the ring yet.

With MP_CRYPTO_SCA a secret context keeps the chaining value and the
block as Boolean shares. Additions go through mp_crypto_mask_add. The
boolean rounds go through mp_crypto_mask_and. A missing generator fails
the call and does not run the plain compression.

@{
*/

static const uint32_t _sm3_iv[8] = {
	0x7380166f, 0x4914b2b9, 0x172442d7, 0xda8a0600, 0xa96f30bc, 0x163138aa, 0xe38dee4d, 0xb0fb0e4e,
};

/* Tj <<< (j mod 32). Public. A secret word is never rotated by j. */
static const uint32_t _sm3_t[64] = {
	0x79cc4519, 0xf3988a32, 0xe7311465, 0xce6228cb,
	0x9cc45197, 0x3988a32f, 0x7311465e, 0xe6228cbc,
	0xcc451979, 0x988a32f3, 0x311465e7, 0x6228cbce,
	0xc451979c, 0x88a32f39, 0x11465e73, 0x228cbce6,
	0x9d8a7a87, 0x3b14f50f, 0x7629ea1e, 0xec53d43c,
	0xd8a7a879, 0xb14f50f3, 0x629ea1e7, 0xc53d43ce,
	0x8a7a879d, 0x14f50f3b, 0x29ea1e76, 0x53d43cec,
	0xa7a879d8, 0x4f50f3b1, 0x9ea1e762, 0x3d43cec5,
	0x7a879d8a, 0xf50f3b14, 0xea1e7629, 0xd43cec53,
	0xa879d8a7, 0x50f3b14f, 0xa1e7629e, 0x43cec53d,
	0x879d8a7a, 0x0f3b14f5, 0x1e7629ea, 0x3cec53d4,
	0x79d8a7a8, 0xf3b14f50, 0xe7629ea1, 0xcec53d43,
	0x9d8a7a87, 0x3b14f50f, 0x7629ea1e, 0xec53d43c,
	0xd8a7a879, 0xb14f50f3, 0x629ea1e7, 0xc53d43ce,
	0x8a7a879d, 0x14f50f3b, 0x29ea1e76, 0x53d43cec,
	0xa7a879d8, 0x4f50f3b1, 0x9ea1e762, 0x3d43cec5,
};

/* n is 7, 9, 12, 15, 17, 19 or 23 */
static uint32_t _sm3_rol(uint32_t x, unsigned int n) {
	return((x << n) | (x >> (32u - n)));
}

static uint32_t _sm3_p0(uint32_t x) {
	return(x ^ _sm3_rol(x, 9) ^ _sm3_rol(x, 17));
}

static uint32_t _sm3_p1(uint32_t x) {
	return(x ^ _sm3_rol(x, 15) ^ _sm3_rol(x, 23));
}

static uint32_t _sm3_load(const uint8_t *p) {
	return(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void _sm3_store(uint8_t *p, uint32_t value) {
	p[0] = (uint8_t)(value >> 24);
	p[1] = (uint8_t)(value >> 16);
	p[2] = (uint8_t)(value >> 8);
	p[3] = (uint8_t)value;
}

static int _sm3_hit(const void *a, size_t an, const void *b, size_t bn) {
	uintptr_t x, y;

	if(!a || !b || !an || !bn)
		return(0);
	x = (uintptr_t)a;
	y = (uintptr_t)b;
	if(x <= y)
		return(an > (size_t)(y - x));
	return(bn > (size_t)(x - y));
}

static void _sm3_kill(mp_crypto_sm3_t *ctx) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->dead = 1;
}

/* W[n] replaces W[n - 16]. The reads happen before the store. */
static void _sm3_expand(uint32_t w[16], unsigned int n) {
	uint32_t x;

	x = w[(n - 16u) & 15u] ^ w[(n - 9u) & 15u] ^ _sm3_rol(w[(n - 3u) & 15u], 15);
	w[n & 15u] = _sm3_p1(x) ^ _sm3_rol(w[(n - 13u) & 15u], 7) ^ w[(n - 6u) & 15u];
	mp_crypto_wipe(&x, sizeof(x));
}

static void _sm3_block(uint32_t state[8], const uint8_t *block) {
	uint32_t w[16];
	uint32_t a, b, c, d, e, f, g, h;
	uint32_t ff, gg, ss1, ss2, tt1, tt2, b9, f19, wj, wp;
	unsigned int j, latest;

	for(j = 0; j < 16u; j++)
		w[j] = _sm3_load(block + j * 4u);
	latest = 15u;
	a = state[0];
	b = state[1];
	c = state[2];
	d = state[3];
	e = state[4];
	f = state[5];
	g = state[6];
	h = state[7];
	for(j = 0; j < 64u; j++) {
		if(j + 4u > latest) {
			latest++;
			_sm3_expand(w, latest);
		}
		wj = w[j & 15u];
		wp = wj ^ w[(j + 4u) & 15u];
		ss1 = _sm3_rol(_sm3_rol(a, 12) + e + _sm3_t[j], 7);
		ss2 = ss1 ^ _sm3_rol(a, 12);
		if(j < 16u) {
			ff = a ^ b ^ c;
			gg = e ^ f ^ g;
		}
		else {
			ff = (a & b) ^ (a & c) ^ (b & c);
			gg = (e & f) ^ (~e & g);
		}
		tt1 = ff + d + ss2 + wp;
		tt2 = gg + h + ss1 + wj;
		b9 = _sm3_rol(b, 9);
		f19 = _sm3_rol(f, 19);
		d = c;
		c = b9;
		b = a;
		a = tt1;
		h = g;
		g = f19;
		f = e;
		e = _sm3_p0(tt2);
	}
	state[0] ^= a;
	state[1] ^= b;
	state[2] ^= c;
	state[3] ^= d;
	state[4] ^= e;
	state[5] ^= f;
	state[6] ^= g;
	state[7] ^= h;
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(&a, sizeof(a));
	mp_crypto_wipe(&b, sizeof(b));
	mp_crypto_wipe(&c, sizeof(c));
	mp_crypto_wipe(&d, sizeof(d));
	mp_crypto_wipe(&e, sizeof(e));
	mp_crypto_wipe(&f, sizeof(f));
	mp_crypto_wipe(&g, sizeof(g));
	mp_crypto_wipe(&h, sizeof(h));
	mp_crypto_wipe(&ff, sizeof(ff));
	mp_crypto_wipe(&gg, sizeof(gg));
	mp_crypto_wipe(&ss1, sizeof(ss1));
	mp_crypto_wipe(&ss2, sizeof(ss2));
	mp_crypto_wipe(&tt1, sizeof(tt1));
	mp_crypto_wipe(&tt2, sizeof(tt2));
	mp_crypto_wipe(&b9, sizeof(b9));
	mp_crypto_wipe(&f19, sizeof(f19));
	mp_crypto_wipe(&wj, sizeof(wj));
	mp_crypto_wipe(&wp, sizeof(wp));
}

static void _sm3_absorb(mp_crypto_sm3_t *ctx, const uint8_t *data, unsigned int size) {
	ctx->length += size;
	while(size) {
		unsigned int take = (unsigned int)MP_CRYPTO_SM3_BLOCK - ctx->used;

		if(take > size)
			take = size;
		memcpy(ctx->block + ctx->used, data, take);
		ctx->used = (uint8_t)(ctx->used + take);
		data += take;
		size -= take;
		if(ctx->used == MP_CRYPTO_SM3_BLOCK) {
			_sm3_block(ctx->state, ctx->block);
			mp_crypto_wipe(ctx->block, sizeof(ctx->block));
			ctx->used = 0;
		}
	}
}

static void _sm3_finish(mp_crypto_sm3_t *ctx, uint8_t *digest) {
	uint64_t bits = ctx->length << 3;
	unsigned int i;

	ctx->block[ctx->used] = 0x80;
	ctx->used++;
	if(ctx->used > MP_CRYPTO_SM3_BLOCK - 8u) {
		memset(ctx->block + ctx->used, 0, MP_CRYPTO_SM3_BLOCK - ctx->used);
		_sm3_block(ctx->state, ctx->block);
		mp_crypto_wipe(ctx->block, sizeof(ctx->block));
		ctx->used = 0;
	}
	memset(ctx->block + ctx->used, 0, (MP_CRYPTO_SM3_BLOCK - 8u) - ctx->used);
	for(i = 0; i < 8u; i++)
		ctx->block[MP_CRYPTO_SM3_BLOCK - 8u + i] = (uint8_t)(bits >> (56u - (i << 3)));
	_sm3_block(ctx->state, ctx->block);
	for(i = 0; i < 8u; i++)
		_sm3_store(digest + i * 4u, ctx->state[i]);
}

/**
 * @brief Start a public digest
 *
 * @param[out] ctx Context, owned by the caller
 * @return FALSE when ctx is NULL
 */
mp_ret_t mp_crypto_sm3_init(mp_crypto_sm3_t *ctx) {
	unsigned int i;

	if(!ctx)
		return(FALSE);
	mp_crypto_wipe(ctx, sizeof(*ctx));
	for(i = 0; i < 8u; i++)
		ctx->state[i] = _sm3_iv[i];
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA
static mp_ret_t _sm3_masked_public(mp_crypto_sm3_t *ctx, const uint8_t *data, unsigned int size);
#endif

/**
 * @brief Hash more public bytes
 *
 * @param[in,out] ctx Context
 * @param[in] data Bytes, public
 * @param[in] size Number of bytes
 * @return FALSE when the context is dead, the buffer is missing, the
 *         buffer overlaps the context, or the length does not fit
 */
mp_ret_t mp_crypto_sm3_update(mp_crypto_sm3_t *ctx, const void *data, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(data && _sm3_hit(data, size, ctx, sizeof(*ctx)))
		return(FALSE);
	if(size && !data)
		return(FALSE);
	if(!size)
		return(TRUE);
#ifdef MP_CRYPTO_SCA
	if(ctx->masked)
		return(_sm3_masked_public(ctx, data, size));
#endif
	if(ctx->length > MP_CRYPTO_SM3_MAX_BYTES - (uint64_t)size) {
		_sm3_kill(ctx);
		return(FALSE);
	}
	_sm3_absorb(ctx, data, size);
	return(TRUE);
}

/**
 * @brief End a digest
 *
 * @param[in,out] ctx Context
 * @param[out] digest MP_CRYPTO_SM3_SIZE bytes
 * @return FALSE when the digest is missing or overlaps the context
 */
mp_ret_t mp_crypto_sm3_final(mp_crypto_sm3_t *ctx, uint8_t digest[MP_CRYPTO_SM3_SIZE]) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(!digest || _sm3_hit(digest, MP_CRYPTO_SM3_SIZE, ctx, sizeof(*ctx)))
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(ctx->masked) {
		uint8_t s0[MP_CRYPTO_SM3_SIZE], s1[MP_CRYPTO_SM3_SIZE];
		unsigned int i;
		mp_ret_t ok;

		ok = mp_crypto_sm3_final_shares(ctx, s0, s1);
		if(ok != TRUE)
			return(FALSE);
		for(i = 0; i < MP_CRYPTO_SM3_SIZE; i++)
			digest[i] = (uint8_t)(s0[i] ^ s1[i]);
		mp_crypto_wipe(s0, sizeof(s0));
		mp_crypto_wipe(s1, sizeof(s1));
		return(TRUE);
	}
#endif
	_sm3_finish(ctx, digest);
	_sm3_kill(ctx);
	return(TRUE);
}

/**
 * @brief Digest a public buffer in one call
 *
 * @param[in] data Bytes
 * @param[in] size Number of bytes
 * @param[out] digest MP_CRYPTO_SM3_SIZE bytes
 * @return FALSE when a buffer is missing or the length does not fit
 */
mp_ret_t mp_crypto_sm3(const void *data, unsigned int size, uint8_t digest[MP_CRYPTO_SM3_SIZE]) {
	mp_crypto_sm3_t ctx;
	mp_ret_t ok;

	if(!digest || (size && !data))
		return(FALSE);
	if(mp_crypto_sm3_init(&ctx) != TRUE)
		return(FALSE);
	ok = mp_crypto_sm3_update(&ctx, data, size);
	if(ok == TRUE)
		ok = mp_crypto_sm3_final(&ctx, digest);
	if(ok != TRUE)
		_sm3_kill(&ctx);
	return(ok);
}

#ifdef MP_CRYPTO_SCA

static void _sm3_rol2(uint32_t z[2], const uint32_t x[2], unsigned int n) {
	z[0] = _sm3_rol(x[0], n);
	z[1] = _sm3_rol(x[1], n);
}

static void _sm3_p0_2(uint32_t z[2], const uint32_t x[2]) {
	uint32_t r9[2], r17[2];

	_sm3_rol2(r9, x, 9);
	_sm3_rol2(r17, x, 17);
	z[0] = x[0] ^ r9[0] ^ r17[0];
	z[1] = x[1] ^ r9[1] ^ r17[1];
	mp_crypto_wipe(r9, sizeof(r9));
	mp_crypto_wipe(r17, sizeof(r17));
}

static void _sm3_addc(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], uint32_t k) {
	uint32_t c[2];

	c[0] = k;
	c[1] = 0;
	mp_crypto_mask_add(rng, z, x, c);
	mp_crypto_wipe(c, sizeof(c));
}

static void _sm3_ff(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2], const uint32_t w[2], int maj) {
	uint32_t t[2], u[2], v[2];

	if(!maj) {
		z[0] = x[0] ^ y[0] ^ w[0];
		z[1] = x[1] ^ y[1] ^ w[1];
		return;
	}
	mp_crypto_mask_and(rng, t, x, y);
	mp_crypto_mask_and(rng, u, x, w);
	mp_crypto_mask_and(rng, v, y, w);
	z[0] = t[0] ^ u[0] ^ v[0];
	z[1] = t[1] ^ u[1] ^ v[1];
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(u, sizeof(u));
	mp_crypto_wipe(v, sizeof(v));
}

static void _sm3_gg(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], const uint32_t y[2], const uint32_t w[2], int maj) {
	uint32_t nx[2], t[2], u[2];

	if(!maj) {
		z[0] = x[0] ^ y[0] ^ w[0];
		z[1] = x[1] ^ y[1] ^ w[1];
		return;
	}
	nx[0] = ~x[0];
	nx[1] = x[1];
	mp_crypto_mask_and(rng, t, x, y);
	mp_crypto_mask_and(rng, u, nx, w);
	z[0] = t[0] ^ u[0];
	z[1] = t[1] ^ u[1];
	mp_crypto_wipe(nx, sizeof(nx));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(u, sizeof(u));
}

/* One new schedule word. Share 0 is finished, then a scrub, then share 1. */
static void _sm3_expand_mask(mp_crypto_mask_rng_t *rng, uint32_t w[16][2], unsigned int n) {
	unsigned int i16 = (n - 16u) & 15u;
	unsigned int i9 = (n - 9u) & 15u;
	unsigned int i3 = (n - 3u) & 15u;
	unsigned int i13 = (n - 13u) & 15u;
	unsigned int i6 = (n - 6u) & 15u;
	uint32_t x0, y0, x1, y1;

	x0 = w[i16][0] ^ w[i9][0] ^ _sm3_rol(w[i3][0], 15);
	y0 = _sm3_p1(x0) ^ _sm3_rol(w[i13][0], 7) ^ w[i6][0];
	mp_crypto_mask_scrub(rng);
	x1 = w[i16][1] ^ w[i9][1] ^ _sm3_rol(w[i3][1], 15);
	y1 = _sm3_p1(x1) ^ _sm3_rol(w[i13][1], 7) ^ w[i6][1];
	w[n & 15u][0] = y0;
	w[n & 15u][1] = y1;
	mp_crypto_wipe(&x0, sizeof(x0));
	mp_crypto_wipe(&y0, sizeof(y0));
	mp_crypto_wipe(&x1, sizeof(x1));
	mp_crypto_wipe(&y1, sizeof(y1));
}

static void _sm3_mask_round(mp_crypto_mask_rng_t *rng, uint32_t a[2], uint32_t b[2], uint32_t c[2], uint32_t d[2], uint32_t e[2], uint32_t f[2], uint32_t g[2], uint32_t h[2], uint32_t w[16][2], unsigned int *latest, unsigned int j, int maj) {
	uint32_t a12[2], ss1[2], ss2[2], ff[2], gg[2], tt1[2], tt2[2];
	uint32_t wj[2], w4[2], wp[2], nb[2], nf[2], ne[2];

	if(j + 4u > *latest) {
		(*latest)++;
		_sm3_expand_mask(rng, w, *latest);
	}
	wj[0] = w[j & 15u][0];
	wj[1] = w[j & 15u][1];
	w4[0] = w[(j + 4u) & 15u][0];
	w4[1] = w[(j + 4u) & 15u][1];
	mp_crypto_mask_refresh(rng, w4);
	wp[0] = wj[0] ^ w4[0];
	wp[1] = wj[1] ^ w4[1];
	_sm3_rol2(a12, a, 12);
	mp_crypto_mask_add(rng, ss1, a12, e);
	_sm3_addc(rng, ss1, ss1, _sm3_t[j]);
	_sm3_rol2(ss1, ss1, 7);
	ss2[0] = ss1[0] ^ a12[0];
	ss2[1] = ss1[1] ^ a12[1];
	_sm3_ff(rng, ff, a, b, c, maj);
	_sm3_gg(rng, gg, e, f, g, maj);
	mp_crypto_mask_add(rng, tt1, ff, d);
	mp_crypto_mask_add(rng, tt1, tt1, ss2);
	mp_crypto_mask_add(rng, tt1, tt1, wp);
	mp_crypto_mask_add(rng, tt2, gg, h);
	mp_crypto_mask_add(rng, tt2, tt2, ss1);
	mp_crypto_mask_add(rng, tt2, tt2, wj);
	_sm3_rol2(nb, b, 9);
	_sm3_rol2(nf, f, 19);
	_sm3_p0_2(ne, tt2);
	d[0] = c[0];
	d[1] = c[1];
	c[0] = nb[0];
	c[1] = nb[1];
	b[0] = a[0];
	b[1] = a[1];
	a[0] = tt1[0];
	a[1] = tt1[1];
	h[0] = g[0];
	h[1] = g[1];
	g[0] = nf[0];
	g[1] = nf[1];
	f[0] = e[0];
	f[1] = e[1];
	e[0] = ne[0];
	e[1] = ne[1];
	MP_CRYPTO_MASK_PROBE(a[0]);
	mp_crypto_wipe(a12, sizeof(a12));
	mp_crypto_wipe(ss1, sizeof(ss1));
	mp_crypto_wipe(ss2, sizeof(ss2));
	mp_crypto_wipe(ff, sizeof(ff));
	mp_crypto_wipe(gg, sizeof(gg));
	mp_crypto_wipe(tt1, sizeof(tt1));
	mp_crypto_wipe(tt2, sizeof(tt2));
	mp_crypto_wipe(wj, sizeof(wj));
	mp_crypto_wipe(w4, sizeof(w4));
	mp_crypto_wipe(wp, sizeof(wp));
	mp_crypto_wipe(nb, sizeof(nb));
	mp_crypto_wipe(nf, sizeof(nf));
	mp_crypto_wipe(ne, sizeof(ne));
}

static void _sm3_mask_block(mp_crypto_sm3_mask_t *ctx, mp_crypto_mask_rng_t *rng) {
	uint32_t w[16][2];
	uint32_t a[2], b[2], c[2], d[2], e[2], f[2], g[2], h[2];
	unsigned int j, latest;
	const uint8_t *p0 = ctx->buf[0];
	const uint8_t *p1 = ctx->buf[1];

	for(j = 0; j < 16u; j++) {
		w[j][0] = _sm3_load(p0 + j * 4u);
		w[j][1] = _sm3_load(p1 + j * 4u);
		mp_crypto_mask_refresh(rng, w[j]);
	}
	MP_CRYPTO_MASK_PROBE(w[0][0]);
	latest = 15u;
	a[0] = ctx->h[0][0];
	a[1] = ctx->h[1][0];
	b[0] = ctx->h[0][1];
	b[1] = ctx->h[1][1];
	c[0] = ctx->h[0][2];
	c[1] = ctx->h[1][2];
	d[0] = ctx->h[0][3];
	d[1] = ctx->h[1][3];
	e[0] = ctx->h[0][4];
	e[1] = ctx->h[1][4];
	f[0] = ctx->h[0][5];
	f[1] = ctx->h[1][5];
	g[0] = ctx->h[0][6];
	g[1] = ctx->h[1][6];
	h[0] = ctx->h[0][7];
	h[1] = ctx->h[1][7];
	for(j = 0; j < 16u; j++)
		_sm3_mask_round(rng, a, b, c, d, e, f, g, h, w, &latest, j, 0);
	for(; j < 64u; j++)
		_sm3_mask_round(rng, a, b, c, d, e, f, g, h, w, &latest, j, 1);
	mp_crypto_mask_refresh(rng, a);
	mp_crypto_mask_refresh(rng, b);
	mp_crypto_mask_refresh(rng, c);
	mp_crypto_mask_refresh(rng, d);
	mp_crypto_mask_refresh(rng, e);
	mp_crypto_mask_refresh(rng, f);
	mp_crypto_mask_refresh(rng, g);
	mp_crypto_mask_refresh(rng, h);
	ctx->h[0][0] ^= a[0];
	ctx->h[1][0] ^= a[1];
	ctx->h[0][1] ^= b[0];
	ctx->h[1][1] ^= b[1];
	ctx->h[0][2] ^= c[0];
	ctx->h[1][2] ^= c[1];
	ctx->h[0][3] ^= d[0];
	ctx->h[1][3] ^= d[1];
	ctx->h[0][4] ^= e[0];
	ctx->h[1][4] ^= e[1];
	ctx->h[0][5] ^= f[0];
	ctx->h[1][5] ^= f[1];
	ctx->h[0][6] ^= g[0];
	ctx->h[1][6] ^= g[1];
	ctx->h[0][7] ^= h[0];
	ctx->h[1][7] ^= h[1];
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(f, sizeof(f));
	mp_crypto_wipe(g, sizeof(g));
	mp_crypto_wipe(h, sizeof(h));
}

static int _sm3_mask_room(const mp_crypto_sm3_mask_t *ctx, size_t len) {
	if((uint64_t)len > MP_CRYPTO_SM3_MAX_BYTES)
		return(0);
	return(ctx->len <= MP_CRYPTO_SM3_MAX_BYTES - (uint64_t)len);
}

/**
 * @brief Start a masked SM3 from the public IV
 *
 * Share 1 of the IV is 0. The caller refreshes, or absorbs under this
 * generator, before the state is stored.
 *
 * @param[out] ctx Context, owned by the caller
 * @return FALSE when ctx is NULL
 */
mp_ret_t mp_crypto_sm3_mask_init(mp_crypto_sm3_mask_t *ctx) {
	unsigned int i;

	if(!ctx)
		return(FALSE);
	mp_crypto_wipe(ctx, sizeof(*ctx));
	for(i = 0; i < 8u; i++)
		ctx->h[0][i] = _sm3_iv[i];
	return(TRUE);
}

/**
 * @brief New shares of a stored masked SM3
 *
 * @param[in,out] ctx Context
 * @param[in,out] rng Generator of this operation
 * @return FALSE when ctx or rng is NULL
 */
mp_ret_t mp_crypto_sm3_mask_refresh(mp_crypto_sm3_mask_t *ctx, mp_crypto_mask_rng_t *rng) {
	unsigned int i;

	if(!ctx || !rng)
		return(FALSE);
	for(i = 0; i < 8u; i++) {
		uint32_t s[2];

		s[0] = ctx->h[0][i];
		s[1] = ctx->h[1][i];
		mp_crypto_mask_refresh(rng, s);
		ctx->h[0][i] = s[0];
		ctx->h[1][i] = s[1];
		mp_crypto_wipe(s, sizeof(s));
	}
	MP_CRYPTO_MASK_PROBE(ctx->h[0][0]);
	if(ctx->pos)
		mp_crypto_mask_refresh_bytes(rng, ctx->buf[0], ctx->buf[1], ctx->pos);
	return(TRUE);
}

/**
 * @brief Absorb message shares
 *
 * @param[in,out] ctx Context
 * @param[in,out] rng Generator of this operation
 * @param[in] in0 First share, or the raw bytes when in1 is NULL
 * @param[in] in1 Second share, or NULL when the bytes are public
 * @param[in] len Byte count, public
 * @return FALSE when a buffer is missing, overlaps the context, or the length does not fit
 */
mp_ret_t mp_crypto_sm3_mask_update(mp_crypto_sm3_mask_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len) {
	if(!ctx || !rng)
		return(FALSE);
	if(len && !in0)
		return(FALSE);
	if((in0 && _sm3_hit(in0, len, ctx, sizeof(*ctx))) || (in1 && _sm3_hit(in1, len, ctx, sizeof(*ctx))))
		return(FALSE);
	if(!_sm3_mask_room(ctx, len))
		return(FALSE);
	ctx->len += (uint64_t)len;
	while(len) {
		unsigned int room = MP_CRYPTO_SM3_BLOCK - ctx->pos;
		unsigned int take = ((unsigned int)len < room) ? (unsigned int)len : room;

		if(in1) {
			memcpy(ctx->buf[0] + ctx->pos, in0, take);
			memcpy(ctx->buf[1] + ctx->pos, in1, take);
			in1 += take;
		}
		else {
			memcpy(ctx->buf[0] + ctx->pos, in0, take);
			memset(ctx->buf[1] + ctx->pos, 0, take);
		}
		ctx->pos += take;
		in0 += take;
		len -= take;
		if(ctx->pos == MP_CRYPTO_SM3_BLOCK) {
			_sm3_mask_block(ctx, rng);
			ctx->pos = 0;
			mp_crypto_wipe(ctx->buf[0], MP_CRYPTO_SM3_BLOCK);
			mp_crypto_wipe(ctx->buf[1], MP_CRYPTO_SM3_BLOCK);
		}
	}
	return(TRUE);
}

/**
 * @brief End a masked SM3
 *
 * Writes 32 bytes as two shares and wipes the context. The caller xors
 * the shares when the digest is public.
 *
 * @param[in,out] ctx Context
 * @param[in,out] rng Generator of this operation
 * @param[out] out0 First share
 * @param[out] out1 Second share
 * @return FALSE when a buffer is missing or overlaps
 */
mp_ret_t mp_crypto_sm3_mask_final(mp_crypto_sm3_mask_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t out0[MP_CRYPTO_SM3_SIZE], uint8_t out1[MP_CRYPTO_SM3_SIZE]) {
	uint64_t bits;
	unsigned int i;

	if(!ctx || !rng || !out0 || !out1)
		return(FALSE);
	if(_sm3_hit(out0, MP_CRYPTO_SM3_SIZE, ctx, sizeof(*ctx)) || _sm3_hit(out1, MP_CRYPTO_SM3_SIZE, ctx, sizeof(*ctx)))
		return(FALSE);
	if(_sm3_hit(out0, MP_CRYPTO_SM3_SIZE, out1, MP_CRYPTO_SM3_SIZE))
		return(FALSE);
	if(ctx->len > MP_CRYPTO_SM3_MAX_BYTES)
		return(FALSE);
	bits = ctx->len << 3;
	ctx->buf[0][ctx->pos] = 0x80;
	ctx->buf[1][ctx->pos] = 0;
	ctx->pos++;
	if(ctx->pos > MP_CRYPTO_SM3_BLOCK - 8u) {
		memset(ctx->buf[0] + ctx->pos, 0, MP_CRYPTO_SM3_BLOCK - ctx->pos);
		memset(ctx->buf[1] + ctx->pos, 0, MP_CRYPTO_SM3_BLOCK - ctx->pos);
		_sm3_mask_block(ctx, rng);
		ctx->pos = 0;
		mp_crypto_wipe(ctx->buf[0], MP_CRYPTO_SM3_BLOCK);
		mp_crypto_wipe(ctx->buf[1], MP_CRYPTO_SM3_BLOCK);
	}
	memset(ctx->buf[0] + ctx->pos, 0, (MP_CRYPTO_SM3_BLOCK - 8u) - ctx->pos);
	memset(ctx->buf[1] + ctx->pos, 0, (MP_CRYPTO_SM3_BLOCK - 8u) - ctx->pos);
	for(i = 0; i < 8u; i++) {
		ctx->buf[0][MP_CRYPTO_SM3_BLOCK - 8u + i] = (uint8_t)(bits >> (56u - (i << 3)));
		ctx->buf[1][MP_CRYPTO_SM3_BLOCK - 8u + i] = 0;
	}
	_sm3_mask_block(ctx, rng);
	for(i = 0; i < 8u; i++)
		_sm3_store(out0 + i * 4u, ctx->h[0][i]);
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < 8u; i++)
		_sm3_store(out1 + i * 4u, ctx->h[1][i]);
	mp_crypto_wipe(ctx, sizeof(*ctx));
	return(TRUE);
}

static mp_ret_t _sm3_masked_public(mp_crypto_sm3_t *ctx, const uint8_t *data, unsigned int size) {
	mp_crypto_mask_rng_t rng;
	mp_ret_t ok;

	if(ctx->mask.len > MP_CRYPTO_SM3_MAX_BYTES - (uint64_t)size) {
		_sm3_kill(ctx);
		return(FALSE);
	}
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	ok = mp_crypto_sm3_mask_update(&ctx->mask, &rng, data, NULL, size);
	mp_crypto_mask_stop(&rng);
	if(ok != TRUE)
		_sm3_kill(ctx);
	return(ok);
}

static mp_ret_t _sm3_secret_bytes(mp_crypto_sm3_mask_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *data, unsigned int size) {
	uint8_t s0[MP_CRYPTO_SM3_BLOCK], s1[MP_CRYPTO_SM3_BLOCK];

	while(size) {
		unsigned int n = size > MP_CRYPTO_SM3_BLOCK ? MP_CRYPTO_SM3_BLOCK : size;
		unsigned int i;

		for(i = 0; i < n; i++) {
			uint8_t r = (uint8_t)mp_crypto_mask_word(rng);

			s1[i] = r;
			s0[i] = (uint8_t)(data[i] ^ r);
			mp_crypto_wipe(&r, sizeof(r));
		}
		if(mp_crypto_sm3_mask_update(ctx, rng, s0, s1, n) != TRUE) {
			mp_crypto_wipe(s0, n);
			mp_crypto_wipe(s1, n);
			return(FALSE);
		}
		mp_crypto_wipe(s0, n);
		mp_crypto_wipe(s1, n);
		data += n;
		size -= n;
	}
	return(TRUE);
}

/**
 * @brief Start a secret digest
 *
 * The IV is refreshed before this returns, so the context does not sit
 * as (word, 0). FALSE and dead when the generator has no entropy.
 *
 * @param[out] ctx Context, owned by the caller
 * @return FALSE when ctx is NULL or there is no entropy
 */
mp_ret_t mp_crypto_sm3_init_secret(mp_crypto_sm3_t *ctx) {
	mp_crypto_mask_rng_t rng;

	if(!ctx)
		return(FALSE);
	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(mp_crypto_mask_start(&rng) != TRUE) {
		ctx->dead = 1;
		return(FALSE);
	}
	if(mp_crypto_sm3_mask_init(&ctx->mask) != TRUE || mp_crypto_sm3_mask_refresh(&ctx->mask, &rng) != TRUE) {
		mp_crypto_mask_stop(&rng);
		_sm3_kill(ctx);
		return(FALSE);
	}
	mp_crypto_mask_stop(&rng);
	ctx->masked = 1;
	ctx->dead = 0;
	return(TRUE);
}

/**
 * @brief Hash secret bytes
 *
 * @param[in,out] ctx Masked context
 * @param[in] data Secret bytes, not modified
 * @param[in] size Number of bytes
 * @return FALSE when the context cannot take a secret, or there is no entropy
 */
mp_ret_t mp_crypto_sm3_update_secret(mp_crypto_sm3_t *ctx, const void *data, unsigned int size) {
	mp_crypto_mask_rng_t rng;
	mp_ret_t ok;

	if(!ctx || ctx->dead)
		return(FALSE);
	if(data && _sm3_hit(data, size, ctx, sizeof(*ctx)))
		return(FALSE);
	if(!ctx->masked || (size && !data)) {
		_sm3_kill(ctx);
		return(FALSE);
	}
	if(!size)
		return(TRUE);
	if(ctx->mask.len > MP_CRYPTO_SM3_MAX_BYTES - (uint64_t)size) {
		_sm3_kill(ctx);
		return(FALSE);
	}
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	ok = _sm3_secret_bytes(&ctx->mask, &rng, data, size);
	mp_crypto_mask_stop(&rng);
	if(ok != TRUE)
		_sm3_kill(ctx);
	return(ok);
}

/**
 * @brief Hash two shares of a message
 *
 * @param[in,out] ctx Masked context
 * @param[in] in0 First share
 * @param[in] in1 Second share
 * @param[in] size Number of bytes
 * @return FALSE when a share is missing, or there is no entropy
 */
mp_ret_t mp_crypto_sm3_update_shares(mp_crypto_sm3_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size) {
	mp_crypto_mask_rng_t rng;
	mp_ret_t ok;

	if(!ctx || ctx->dead)
		return(FALSE);
	if((in0 && _sm3_hit(in0, size, ctx, sizeof(*ctx))) || (in1 && _sm3_hit(in1, size, ctx, sizeof(*ctx))))
		return(FALSE);
	if(!ctx->masked || (size && (!in0 || !in1))) {
		_sm3_kill(ctx);
		return(FALSE);
	}
	if(!size)
		return(TRUE);
	if(ctx->mask.len > MP_CRYPTO_SM3_MAX_BYTES - (uint64_t)size) {
		_sm3_kill(ctx);
		return(FALSE);
	}
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	ok = mp_crypto_sm3_mask_update(&ctx->mask, &rng, in0, in1, size);
	mp_crypto_mask_stop(&rng);
	if(ok != TRUE)
		_sm3_kill(ctx);
	return(ok);
}

static mp_ret_t _sm3_close(mp_crypto_sm3_t *ctx, uint8_t *out0, uint8_t *out1) {
	mp_crypto_mask_rng_t rng;
	mp_ret_t ok;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	ok = mp_crypto_sm3_mask_final(&ctx->mask, &rng, out0, out1);
	mp_crypto_mask_stop(&rng);
	if(ok != TRUE)
		return(FALSE);
	_sm3_kill(ctx);
	return(TRUE);
}

/**
 * @brief End a masked digest into two shares
 *
 * @param[in,out] ctx Context
 * @param[out] out0 First share
 * @param[out] out1 Second share
 * @return FALSE when the shares cannot be written
 */
mp_ret_t mp_crypto_sm3_final_shares(mp_crypto_sm3_t *ctx, uint8_t out0[MP_CRYPTO_SM3_SIZE], uint8_t out1[MP_CRYPTO_SM3_SIZE]) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if((out0 && _sm3_hit(out0, MP_CRYPTO_SM3_SIZE, ctx, sizeof(*ctx)))
		|| (out1 && _sm3_hit(out1, MP_CRYPTO_SM3_SIZE, ctx, sizeof(*ctx))))
		return(FALSE);
	if(!ctx->masked || !out0 || !out1 || _sm3_hit(out0, MP_CRYPTO_SM3_SIZE, out1, MP_CRYPTO_SM3_SIZE)) {
		_sm3_kill(ctx);
		return(FALSE);
	}
	return(_sm3_close(ctx, out0, out1));
}

/**
 * @brief Secret message, one shot, two shares
 *
 * @param[in] data Secret bytes
 * @param[in] size Number of bytes
 * @param[out] out0 First share
 * @param[out] out1 Second share
 * @return FALSE when a buffer is missing, the outputs overlap, or there is no entropy
 */
mp_ret_t mp_crypto_sm3_secret(const void *data, unsigned int size, uint8_t out0[MP_CRYPTO_SM3_SIZE], uint8_t out1[MP_CRYPTO_SM3_SIZE]) {
	mp_crypto_sm3_t ctx;
	mp_ret_t ok;

	if(!out0 || !out1 || _sm3_hit(out0, MP_CRYPTO_SM3_SIZE, out1, MP_CRYPTO_SM3_SIZE))
		return(FALSE);
	if(size && !data)
		return(FALSE);
	if(mp_crypto_sm3_init_secret(&ctx) != TRUE)
		return(FALSE);
	ok = mp_crypto_sm3_update_secret(&ctx, data, size);
	if(ok == TRUE)
		ok = mp_crypto_sm3_final_shares(&ctx, out0, out1);
	if(ok != TRUE)
		_sm3_kill(&ctx);
	return(ok);
}

#endif

/**@}*/

#endif
