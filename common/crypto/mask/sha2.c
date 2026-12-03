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

#if defined(SUPPORT_COMMON_CRYPTO_MASK) && defined(MP_CRYPTO_SCA) && !defined(_MP_COMMON_CRYPTO_MASK_SHA2_C)
#define _MP_COMMON_CRYPTO_MASK_SHA2_C

#include <crypto/ct.h>
#include <crypto/mask.h>

/**
@defgroup mpCommonCryptoMaskSha2 Masked SHA-2

@ingroup mpCommonCryptoMask

@brief SHA-256, SHA-384, SHA-512 and SHA-1 on Boolean shares

Rotations, shifts and xors run share by share. Ch and Maj go through the
and gadget. Every addition goes through the masked adder. A public word
enters as (word, 0). The message length is public, so the padding branch
is too. One share of the working state is probed every 16 rounds.

@{
*/

#define _ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
#define _ROL32(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define _ROR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))

/* ~x = (~x0) ^ x1, so the NOT touches one share */
static void _ch32(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t e[2], const uint32_t f[2], const uint32_t g[2]) {
	uint32_t ne[2], t[2], u[2];

	ne[0] = ~e[0];
	ne[1] = e[1];
	mp_crypto_mask_and(rng, t, e, f);
	mp_crypto_mask_and(rng, u, ne, g);
	z[0] = t[0] ^ u[0];
	z[1] = t[1] ^ u[1];
	mp_crypto_wipe(ne, sizeof(ne));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(u, sizeof(u));
}

static void _maj32(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t a[2], const uint32_t b[2], const uint32_t c[2]) {
	uint32_t t[2], u[2], v[2];

	mp_crypto_mask_and(rng, t, a, b);
	mp_crypto_mask_and(rng, u, a, c);
	mp_crypto_mask_and(rng, v, b, c);
	z[0] = t[0] ^ u[0] ^ v[0];
	z[1] = t[1] ^ u[1] ^ v[1];
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(u, sizeof(u));
	mp_crypto_wipe(v, sizeof(v));
}

static void _ch64(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t e[2], const uint64_t f[2], const uint64_t g[2]) {
	uint64_t ne[2], t[2], u[2];

	ne[0] = ~e[0];
	ne[1] = e[1];
	mp_crypto_mask_and64(rng, t, e, f);
	mp_crypto_mask_and64(rng, u, ne, g);
	z[0] = t[0] ^ u[0];
	z[1] = t[1] ^ u[1];
	mp_crypto_wipe(ne, sizeof(ne));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(u, sizeof(u));
}

static void _maj64(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t a[2], const uint64_t b[2], const uint64_t c[2]) {
	uint64_t t[2], u[2], v[2];

	mp_crypto_mask_and64(rng, t, a, b);
	mp_crypto_mask_and64(rng, u, a, c);
	mp_crypto_mask_and64(rng, v, b, c);
	z[0] = t[0] ^ u[0] ^ v[0];
	z[1] = t[1] ^ u[1] ^ v[1];
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(u, sizeof(u));
	mp_crypto_wipe(v, sizeof(v));
}

static void _addc32(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], uint32_t k) {
	uint32_t c[2];

	c[0] = k;
	c[1] = 0;
	mp_crypto_mask_add(rng, z, x, c);
}

static void _addc64(mp_crypto_mask_rng_t *rng, uint64_t z[2], const uint64_t x[2], uint64_t k) {
	uint64_t c[2];

	c[0] = k;
	c[1] = 0;
	mp_crypto_mask_add64(rng, z, x, c);
}

static void _load32(uint32_t w[2], const uint8_t *p0, const uint8_t *p1) {
	w[0] = ((uint32_t)p0[0] << 24) | ((uint32_t)p0[1] << 16) | ((uint32_t)p0[2] << 8) | (uint32_t)p0[3];
	w[1] = ((uint32_t)p1[0] << 24) | ((uint32_t)p1[1] << 16) | ((uint32_t)p1[2] << 8) | (uint32_t)p1[3];
}

