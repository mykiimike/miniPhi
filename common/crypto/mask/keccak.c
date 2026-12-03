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

#if defined(SUPPORT_COMMON_CRYPTO_MASK) && defined(MP_CRYPTO_SCA) && !defined(_MP_COMMON_CRYPTO_MASK_KECCAK_C)
#define _MP_COMMON_CRYPTO_MASK_KECCAK_C

#include <crypto/ct.h>
#include <crypto/mask.h>

/**
 * Keccak-f[1600] sponge on two Boolean shares.
 *
 * Theta, rho and pi are linear, so each share is updated on its own.
 * Iota adds the public round constant to share 0. Chi is a ^ (~b & c):
 * the NOT flips one share of b (flipping both would leave b unchanged,
 * because ~b0 ^ ~b1 = b0 ^ b1), and the product is mp_crypto_mask_and64.
 * That gadget refreshes its second operand. The first operand is
 * refreshed here, so the three uses of one lane in a row do not meet
 * outside a gadget. Lanes are little-endian, the same layout as shake.c.
 * A remainder by 5 would be a long multiply on Cortex-M3; the index
 * tables are that remainder.
 */

static const uint64_t _k1600_rc[24] = {
	0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL, 0x8000000080008000ULL,
	0x000000000000808bULL, 0x0000000080000001ULL, 0x8000000080008081ULL, 0x8000000000008009ULL,
	0x000000000000008aULL, 0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
	0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL,
	0x8000000000008002ULL, 0x8000000000000080ULL, 0x000000000000800aULL, 0x800000008000000aULL,
	0x8000000080008081ULL, 0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL,
};

static const uint8_t _k1600_rot[25] = {
	 0,  1, 62, 28, 27,
	36, 44,  6, 55, 20,
	 3, 10, 43, 25, 39,
	41, 45, 15, 21,  8,
	18,  2, 61, 56, 14,
};

static const uint8_t _k1600_xp1[5] = { 1, 2, 3, 4, 0 };
static const uint8_t _k1600_xp2[5] = { 2, 3, 4, 0, 1 };
static const uint8_t _k1600_xm1[5] = { 4, 0, 1, 2, 3 };

/* (2*x + 3*y) mod 5. Row x, column y. */
static const uint8_t _k1600_pi[5][5] = {
	{ 0, 3, 1, 4, 2 },
	{ 2, 0, 3, 1, 4 },
	{ 4, 2, 0, 3, 1 },
	{ 1, 4, 2, 0, 3 },
	{ 3, 1, 4, 2, 0 },
};

static uint64_t _k1600_w(uint64_t x) {
	uint32_t lo = mp_ct_barrier((uint32_t)x);
	uint32_t hi = mp_ct_barrier((uint32_t)(x >> 32));

	return(((uint64_t)hi << 32) | lo);
}

/* n == 0 is lane (0, 0). A shift of 64 is undefined. n is a public offset. */
static uint64_t _k1600_rol(uint64_t x, unsigned int n) {
	if(!n)
		return(x);
	return(_k1600_w((x << n) | (x >> (64u - n))));
}

static unsigned int _k1600_lane(unsigned int x, unsigned int y) {
	return(x + (y << 2) + y);
}

static void _k1600_theta(uint64_t *a) {
	uint64_t c[5], d;
	unsigned int x, y;

	for(x = 0; x < 5; x++)
		c[x] = _k1600_w(a[x] ^ a[x + 5] ^ a[x + 10] ^ a[x + 15] ^ a[x + 20]);
	for(x = 0; x < 5; x++) {
		d = _k1600_w(c[_k1600_xm1[x]] ^ _k1600_rol(c[_k1600_xp1[x]], 1));
		for(y = 0; y < 5; y++)
			a[_k1600_lane(x, y)] = _k1600_w(a[_k1600_lane(x, y)] ^ d);
	}
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(&d, sizeof(d));
}

