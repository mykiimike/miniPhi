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

#if defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S) && !defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2)
#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2
#endif
#if defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2) && !defined(SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S)
#define SUPPORT_COMMON_CRYPTO_HASH_BLAKE2S
#endif

#ifdef SUPPORT_COMMON_CRYPTO_HASH_BLAKE2

#include <crypto/blake2.h>
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/*
 * Under MP_CRYPTO_SCA a key, and init_secret(), run the compression on
 * Boolean shares. Additions go through mp_crypto_mask_add64 (576 per
 * block: 12 rounds, 8 G, 6 adds). The public init stays the plain
 * compression and is not a masked path for HMAC. A missing generator
 * returns FALSE and does not fall back to the plain compression.
 */
#if MP_CRYPTO_BLAKE2B

/**
@defgroup mpCommonBlake2b BLAKE2b

@ingroup mpCommonBlake2

@brief BLAKE2b, digest length 1..64 (RFC 7693)

The caller owns the context. outlen is the parameter block's digest
length. A 32-byte digest of "abc" is not the first 32 bytes of the
64-byte digest. A full block stays buffered until another byte arrives
or the digest ends, so the last block can carry the final flag. The
byte counter is 128 bits (t0, t1).

@{
*/

#define ROR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))

static const uint64_t _blake2b_iv[8] = {
	0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
	0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL,
};

/* 12 rounds: the 10 BLAKE2s rows, then row 0 and row 1 again. */
static const uint8_t _blake2b_sigma[12][16] = {
	{  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15 },
	{ 14, 10,  4,  8,  9, 15, 13,  6,  1, 12,  0,  2, 11,  7,  5,  3 },
	{ 11,  8, 12,  0,  5,  2, 15, 13, 10, 14,  3,  6,  7,  1,  9,  4 },
	{  7,  9,  3,  1, 13, 12, 11, 14,  2,  6,  5, 10,  4,  0, 15,  8 },
	{  9,  0,  5,  7,  2,  4, 10, 15, 14,  1, 11, 12,  6,  8,  3, 13 },
	{  2, 12,  6, 10,  0, 11,  8,  3,  4, 13,  7,  5, 15, 14,  1,  9 },
	{ 12,  5,  1, 15, 14, 13,  4, 10,  0,  7,  6,  3,  9,  2,  8, 11 },
	{ 13, 11,  7, 14, 12,  1,  3,  9,  5,  0, 15,  4,  8,  6,  2, 10 },
	{  6, 15, 14,  9, 11,  3,  0,  8, 12,  2, 13,  7,  1,  4, 10,  5 },
	{ 10,  2,  8,  4,  7,  6,  1,  5, 15, 11,  9, 14,  3, 12, 13,  0 },
	{  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15 },
	{ 14, 10,  4,  8,  9, 15, 13,  6,  1, 12,  0,  2, 11,  7,  5,  3 },
};

static uint64_t _blake2b_load(const uint8_t *p) {
	return((uint64_t)p[0] | ((uint64_t)p[1] << 8) | ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24)
		| ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) | ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56));
}

static void _blake2b_store(uint8_t *p, uint64_t value) {
	p[0] = (uint8_t)value;
	p[1] = (uint8_t)(value >> 8);
	p[2] = (uint8_t)(value >> 16);
	p[3] = (uint8_t)(value >> 24);
	p[4] = (uint8_t)(value >> 32);
	p[5] = (uint8_t)(value >> 40);
	p[6] = (uint8_t)(value >> 48);
	p[7] = (uint8_t)(value >> 56);
}

#define G(a, b, c, d, x, y) do { \
	v[a] = v[a] + v[b] + m[x]; \
	v[d] = ROR64(v[d] ^ v[a], 32); \
	v[c] = v[c] + v[d]; \
	v[b] = ROR64(v[b] ^ v[c], 24); \
	v[a] = v[a] + v[b] + m[y]; \
	v[d] = ROR64(v[d] ^ v[a], 16); \
	v[c] = v[c] + v[d]; \
	v[b] = ROR64(v[b] ^ v[c], 63); \
} while(0)