static void _store32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static void _load64(uint64_t w[2], const uint8_t *p0, const uint8_t *p1) {
	w[0] = ((uint64_t)p0[0] << 56) | ((uint64_t)p0[1] << 48) | ((uint64_t)p0[2] << 40) | ((uint64_t)p0[3] << 32) |
		((uint64_t)p0[4] << 24) | ((uint64_t)p0[5] << 16) | ((uint64_t)p0[6] << 8) | (uint64_t)p0[7];
	w[1] = ((uint64_t)p1[0] << 56) | ((uint64_t)p1[1] << 48) | ((uint64_t)p1[2] << 40) | ((uint64_t)p1[3] << 32) |
		((uint64_t)p1[4] << 24) | ((uint64_t)p1[5] << 16) | ((uint64_t)p1[6] << 8) | (uint64_t)p1[7];
}

static void _store64(uint8_t *p, uint64_t v) {
	p[0] = (uint8_t)(v >> 56);
	p[1] = (uint8_t)(v >> 48);
	p[2] = (uint8_t)(v >> 40);
	p[3] = (uint8_t)(v >> 32);
	p[4] = (uint8_t)(v >> 24);
	p[5] = (uint8_t)(v >> 16);
	p[6] = (uint8_t)(v >> 8);
	p[7] = (uint8_t)v;
}

static void _acc32(mp_crypto_mask_rng_t *rng, uint32_t *h0, uint32_t *h1, const uint32_t v[2]) {
	uint32_t s[2];

	s[0] = *h0;
	s[1] = *h1;
	mp_crypto_mask_add(rng, s, s, v);
	*h0 = s[0];
	*h1 = s[1];
	mp_crypto_wipe(s, sizeof(s));
}

static void _acc64(mp_crypto_mask_rng_t *rng, uint64_t *h0, uint64_t *h1, const uint64_t v[2]) {
	uint64_t s[2];

	s[0] = *h0;
	s[1] = *h1;
	mp_crypto_mask_add64(rng, s, s, v);
	*h0 = s[0];
	*h1 = s[1];
	mp_crypto_wipe(s, sizeof(s));
}