static void _k1600_rhopi(uint64_t *a) {
	uint64_t t[25];
	unsigned int x, y, i;

	for(x = 0; x < 5; x++) {
		for(y = 0; y < 5; y++) {
			unsigned int src = _k1600_lane(x, y);
			unsigned int dst = _k1600_lane(y, _k1600_pi[x][y]);

			t[dst] = _k1600_w(_k1600_rol(a[src], _k1600_rot[src]));
		}
	}
	for(i = 0; i < 25; i++)
		a[i] = _k1600_w(t[i]);
	mp_crypto_wipe(t, sizeof(t));
}

/**
 * 24 rounds * (5 chi lanes * 2 halves + 3 lane samples) = 312 probes.
 * Share 0 only: the Hamming distance to the other share would be the lane.
 */
static void _k1600_chi(mp_crypto_mask_rng_t *rng, uint64_t a[2][25]) {
	unsigned int y, x;

	for(y = 0; y < 5; y++) {
		uint64_t p[5][2];
		uint64_t b[2], c[2], z[2];

		for(x = 0; x < 5; x++) {
			unsigned int lane = _k1600_lane(x, y);

			p[x][0] = _k1600_w(a[0][lane]);
			p[x][1] = _k1600_w(a[1][lane]);
		}
		for(x = 0; x < 5; x++) {
			unsigned int lane = _k1600_lane(x, y);

			b[0] = p[_k1600_xp1[x]][0];
			b[1] = p[_k1600_xp1[x]][1];
			mp_crypto_mask_refresh64(rng, b);
			b[0] = _k1600_w(~b[0]);
			c[0] = p[_k1600_xp2[x]][0];
			c[1] = p[_k1600_xp2[x]][1];
			/* c is the second operand, so and64 refreshes it */
			mp_crypto_mask_and64(rng, z, b, c);
			a[0][lane] = _k1600_w(p[x][0] ^ z[0]);
			a[1][lane] = _k1600_w(p[x][1] ^ z[1]);
			if(x == 0u) {
				MP_CRYPTO_MASK_PROBE(a[0][lane]);
				MP_CRYPTO_MASK_PROBE(a[0][lane] >> 32);
			}
			mp_crypto_wipe(b, sizeof(b));
			mp_crypto_wipe(c, sizeof(c));
			mp_crypto_wipe(z, sizeof(z));
		}
		mp_crypto_wipe(p, sizeof(p));
	}
}

static void _k1600_permute(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng) {
	unsigned int r, s;

	for(r = 0; r < 24; r++) {
		for(s = 0; s < 2; s++)
			_k1600_theta(ctx->a[s]);
		for(s = 0; s < 2; s++)
			_k1600_rhopi(ctx->a[s]);
		_k1600_chi(rng, ctx->a);
		/* round constant is public */
		ctx->a[0][0] = _k1600_w(ctx->a[0][0] ^ _k1600_rc[r]);
		MP_CRYPTO_MASK_PROBE(ctx->a[0][2]);
		MP_CRYPTO_MASK_PROBE(ctx->a[0][10]);
		MP_CRYPTO_MASK_PROBE(ctx->a[0][20]);
	}
}

static void _k1600_xor_byte(uint64_t *lane, unsigned int off, uint8_t b) {
	*lane = _k1600_w(*lane ^ ((uint64_t)b << (off << 3)));
}

/**
 * @brief Zero the state and set the rate and the domain byte
 * @param[out] ctx Sponge
 * @param[in] rate Rate in bytes (168 SHAKE128, 136 SHAKE256 and SHA3-256, 72 SHA3-512)
 * @param[in] pad Domain byte, 0x1F for SHAKE and 0x06 for SHA3
 */
void mp_crypto_mask_keccak_init(mp_crypto_mask_keccak_t *ctx, unsigned int rate, uint8_t pad) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->rate = rate;
	ctx->pad = pad;
}