static void _blake2b_kill(mp_crypto_blake2b_t *ctx) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->dead = 1;
}

static int _blake2b_overlap(const void *a, size_t n, const void *b, size_t m) {
	uintptr_t x = (uintptr_t)a;
	uintptr_t y = (uintptr_t)b;

	if(!n || !m)
		return(0);
	return(x < y ? y - x < n : x - y < m);
}

/* FALSE, context dead, when t1:t0 + used would wrap the 128-bit counter. */
static mp_ret_t _blake2b_add_count(mp_crypto_blake2b_t *ctx) {
	uint64_t used = ctx->used;

	if(ctx->t1 == UINT64_MAX && ctx->t0 > UINT64_MAX - used) {
		_blake2b_kill(ctx);
		return(FALSE);
	}
	ctx->t0 += used;
	if(ctx->t0 < used)
		ctx->t1++;
	return(TRUE);
}

static mp_ret_t _blake2b_compress(mp_crypto_blake2b_t *ctx, uint8_t *block, int last) {
	uint64_t m[16];
	uint64_t v[16];
	int i, round;

	if(_blake2b_add_count(ctx) != TRUE)
		return(FALSE);
	for(i = 0; i < 16; i++)
		m[i] = _blake2b_load(block + i * 8);
	for(i = 0; i < 8; i++) {
		v[i] = ctx->state[i];
		v[i + 8] = _blake2b_iv[i];
	}
	v[12] ^= ctx->t0;
	v[13] ^= ctx->t1;
	if(last)
		v[14] ^= ~UINT64_C(0);

	for(round = 0; round < 12; round++) {
		const uint8_t *s = _blake2b_sigma[round];

		G(0, 4,  8, 12, s[ 0], s[ 1]);
		G(1, 5,  9, 13, s[ 2], s[ 3]);
		G(2, 6, 10, 14, s[ 4], s[ 5]);
		G(3, 7, 11, 15, s[ 6], s[ 7]);
		G(0, 5, 10, 15, s[ 8], s[ 9]);
		G(1, 6, 11, 12, s[10], s[11]);
		G(2, 7,  8, 13, s[12], s[13]);
		G(3, 4,  9, 14, s[14], s[15]);
	}

	for(i = 0; i < 8; i++)
		ctx->state[i] ^= v[i] ^ v[i + 8];
	ctx->used = 0;
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(block, MP_CRYPTO_BLAKE2B_BLOCK);
	return(TRUE);
}

#undef G

static mp_ret_t _blake2b_absorb(mp_crypto_blake2b_t *ctx, const uint8_t *data, unsigned int size) {
	while(size > 0) {
		unsigned int fill = (unsigned int)MP_CRYPTO_BLAKE2B_BLOCK - ctx->used;

		if(size > fill) {
			memcpy(ctx->block + ctx->used, data, fill);
			ctx->used = MP_CRYPTO_BLAKE2B_BLOCK;
			if(_blake2b_compress(ctx, ctx->block, 0) != TRUE)
				return(FALSE);
			data += fill;
			size -= fill;
		}
		else {
			memcpy(ctx->block + ctx->used, data, size);
			ctx->used = (uint8_t)(ctx->used + size);
			return(TRUE);
		}
	}
	return(TRUE);
}