static const uint32_t _m256_k[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

static const uint32_t _m256_iv[8] = {
	0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
};

static void _m256_s0(uint32_t z[2], const uint32_t x[2]) {
	z[0] = _ROR32(x[0], 7) ^ _ROR32(x[0], 18) ^ (x[0] >> 3);
	z[1] = _ROR32(x[1], 7) ^ _ROR32(x[1], 18) ^ (x[1] >> 3);
}

static void _m256_s1(uint32_t z[2], const uint32_t x[2]) {
	z[0] = _ROR32(x[0], 17) ^ _ROR32(x[0], 19) ^ (x[0] >> 10);
	z[1] = _ROR32(x[1], 17) ^ _ROR32(x[1], 19) ^ (x[1] >> 10);
}

static void _m256_S0(uint32_t z[2], const uint32_t x[2]) {
	z[0] = _ROR32(x[0], 2) ^ _ROR32(x[0], 13) ^ _ROR32(x[0], 22);
	z[1] = _ROR32(x[1], 2) ^ _ROR32(x[1], 13) ^ _ROR32(x[1], 22);
}

static void _m256_S1(uint32_t z[2], const uint32_t x[2]) {
	z[0] = _ROR32(x[0], 6) ^ _ROR32(x[0], 11) ^ _ROR32(x[0], 25);
	z[1] = _ROR32(x[1], 6) ^ _ROR32(x[1], 11) ^ _ROR32(x[1], 25);
}

static void _m256_block(mp_crypto_mask_sha256_t *ctx, mp_crypto_mask_rng_t *rng) {
	uint32_t w[16][2];
	uint32_t a[2], b[2], c[2], d[2], e[2], f[2], g[2], h[2];
	uint32_t t1[2], t2[2], s[2], chv[2], maj[2], u0[2], u1[2], acc[2];
	const uint8_t *p0 = ctx->buf[0];
	const uint8_t *p1 = ctx->buf[1];
	unsigned int i;

	a[0] = ctx->h[0][0]; a[1] = ctx->h[1][0];
	b[0] = ctx->h[0][1]; b[1] = ctx->h[1][1];
	c[0] = ctx->h[0][2]; c[1] = ctx->h[1][2];
	d[0] = ctx->h[0][3]; d[1] = ctx->h[1][3];
	e[0] = ctx->h[0][4]; e[1] = ctx->h[1][4];
	f[0] = ctx->h[0][5]; f[1] = ctx->h[1][5];
	g[0] = ctx->h[0][6]; g[1] = ctx->h[1][6];
	h[0] = ctx->h[0][7]; h[1] = ctx->h[1][7];
	for(i = 0; i < 64; i++) {
		if(i < 16)
			_load32(w[i], p0 + i * 4u, p1 + i * 4u);
		else {
			_m256_s0(u0, w[(i + 1u) & 15u]);
			_m256_s1(u1, w[(i + 14u) & 15u]);
			mp_crypto_mask_add(rng, acc, w[i & 15u], u0);
			mp_crypto_mask_add(rng, acc, acc, u1);
			mp_crypto_mask_add(rng, w[i & 15u], acc, w[(i + 9u) & 15u]);
		}
		_m256_S1(s, e);
		_ch32(rng, chv, e, f, g);
		mp_crypto_mask_add(rng, t1, h, s);
		mp_crypto_mask_add(rng, t1, t1, chv);
		_addc32(rng, t1, t1, _m256_k[i]);
		mp_crypto_mask_add(rng, t1, t1, w[i & 15u]);
		_m256_S0(s, a);
		_maj32(rng, maj, a, b, c);
		mp_crypto_mask_add(rng, t2, s, maj);
		h[0] = g[0]; h[1] = g[1];
		g[0] = f[0]; g[1] = f[1];
		f[0] = e[0]; f[1] = e[1];
		mp_crypto_mask_add(rng, e, d, t1);
		d[0] = c[0]; d[1] = c[1];
		c[0] = b[0]; c[1] = b[1];
		b[0] = a[0]; b[1] = a[1];
		mp_crypto_mask_add(rng, a, t1, t2);
		if((i & 15u) == 0u)
			MP_CRYPTO_MASK_PROBE(a[0]);
	}
	_acc32(rng, &ctx->h[0][0], &ctx->h[1][0], a);
	_acc32(rng, &ctx->h[0][1], &ctx->h[1][1], b);
	_acc32(rng, &ctx->h[0][2], &ctx->h[1][2], c);
	_acc32(rng, &ctx->h[0][3], &ctx->h[1][3], d);
	_acc32(rng, &ctx->h[0][4], &ctx->h[1][4], e);
	_acc32(rng, &ctx->h[0][5], &ctx->h[1][5], f);
	_acc32(rng, &ctx->h[0][6], &ctx->h[1][6], g);
	_acc32(rng, &ctx->h[0][7], &ctx->h[1][7], h);
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(f, sizeof(f));
	mp_crypto_wipe(g, sizeof(g));
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(t2, sizeof(t2));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(chv, sizeof(chv));
	mp_crypto_wipe(maj, sizeof(maj));
	mp_crypto_wipe(u0, sizeof(u0));
	mp_crypto_wipe(u1, sizeof(u1));
	mp_crypto_wipe(acc, sizeof(acc));
}

/**
 * @brief Start a masked SHA-256
 *
 * The initial value is public, so one share is the word and the other is 0.
 * The caller passes a started generator to update and final.
 *
 * @param[out] ctx Context, owned by the caller
 */
void mp_crypto_mask_sha256_init(mp_crypto_mask_sha256_t *ctx) {
	unsigned int i;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	for(i = 0; i < 8; i++)
		ctx->h[0][i] = _m256_iv[i];
}

/**
 * @brief Absorb message shares
 *
 * in1 NULL means the bytes are public and enter as (byte, 0).
 *
 * @param[in,out] ctx Context
 * @param[in,out] rng Generator of this operation
 * @param[in] in0 First share, or the raw bytes when in1 is NULL
 * @param[in] in1 Second share, or NULL
 * @param[in] len Byte count, public
 */
void mp_crypto_mask_sha256_update(mp_crypto_mask_sha256_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len) {
	ctx->len += (uint64_t)len;
	while(len) {
		unsigned int room = 64u - ctx->pos;
		unsigned int take = (len < room) ? (unsigned int)len : room;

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
		if(ctx->pos == 64u) {
			_m256_block(ctx, rng);
			ctx->pos = 0;
			memset(ctx->buf[0], 0, 64);
			memset(ctx->buf[1], 0, 64);
		}
	}
}

/**
 * @brief End a masked SHA-256
 *
 * Writes 32 bytes as two shares and wipes the context. The caller xors the
 * shares when the digest is public.
 *
 * @param[in,out] ctx Context
 * @param[in,out] rng Generator of this operation
 * @param[out] out0 First share
 * @param[out] out1 Second share
 */
void mp_crypto_mask_sha256_final(mp_crypto_mask_sha256_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t out0[32], uint8_t out1[32]) {
	uint64_t bits = ctx->len << 3;
	unsigned int i;

	ctx->buf[0][ctx->pos] = (uint8_t)(ctx->buf[0][ctx->pos] ^ 0x80);
	ctx->pos++;
	if(ctx->pos > 56u) {
		memset(ctx->buf[0] + ctx->pos, 0, 64u - ctx->pos);
		memset(ctx->buf[1] + ctx->pos, 0, 64u - ctx->pos);
		_m256_block(ctx, rng);
		ctx->pos = 0;
	}
	memset(ctx->buf[0] + ctx->pos, 0, 56u - ctx->pos);
	memset(ctx->buf[1] + ctx->pos, 0, 56u - ctx->pos);
	for(i = 0; i < 8; i++) {
		ctx->buf[0][56u + i] = (uint8_t)(bits >> (56 - (i << 3)));
		ctx->buf[1][56u + i] = 0;
	}
	_m256_block(ctx, rng);
	for(i = 0; i < 8; i++)
		_store32(out0 + i * 4u, ctx->h[0][i]);
	__asm__ volatile("" ::: "memory");
	for(i = 0; i < 8; i++)
		_store32(out1 + i * 4u, ctx->h[1][i]);
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

static const uint64_t _m512_k[80] = {
	0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
	0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
	0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
	0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
	0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
	0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
	0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
	0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
	0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
	0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
	0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
	0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
	0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
	0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
	0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
	0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
	0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
	0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
	0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
	0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL,
};

static const uint64_t _m512_iv[8] = {
	0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
	0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL,
};

static const uint64_t _m384_iv[8] = {
	0xcbbb9d5dc1059ed8ULL, 0x629a292a367cd507ULL, 0x9159015a3070dd17ULL, 0x152fecd8f70e5939ULL,
	0x67332667ffc00b31ULL, 0x8eb44a8768581511ULL, 0xdb0c2e0d64f98fa7ULL, 0x47b5481dbefa4fa4ULL,
};

static void _m512_s0(uint64_t z[2], const uint64_t x[2]) {
	z[0] = _ROR64(x[0], 1) ^ _ROR64(x[0], 8) ^ (x[0] >> 7);
	z[1] = _ROR64(x[1], 1) ^ _ROR64(x[1], 8) ^ (x[1] >> 7);
}

static void _m512_s1(uint64_t z[2], const uint64_t x[2]) {
	z[0] = _ROR64(x[0], 19) ^ _ROR64(x[0], 61) ^ (x[0] >> 6);
	z[1] = _ROR64(x[1], 19) ^ _ROR64(x[1], 61) ^ (x[1] >> 6);
}

static void _m512_S0(uint64_t z[2], const uint64_t x[2]) {
	z[0] = _ROR64(x[0], 28) ^ _ROR64(x[0], 34) ^ _ROR64(x[0], 39);
	z[1] = _ROR64(x[1], 28) ^ _ROR64(x[1], 34) ^ _ROR64(x[1], 39);
}

static void _m512_S1(uint64_t z[2], const uint64_t x[2]) {
	z[0] = _ROR64(x[0], 14) ^ _ROR64(x[0], 18) ^ _ROR64(x[0], 41);
	z[1] = _ROR64(x[1], 14) ^ _ROR64(x[1], 18) ^ _ROR64(x[1], 41);
}

static void _m512_block(mp_crypto_mask_sha512_t *ctx, mp_crypto_mask_rng_t *rng) {
	uint64_t w[16][2];
	uint64_t a[2], b[2], c[2], d[2], e[2], f[2], g[2], h[2];
	uint64_t t1[2], t2[2], s[2], chv[2], maj[2], u0[2], u1[2], acc[2];
	const uint8_t *p0 = ctx->buf[0];
	const uint8_t *p1 = ctx->buf[1];
	unsigned int i;

	a[0] = ctx->h[0][0]; a[1] = ctx->h[1][0];
	b[0] = ctx->h[0][1]; b[1] = ctx->h[1][1];
	c[0] = ctx->h[0][2]; c[1] = ctx->h[1][2];
	d[0] = ctx->h[0][3]; d[1] = ctx->h[1][3];
	e[0] = ctx->h[0][4]; e[1] = ctx->h[1][4];
	f[0] = ctx->h[0][5]; f[1] = ctx->h[1][5];
	g[0] = ctx->h[0][6]; g[1] = ctx->h[1][6];
	h[0] = ctx->h[0][7]; h[1] = ctx->h[1][7];
	for(i = 0; i < 80; i++) {
		if(i < 16)
			_load64(w[i], p0 + i * 8u, p1 + i * 8u);
		else {
			_m512_s0(u0, w[(i + 1u) & 15u]);
			_m512_s1(u1, w[(i + 14u) & 15u]);
			mp_crypto_mask_add64(rng, acc, w[i & 15u], u0);
			mp_crypto_mask_add64(rng, acc, acc, u1);
			mp_crypto_mask_add64(rng, w[i & 15u], acc, w[(i + 9u) & 15u]);
		}
		_m512_S1(s, e);
		_ch64(rng, chv, e, f, g);
		mp_crypto_mask_add64(rng, t1, h, s);
		mp_crypto_mask_add64(rng, t1, t1, chv);
		_addc64(rng, t1, t1, _m512_k[i]);
		mp_crypto_mask_add64(rng, t1, t1, w[i & 15u]);
		_m512_S0(s, a);
		_maj64(rng, maj, a, b, c);
		mp_crypto_mask_add64(rng, t2, s, maj);
		h[0] = g[0]; h[1] = g[1];
		g[0] = f[0]; g[1] = f[1];
		f[0] = e[0]; f[1] = e[1];
		mp_crypto_mask_add64(rng, e, d, t1);
		d[0] = c[0]; d[1] = c[1];
		c[0] = b[0]; c[1] = b[1];
		b[0] = a[0]; b[1] = a[1];
		mp_crypto_mask_add64(rng, a, t1, t2);
		if((i & 15u) == 0u)
			MP_CRYPTO_MASK_PROBE(a[0]);
	}
	_acc64(rng, &ctx->h[0][0], &ctx->h[1][0], a);
	_acc64(rng, &ctx->h[0][1], &ctx->h[1][1], b);
	_acc64(rng, &ctx->h[0][2], &ctx->h[1][2], c);
	_acc64(rng, &ctx->h[0][3], &ctx->h[1][3], d);
	_acc64(rng, &ctx->h[0][4], &ctx->h[1][4], e);
	_acc64(rng, &ctx->h[0][5], &ctx->h[1][5], f);
	_acc64(rng, &ctx->h[0][6], &ctx->h[1][6], g);
	_acc64(rng, &ctx->h[0][7], &ctx->h[1][7], h);
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(f, sizeof(f));
	mp_crypto_wipe(g, sizeof(g));
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(t1, sizeof(t1));
	mp_crypto_wipe(t2, sizeof(t2));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(chv, sizeof(chv));
	mp_crypto_wipe(maj, sizeof(maj));
	mp_crypto_wipe(u0, sizeof(u0));
	mp_crypto_wipe(u1, sizeof(u1));
	mp_crypto_wipe(acc, sizeof(acc));
}

/**
 * @brief Start a masked SHA-512 or SHA-384
 *
 * outlen 48 selects the SHA-384 initial value and a 48-byte digest.
 * Any other length is SHA-512. The initial value is public.
 *
 * @param[out] ctx Context, owned by the caller
 * @param[in] outlen 64 for SHA-512, 48 for SHA-384
 */
void mp_crypto_mask_sha512_init(mp_crypto_mask_sha512_t *ctx, unsigned int outlen) {
	const uint64_t *iv = (outlen == 48u) ? _m384_iv : _m512_iv;
	unsigned int i;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	for(i = 0; i < 8; i++)
		ctx->h[0][i] = iv[i];
	ctx->outlen = (outlen == 48u) ? 48u : 64u;
}

/**
 * @brief Absorb message shares
 *
 * in1 NULL means the bytes are public and enter as (byte, 0).
 *
 * @param[in,out] ctx Context
 * @param[in,out] rng Generator of this operation
 * @param[in] in0 First share, or the raw bytes when in1 is NULL
 * @param[in] in1 Second share, or NULL
 * @param[in] len Byte count, public
 */
void mp_crypto_mask_sha512_update(mp_crypto_mask_sha512_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len) {
	ctx->len += (uint64_t)len;
	while(len) {
		unsigned int room = 128u - ctx->pos;
		unsigned int take = (len < room) ? (unsigned int)len : room;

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
		if(ctx->pos == 128u) {
			_m512_block(ctx, rng);
			ctx->pos = 0;
			memset(ctx->buf[0], 0, 128);
			memset(ctx->buf[1], 0, 128);
		}
	}
}

/**
 * @brief End a masked SHA-512 or SHA-384
 *
 * Writes outlen bytes as two shares and wipes the context.
 *
 * @param[in,out] ctx Context
 * @param[in,out] rng Generator of this operation
 * @param[out] out0 First share
 * @param[out] out1 Second share
 */
void mp_crypto_mask_sha512_final(mp_crypto_mask_sha512_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t *out0, uint8_t *out1) {
	uint64_t bits = ctx->len << 3;
	unsigned int words = (ctx->outlen == 48u) ? 6u : 8u;
	unsigned int i;

	ctx->buf[0][ctx->pos] = (uint8_t)(ctx->buf[0][ctx->pos] ^ 0x80);
	ctx->pos++;
	if(ctx->pos > 112u) {
		memset(ctx->buf[0] + ctx->pos, 0, 128u - ctx->pos);
		memset(ctx->buf[1] + ctx->pos, 0, 128u - ctx->pos);
		_m512_block(ctx, rng);
		ctx->pos = 0;
	}
	memset(ctx->buf[0] + ctx->pos, 0, 128u - ctx->pos);
	memset(ctx->buf[1] + ctx->pos, 0, 128u - ctx->pos);
	for(i = 0; i < 8; i++) {
		ctx->buf[0][120u + i] = (uint8_t)(bits >> (56 - (i << 3)));
		ctx->buf[1][120u + i] = 0;
	}
	_m512_block(ctx, rng);
	for(i = 0; i < words; i++)
		_store64(out0 + i * 8u, ctx->h[0][i]);
	__asm__ volatile("" ::: "memory");
	for(i = 0; i < words; i++)
		_store64(out1 + i * 8u, ctx->h[1][i]);
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

static const uint32_t _m1_iv[5] = {
	0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0,
};

static void _m1_block(mp_crypto_mask_sha1_t *ctx, mp_crypto_mask_rng_t *rng) {
	uint32_t w[16][2];
	uint32_t a[2], b[2], c[2], d[2], e[2];
	uint32_t t[2], s[2], fn[2];
	const uint8_t *p0 = ctx->buf[0];
	const uint8_t *p1 = ctx->buf[1];
	unsigned int i;
	uint32_t k;

	a[0] = ctx->h[0][0]; a[1] = ctx->h[1][0];
	b[0] = ctx->h[0][1]; b[1] = ctx->h[1][1];
	c[0] = ctx->h[0][2]; c[1] = ctx->h[1][2];
	d[0] = ctx->h[0][3]; d[1] = ctx->h[1][3];
	e[0] = ctx->h[0][4]; e[1] = ctx->h[1][4];
	for(i = 0; i < 80; i++) {
		if(i < 16)
			_load32(w[i], p0 + i * 4u, p1 + i * 4u);
		else {
			s[0] = w[(i + 13u) & 15u][0] ^ w[(i + 8u) & 15u][0] ^ w[(i + 2u) & 15u][0] ^ w[i & 15u][0];
			s[1] = w[(i + 13u) & 15u][1] ^ w[(i + 8u) & 15u][1] ^ w[(i + 2u) & 15u][1] ^ w[i & 15u][1];
			w[i & 15u][0] = _ROL32(s[0], 1);
			w[i & 15u][1] = _ROL32(s[1], 1);
		}
		if(i < 20) {
			_ch32(rng, fn, b, c, d);
			k = 0x5a827999u;
		}
		else if(i < 40) {
			fn[0] = b[0] ^ c[0] ^ d[0];
			fn[1] = b[1] ^ c[1] ^ d[1];
			k = 0x6ed9eba1u;
		}
		else if(i < 60) {
			/* (b & c) | (b & d) | (c & d) is Maj */
			_maj32(rng, fn, b, c, d);
			k = 0x8f1bbcdcu;
		}
		else {
			fn[0] = b[0] ^ c[0] ^ d[0];
			fn[1] = b[1] ^ c[1] ^ d[1];
			k = 0xca62c1d6u;
		}
		s[0] = _ROL32(a[0], 5);
		s[1] = _ROL32(a[1], 5);
		mp_crypto_mask_add(rng, t, s, fn);
		mp_crypto_mask_add(rng, t, t, e);
		_addc32(rng, t, t, k);
		mp_crypto_mask_add(rng, t, t, w[i & 15u]);
		e[0] = d[0]; e[1] = d[1];
		d[0] = c[0]; d[1] = c[1];
		c[0] = _ROL32(b[0], 30);
		c[1] = _ROL32(b[1], 30);
		b[0] = a[0]; b[1] = a[1];
		a[0] = t[0]; a[1] = t[1];
		if((i & 15u) == 0u)
			MP_CRYPTO_MASK_PROBE(a[0]);
	}
	_acc32(rng, &ctx->h[0][0], &ctx->h[1][0], a);
	_acc32(rng, &ctx->h[0][1], &ctx->h[1][1], b);
	_acc32(rng, &ctx->h[0][2], &ctx->h[1][2], c);
	_acc32(rng, &ctx->h[0][3], &ctx->h[1][3], d);
	_acc32(rng, &ctx->h[0][4], &ctx->h[1][4], e);
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(fn, sizeof(fn));
}

/**
 * @brief Start a masked SHA-1
 *
 * The initial value is public. Kept for HMAC; SHA-1 itself is not a MAC.
 *
 * @param[out] ctx Context, owned by the caller
 */
void mp_crypto_mask_sha1_init(mp_crypto_mask_sha1_t *ctx) {
	unsigned int i;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	for(i = 0; i < 5; i++)
		ctx->h[0][i] = _m1_iv[i];
}

/**
 * @brief Absorb message shares
 *
 * in1 NULL means the bytes are public and enter as (byte, 0).
 *
 * @param[in,out] ctx Context
 * @param[in,out] rng Generator of this operation
 * @param[in] in0 First share, or the raw bytes when in1 is NULL
 * @param[in] in1 Second share, or NULL
 * @param[in] len Byte count, public
 */
void mp_crypto_mask_sha1_update(mp_crypto_mask_sha1_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len) {
	ctx->len += (uint64_t)len;
	while(len) {
		unsigned int room = 64u - ctx->pos;
		unsigned int take = (len < room) ? (unsigned int)len : room;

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
		if(ctx->pos == 64u) {
			_m1_block(ctx, rng);
			ctx->pos = 0;
			memset(ctx->buf[0], 0, 64);
			memset(ctx->buf[1], 0, 64);
		}
	}
}

/**
 * @brief End a masked SHA-1
 *
 * Writes 20 bytes as two shares and wipes the context.
 *
 * @param[in,out] ctx Context
 * @param[in,out] rng Generator of this operation
 * @param[out] out0 First share
 * @param[out] out1 Second share
 */
void mp_crypto_mask_sha1_final(mp_crypto_mask_sha1_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t out0[20], uint8_t out1[20]) {
	uint64_t bits = ctx->len << 3;
	unsigned int i;

	ctx->buf[0][ctx->pos] = (uint8_t)(ctx->buf[0][ctx->pos] ^ 0x80);
	ctx->pos++;
	if(ctx->pos > 56u) {
		memset(ctx->buf[0] + ctx->pos, 0, 64u - ctx->pos);
		memset(ctx->buf[1] + ctx->pos, 0, 64u - ctx->pos);
		_m1_block(ctx, rng);
		ctx->pos = 0;
	}
	memset(ctx->buf[0] + ctx->pos, 0, 56u - ctx->pos);
	memset(ctx->buf[1] + ctx->pos, 0, 56u - ctx->pos);
	for(i = 0; i < 8; i++) {
		ctx->buf[0][56u + i] = (uint8_t)(bits >> (56 - (i << 3)));
		ctx->buf[1][56u + i] = 0;
	}
	_m1_block(ctx, rng);
	for(i = 0; i < 5; i++)
		_store32(out0 + i * 4u, ctx->h[0][i]);
	__asm__ volatile("" ::: "memory");
	for(i = 0; i < 5; i++)
		_store32(out1 + i * 4u, ctx->h[1][i]);
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

#undef _ROR32
#undef _ROL32
#undef _ROR64

/**@}*/

#endif