static void _k1600_pad(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng) {
	unsigned int last = ctx->rate - 1u;
	uint8_t dom = ctx->pad;

	/* pad10*1. The domain and the final bit share a byte when the
	 * message ends on the last byte of the rate. Both are public. */
	if(ctx->pos == last)
		dom = (uint8_t)(dom | 0x80u);
	_k1600_xor_byte(&ctx->a[0][ctx->pos >> 3], ctx->pos & 7u, dom);
	if(ctx->pos != last)
		_k1600_xor_byte(&ctx->a[0][last >> 3], last & 7u, 0x80u);
	_k1600_permute(ctx, rng);
	ctx->squeezing = 1;
	ctx->pos = 0;
}

/**
 * @brief XOR input into the rate
 *
 * in1 NULL is a public input: those bytes are XORed into share 0 and
 * share 1 is left as it is. Otherwise in0 and in1 are the two shares
 * and each is XORed into its own state share. They are never combined.
 * A full rate block is permuted before the call returns, so a message
 * that ends on the rate boundary leaves the next block empty for the pad.
 *
 * @param[in,out] ctx Sponge
 * @param[in,out] rng Generator
 * @param[in] in0 First share, or the public bytes when in1 is NULL
 * @param[in] in1 Second share, or NULL
 * @param[in] len Bytes. Public.
 */
void mp_crypto_mask_keccak_absorb(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng, const uint8_t *in0, const uint8_t *in1, size_t len) {
	while(len) {
		size_t n = ctx->rate - ctx->pos, i;

		if(n > len)
			n = len;
		/* one share over the whole chunk, then the other: x0 and x1 of a
		 * byte never sit in the same register back to back */
		for(i = 0; i < n; i++)
			_k1600_xor_byte(&ctx->a[0][(ctx->pos + i) >> 3], (ctx->pos + i) & 7u, in0[i]);
		__asm__ volatile("" ::: "memory");
		if(in1) {
			for(i = 0; i < n; i++)
				_k1600_xor_byte(&ctx->a[1][(ctx->pos + i) >> 3], (ctx->pos + i) & 7u, in1[i]);
			in1 += n;
		}
		in0 += n;
		len -= n;
		ctx->pos += (unsigned int)n;
		if(ctx->pos == ctx->rate) {
			_k1600_permute(ctx, rng);
			ctx->pos = 0;
		}
	}
}

/**
 * @brief Pad on the first call, then emit output shares
 *
 * The two outputs XOR to the sponge bytes. They stay shared: a later
 * step that the protocol allows to reveal (a digest, a ciphertext)
 * combines them. The first call applies the pad and permutes; a later
 * call continues from the byte already reached. The next rate block is
 * permuted only when a further byte is pulled.
 *
 * @param[in,out] ctx Sponge
 * @param[in,out] rng Generator
 * @param[out] out0 First share
 * @param[out] out1 Second share
 * @param[in] len Bytes. Public.
 */
void mp_crypto_mask_keccak_squeeze(mp_crypto_mask_keccak_t *ctx, mp_crypto_mask_rng_t *rng, uint8_t *out0, uint8_t *out1, size_t len) {
	size_t i;

	if(!ctx->squeezing)
		_k1600_pad(ctx, rng);
	while(len) {
		size_t n;

		if(ctx->pos == ctx->rate) {
			_k1600_permute(ctx, rng);
			ctx->pos = 0;
		}
		n = ctx->rate - ctx->pos;
		if(n > len)
			n = len;
		for(i = 0; i < n; i++)
			out0[i] = (uint8_t)(ctx->a[0][(ctx->pos + i) >> 3] >> (((ctx->pos + i) & 7u) << 3));
		__asm__ volatile("" ::: "memory");
		for(i = 0; i < n; i++)
			out1[i] = (uint8_t)(ctx->a[1][(ctx->pos + i) >> 3] >> (((ctx->pos + i) & 7u) << 3));
		out0 += n;
		out1 += n;
		len -= n;
		ctx->pos += (unsigned int)n;
	}
}

/**
 * @brief Wipe the sponge state
 * @param[out] ctx Sponge
 */
void mp_crypto_mask_keccak_wipe(mp_crypto_mask_keccak_t *ctx) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
}

#endif