static void _blake2b_prime(mp_crypto_blake2b_t *ctx, const uint8_t *key, unsigned int keylen, unsigned int outlen) {
	memcpy(ctx->state, _blake2b_iv, sizeof(ctx->state));
	ctx->state[0] ^= (uint64_t)(0x01010000UL | ((uint32_t)keylen << 8) | (uint32_t)outlen);
	ctx->t0 = 0;
	ctx->t1 = 0;
	ctx->used = 0;
	ctx->outlen = (uint8_t)outlen;
	mp_crypto_wipe(ctx->block, sizeof(ctx->block));
	if(keylen > 0) {
		memcpy(ctx->block, key, keylen);
		ctx->used = MP_CRYPTO_BLAKE2B_BLOCK;
	}
	ctx->dead = 0;
#ifdef MP_CRYPTO_SCA
	mp_crypto_wipe(ctx->sh_state, sizeof(ctx->sh_state));
	mp_crypto_wipe(ctx->sh_block, sizeof(ctx->sh_block));
	ctx->masked = 0;
	ctx->keyed = 0;
#endif
}

#ifdef MP_CRYPTO_SCA

static void _blake2b_xor_rot(uint64_t x[2], const uint64_t y[2], unsigned int n) {
	uint64_t a = mp_ct_barrier64(x[0] ^ y[0]);
	uint64_t b = mp_ct_barrier64(x[1] ^ y[1]);

	x[0] = mp_ct_barrier64((a >> n) | (a << (64u - n)));
	x[1] = mp_ct_barrier64((b >> n) | (b << (64u - n)));
}

/* Six masked additions. Twelve rounds of eight of these are 576. */
static void _blake2b_g(mp_crypto_mask_rng_t *rng, uint64_t v[][2], uint64_t m[][2], int a, int b, int c, int d, int x, int y) {
	mp_crypto_mask_add64(rng, v[a], v[a], v[b]);
	mp_crypto_mask_add64(rng, v[a], v[a], m[x]);
	_blake2b_xor_rot(v[d], v[a], 32);
	mp_crypto_mask_add64(rng, v[c], v[c], v[d]);
	_blake2b_xor_rot(v[b], v[c], 24);
	mp_crypto_mask_add64(rng, v[a], v[a], v[b]);
	mp_crypto_mask_add64(rng, v[a], v[a], m[y]);
	_blake2b_xor_rot(v[d], v[a], 16);
	mp_crypto_mask_add64(rng, v[c], v[c], v[d]);
	_blake2b_xor_rot(v[b], v[c], 63);
	MP_CRYPTO_MASK_PROBE((uint32_t)v[b][0]);
}

static void _blake2b_put_byte(uint64_t block[][2], unsigned int index, uint8_t s0, uint8_t s1) {
	unsigned int wi = index >> 3;
	unsigned int sh = (index & 7u) << 3;
	uint64_t mask = (uint64_t)0xff << sh;

	block[wi][0] = (block[wi][0] & ~mask) | ((uint64_t)s0 << sh);
	block[wi][1] = (block[wi][1] & ~mask) | ((uint64_t)s1 << sh);
	mp_crypto_wipe(&s0, sizeof(s0));
	mp_crypto_wipe(&s1, sizeof(s1));
}

/* p1 set: that byte is already a share. p1 NULL and secret: mask the raw byte. */
static void _blake2b_absorb_byte(mp_crypto_mask_rng_t *rng, uint64_t block[][2], unsigned int index, uint8_t b0, const uint8_t *p1, int secret) {
	uint8_t s0, s1;

	if(p1) {
		uint32_t s[2];

		s[0] = b0;
		s[1] = *p1;
		mp_crypto_mask_refresh(rng, s);
		s0 = (uint8_t)s[0];
		s1 = (uint8_t)s[1];
		mp_crypto_wipe(s, sizeof(s));
	}
	else if(secret) {
		s1 = (uint8_t)mp_crypto_mask_word(rng);
		s0 = (uint8_t)(b0 ^ s1);
	}
	else {
		s0 = b0;
		s1 = 0;
	}
	_blake2b_put_byte(block, index, s0, s1);
	mp_crypto_wipe(&s0, sizeof(s0));
	mp_crypto_wipe(&s1, sizeof(s1));
}

static uint64_t _blake2b_mask64(mp_crypto_mask_rng_t *rng) {
	uint64_t lo = mp_crypto_mask_word(rng);
	uint64_t hi = mp_crypto_mask_word(rng);

	return(lo | (hi << 32));
}

static mp_ret_t _blake2b_compress_masked(mp_crypto_blake2b_t *ctx, mp_crypto_mask_rng_t *rng, int last) {
	uint64_t m[16][2];
	uint64_t v[16][2];
	int i, round;

	if(_blake2b_add_count(ctx) != TRUE)
		return(FALSE);
	for(i = 0; i < 8; i++)
		mp_crypto_mask_refresh64(rng, ctx->sh_state[i]);
	for(i = 0; i < 16; i++) {
		mp_crypto_mask_refresh64(rng, ctx->sh_block[i]);
		m[i][0] = ctx->sh_block[i][0];
		m[i][1] = ctx->sh_block[i][1];
		MP_CRYPTO_MASK_PROBE((uint32_t)m[i][0]);
	}
	for(i = 0; i < 8; i++) {
		v[i][0] = ctx->sh_state[i][0];
		v[i][1] = ctx->sh_state[i][1];
		v[i + 8][0] = _blake2b_iv[i];
		v[i + 8][1] = 0;
	}
	v[12][0] = mp_ct_barrier64(v[12][0] ^ ctx->t0);
	v[13][0] = mp_ct_barrier64(v[13][0] ^ ctx->t1);
	if(last)
		v[14][0] = mp_ct_barrier64(v[14][0] ^ ~UINT64_C(0));
	for(round = 0; round < 12; round++) {
		const uint8_t *s = _blake2b_sigma[round];

		_blake2b_g(rng, v, m, 0, 4,  8, 12, s[ 0], s[ 1]);
		_blake2b_g(rng, v, m, 1, 5,  9, 13, s[ 2], s[ 3]);
		_blake2b_g(rng, v, m, 2, 6, 10, 14, s[ 4], s[ 5]);
		_blake2b_g(rng, v, m, 3, 7, 11, 15, s[ 6], s[ 7]);
		_blake2b_g(rng, v, m, 0, 5, 10, 15, s[ 8], s[ 9]);
		_blake2b_g(rng, v, m, 1, 6, 11, 12, s[10], s[11]);
		_blake2b_g(rng, v, m, 2, 7,  8, 13, s[12], s[13]);
		_blake2b_g(rng, v, m, 3, 4,  9, 14, s[14], s[15]);
	}
	for(i = 0; i < 8; i++) {
		ctx->sh_state[i][0] = mp_ct_barrier64(ctx->sh_state[i][0] ^ v[i][0] ^ v[i + 8][0]);
		ctx->sh_state[i][1] = mp_ct_barrier64(ctx->sh_state[i][1] ^ v[i][1] ^ v[i + 8][1]);
	}
	MP_CRYPTO_MASK_PROBE((uint32_t)ctx->sh_state[0][0]);
	ctx->used = 0;
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(ctx->sh_block, sizeof(ctx->sh_block));
	return(TRUE);
}

/* key1 NULL: key0 is raw and is split one byte at a time. No clear key block. */
static void _blake2b_share_key_word(mp_crypto_mask_rng_t *rng, uint64_t out[2], const uint8_t *k0, const uint8_t *k1, unsigned int keylen, unsigned int word) {
	unsigned int base = word << 3;
	unsigned int b;

	out[0] = 0;
	out[1] = 0;
	for(b = 0; b < 8u; b++) {
		unsigned int sh = b << 3;
		unsigned int pos = base + b;
		uint8_t s0 = 0;
		uint8_t s1 = 0;

		if(pos < keylen) {
			if(k1) {
				s0 = k0[pos];
				s1 = k1[pos];
			}
			else {
				s1 = (uint8_t)mp_crypto_mask_word(rng);
				s0 = (uint8_t)(k0[pos] ^ s1);
			}
		}
		out[0] |= (uint64_t)s0 << sh;
		out[1] |= (uint64_t)s1 << sh;
		mp_crypto_wipe(&s0, sizeof(s0));
		mp_crypto_wipe(&s1, sizeof(s1));
	}
	mp_crypto_mask_refresh64(rng, out);
	MP_CRYPTO_MASK_PROBE((uint32_t)out[0]);
}

static mp_ret_t _blake2b_init_masked(mp_crypto_blake2b_t *ctx, const uint8_t *key0, const uint8_t *key1, unsigned int keylen, unsigned int outlen) {
	mp_crypto_mask_rng_t rng;
	uint64_t param;
	int i;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(mp_crypto_mask_start(&rng) != TRUE) {
		ctx->dead = 1;
		return(FALSE);
	}
	param = (uint64_t)(0x01010000UL | ((uint32_t)keylen << 8) | (uint32_t)outlen);
	for(i = 0; i < 8; i++) {
		uint64_t w = _blake2b_iv[i];
		uint64_t r;

		if(i == 0)
			w ^= param;
		r = _blake2b_mask64(&rng);
		ctx->sh_state[i][0] = r;
		ctx->sh_state[i][1] = mp_ct_barrier64(w ^ r);
		mp_crypto_mask_refresh64(&rng, ctx->sh_state[i]);
		MP_CRYPTO_MASK_PROBE((uint32_t)ctx->sh_state[i][0]);
		mp_crypto_wipe(&w, sizeof(w));
		mp_crypto_wipe(&r, sizeof(r));
	}
	for(i = 0; i < 16; i++) {
		if(keylen)
			_blake2b_share_key_word(&rng, ctx->sh_block[i], key0, key1, keylen, (unsigned int)i);
		else {
			ctx->sh_block[i][0] = 0;
			ctx->sh_block[i][1] = 0;
		}
	}
	mp_crypto_mask_stop(&rng);
	ctx->t0 = 0;
	ctx->t1 = 0;
	ctx->used = keylen ? (uint8_t)MP_CRYPTO_BLAKE2B_BLOCK : 0;
	ctx->outlen = (uint8_t)outlen;
	ctx->masked = 1;
	ctx->keyed = keylen ? 1 : 0;
	ctx->dead = 0;
	return(TRUE);
}

static mp_ret_t _blake2b_absorb_masked(mp_crypto_blake2b_t *ctx, const uint8_t *p0, const uint8_t *p1, unsigned int size, int secret) {
	mp_crypto_mask_rng_t rng;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	while(size > 0) {
		unsigned int fill = (unsigned int)MP_CRYPTO_BLAKE2B_BLOCK - ctx->used;
		unsigned int take = size > fill ? fill : size;
		unsigned int i;
		int more = size > fill;

		for(i = 0; i < take; i++)
			_blake2b_absorb_byte(&rng, ctx->sh_block, ctx->used + i, p0[i], p1 ? p1 + i : NULL, secret);
		ctx->used = (uint8_t)(ctx->used + take);
		p0 += take;
		if(p1)
			p1 += take;
		size -= take;
		if(more) {
			if(_blake2b_compress_masked(ctx, &rng, 0) != TRUE) {
				mp_crypto_mask_stop(&rng);
				return(FALSE);
			}
		}
		else
			break;
	}
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

/* out1 NULL recombines into out0. Otherwise both shares are written. */
static mp_ret_t _blake2b_final_masked(mp_crypto_blake2b_t *ctx, uint8_t *out0, uint8_t *out1) {
	mp_crypto_mask_rng_t rng;
	unsigned int i, n, off;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	for(i = ctx->used; i < MP_CRYPTO_BLAKE2B_BLOCK; i++)
		_blake2b_put_byte(ctx->sh_block, i, 0, 0);
	if(_blake2b_compress_masked(ctx, &rng, 1) != TRUE) {
		mp_crypto_mask_stop(&rng);
		return(FALSE);
	}
	n = ctx->outlen;
	off = 0;
	for(i = 0; i < 8 && off < n; i++) {
		uint8_t b0[8], b1[8];
		unsigned int take = n - off;
		unsigned int k;

		if(take > 8u)
			take = 8u;
		mp_crypto_mask_refresh64(&rng, ctx->sh_state[i]);
		if(out1) {
			_blake2b_store(b0, ctx->sh_state[i][0]);
			_blake2b_store(b1, ctx->sh_state[i][1]);
		}
		else {
			uint64_t w = mp_ct_barrier64(ctx->sh_state[i][0]) ^ mp_ct_barrier64(ctx->sh_state[i][1]);

			_blake2b_store(b0, w);
			mp_crypto_wipe(&w, sizeof(w));
		}
		for(k = 0; k < take; k++) {
			out0[off + k] = b0[k];
			if(out1)
				out1[off + k] = b1[k];
		}
		mp_crypto_wipe(b0, sizeof(b0));
		mp_crypto_wipe(b1, sizeof(b1));
		off += take;
	}
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->dead = 1;
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

#endif

mp_ret_t mp_crypto_blake2b_init(mp_crypto_blake2b_t *ctx, unsigned int outlen) {
	return(mp_crypto_blake2b_init_key(ctx, NULL, 0, outlen));
}

mp_ret_t mp_crypto_blake2b_init_key(mp_crypto_blake2b_t *ctx, const void *key, unsigned int keylen, unsigned int outlen) {
	if(!ctx)
		return(FALSE);
	if(outlen < MP_CRYPTO_BLAKE2B_OUT_MIN || outlen > MP_CRYPTO_BLAKE2B_OUT_MAX
		|| keylen > MP_CRYPTO_BLAKE2B_KEY
		|| (keylen > 0 && (!key || _blake2b_overlap(key, keylen, ctx, sizeof(*ctx))))) {
		_blake2b_kill(ctx);
		return(FALSE);
	}
#ifdef MP_CRYPTO_SCA
	if(keylen > 0) {
		if(_blake2b_init_masked(ctx, (const uint8_t *)key, NULL, keylen, outlen) != TRUE)
			return(FALSE);
		return(TRUE);
	}
#endif
	_blake2b_prime(ctx, key, keylen, outlen);
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_blake2b_init_key_shares(mp_crypto_blake2b_t *ctx, const uint8_t *key0, const uint8_t *key1, unsigned int keylen, unsigned int outlen) {
	if(!ctx)
		return(FALSE);
	if(outlen < MP_CRYPTO_BLAKE2B_OUT_MIN || outlen > MP_CRYPTO_BLAKE2B_OUT_MAX
		|| keylen > MP_CRYPTO_BLAKE2B_KEY
		|| (keylen > 0 && (!key0 || !key1
			|| _blake2b_overlap(key0, keylen, ctx, sizeof(*ctx))
			|| _blake2b_overlap(key1, keylen, ctx, sizeof(*ctx))))) {
		_blake2b_kill(ctx);
		return(FALSE);
	}
	if(keylen == 0)
		return(mp_crypto_blake2b_init(ctx, outlen));
	return(_blake2b_init_masked(ctx, key0, key1, keylen, outlen));
}

mp_ret_t mp_crypto_blake2b_init_secret(mp_crypto_blake2b_t *ctx, unsigned int outlen) {
	if(!ctx)
		return(FALSE);
	if(outlen < MP_CRYPTO_BLAKE2B_OUT_MIN || outlen > MP_CRYPTO_BLAKE2B_OUT_MAX) {
		_blake2b_kill(ctx);
		return(FALSE);
	}
	return(_blake2b_init_masked(ctx, NULL, NULL, 0, outlen));
}
#endif

mp_ret_t mp_crypto_blake2b_update(mp_crypto_blake2b_t *ctx, const void *data, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(size && (!data || _blake2b_overlap(data, size, ctx, sizeof(*ctx))))
		return(FALSE);
	if(!size)
		return(TRUE);
#ifdef MP_CRYPTO_SCA
	if(ctx->masked)
		return(_blake2b_absorb_masked(ctx, data, NULL, size, 0));
#endif
	return(_blake2b_absorb(ctx, data, size));
}

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_blake2b_update_shares(mp_crypto_blake2b_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if((in0 && _blake2b_overlap(in0, size, ctx, sizeof(*ctx)))
		|| (in1 && _blake2b_overlap(in1, size, ctx, sizeof(*ctx))))
		return(FALSE);
	if(!ctx->masked || (size > 0 && (!in0 || !in1))) {
		_blake2b_kill(ctx);
		return(FALSE);
	}
	if(!size)
		return(TRUE);
	return(_blake2b_absorb_masked(ctx, in0, in1, size, 0));
}

mp_ret_t mp_crypto_blake2b_update_secret(mp_crypto_blake2b_t *ctx, const void *data, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(data && _blake2b_overlap(data, size, ctx, sizeof(*ctx)))
		return(FALSE);
	if(!ctx->masked || (size > 0 && !data)) {
		_blake2b_kill(ctx);
		return(FALSE);
	}
	if(!size)
		return(TRUE);
	return(_blake2b_absorb_masked(ctx, data, NULL, size, 1));
}
#endif

mp_ret_t mp_crypto_blake2b_final(mp_crypto_blake2b_t *ctx, uint8_t *digest) {
	unsigned int i, n;
	uint8_t raw[64];

	if(!ctx || ctx->dead)
		return(FALSE);
	if(!digest || _blake2b_overlap(digest, ctx->outlen, ctx, sizeof(*ctx)))
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(ctx->masked)
		return(_blake2b_final_masked(ctx, digest, NULL));
#endif
	memset(ctx->block + ctx->used, 0, MP_CRYPTO_BLAKE2B_BLOCK - ctx->used);
	if(_blake2b_compress(ctx, ctx->block, 1) != TRUE)
		return(FALSE);
	for(i = 0; i < 8; i++)
		_blake2b_store(raw + i * 8, ctx->state[i]);
	n = ctx->outlen;
	memcpy(digest, raw, n);
	mp_crypto_wipe(raw, sizeof(raw));
	_blake2b_kill(ctx);
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_blake2b_final_shares(mp_crypto_blake2b_t *ctx, uint8_t *out0, uint8_t *out1) {
	unsigned int n;

	if(!ctx || ctx->dead)
		return(FALSE);
	n = ctx->outlen;
	/* This error must not wipe a caller output that aliases the context. */
	if((out0 && _blake2b_overlap(out0, n, ctx, sizeof(*ctx)))
		|| (out1 && _blake2b_overlap(out1, n, ctx, sizeof(*ctx))))
		return(FALSE);
	if(!ctx->masked || !out0 || !out1 || n < 1u || n > 64u || _blake2b_overlap(out0, n, out1, n)) {
		_blake2b_kill(ctx);
		return(FALSE);
	}
	return(_blake2b_final_masked(ctx, out0, out1));
}
#endif

mp_ret_t mp_crypto_blake2b(const void *data, unsigned int size, uint8_t *digest, unsigned int outlen) {
	mp_crypto_blake2b_t ctx;

	if(!digest)
		return(FALSE);
	if(mp_crypto_blake2b_init(&ctx, outlen) != TRUE)
		return(FALSE);
	if(mp_crypto_blake2b_update(&ctx, data, size) != TRUE) {
		_blake2b_kill(&ctx);
		return(FALSE);
	}
	return(mp_crypto_blake2b_final(&ctx, digest));
}

/**@}*/

#endif
#endif
