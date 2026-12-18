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

#ifdef SUPPORT_COMMON_CRYPTO_HASH_BLAKE3

#include "blake3.h"
#include <crypto/ct.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonBlake3 BLAKE3

@ingroup mpCommon

@brief BLAKE3 streaming tree, keyed hash, derive-key, and XOF

A chunk is 1024 bytes. A full chunk is pushed only when more input
follows, so an input that ends on a chunk boundary stays in the chunk
state and becomes the right edge of the root. The CV stack holds the
unmerged left siblings.

With MP_CRYPTO_SCA a key, init_secret(), or the material stage of
derive keeps every chaining value as Boolean shares. Additions in G go
through mp_crypto_mask_add. The root XOF is the only place a masked
digest is recombined, and only when the caller asked for the bytes.
final_shares() writes both shares. No entropy fails the call and does
not run the unmasked compression.

@{
*/

#define _B3_CHUNK_START 1u
#define _B3_CHUNK_END 2u
#define _B3_PARENT 4u
#define _B3_ROOT 8u
#define _B3_KEYED 16u
#define _B3_DERIVE_CTX 32u
#define _B3_DERIVE_MAT 64u

#ifdef MP_CRYPTO_SCA
	#define _B3_RNG mp_crypto_mask_rng_t *rng,
	#define _B3_PASS rng,
#else
	#define _B3_RNG
	#define _B3_PASS
#endif

#define _B3_ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static const uint32_t _blake3_iv[8] = {
	0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
};

/* Seven rounds. Each row is the message-word index after the spec permutation. */
static const uint8_t _blake3_sigma[7][16] = {
	{  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15 },
	{  2,  6,  3, 10,  7,  0,  4, 13,  1, 11, 12,  5,  9, 14, 15,  8 },
	{  3,  4, 10, 12, 13,  2,  7, 14,  6,  5,  9,  0, 11, 15,  8,  1 },
	{ 10,  7, 12,  9, 14,  3, 13, 15,  4,  0, 11,  2,  5,  8,  1,  6 },
	{ 12, 13,  9, 11, 15, 10, 14,  8,  7,  2,  5,  3,  0,  1,  6,  4 },
	{  9, 14, 11,  5,  8, 12, 15,  1, 13,  3,  0, 10,  2,  6,  4,  7 },
	{ 11, 15,  5,  0,  1,  9,  8,  6, 14, 10,  2, 12,  3,  4,  7, 13 },
};

typedef struct {
	uint32_t cv[8];
	uint32_t block[16];
#ifdef MP_CRYPTO_SCA
	uint32_t scv[8][2];
	uint32_t sblock[16][2];
#endif
	uint64_t counter;
	uint32_t block_len;
	uint32_t flags;
} _blake3_node_t;

static void _blake3_kill(mp_crypto_blake3_t *ctx) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->dead = 1;
}

/* Regions [a, a+na) and [b, b+nb). Different lengths: a short output next to the context is not an overlap. */
static int _blake3_overlap(const void *a, size_t na, const void *b, size_t nb) {
	uintptr_t x = (uintptr_t)a;
	uintptr_t y = (uintptr_t)b;

	if(!na || !nb)
		return(0);
	if(x < y)
		return(na > y - x);
	return(nb > x - y);
}

static unsigned int _blake3_chunk_len(const mp_crypto_blake3_t *ctx) {
	return((unsigned int)ctx->blocks_compressed * MP_CRYPTO_BLAKE3_BLOCK + ctx->block_len);
}

static uint32_t _blake3_start_flag(const mp_crypto_blake3_t *ctx) {
	if(ctx->blocks_compressed == 0)
		return(_B3_CHUNK_START);
	return(0);
}

/* FALSE when this update would pass 2^64-1 bytes. The context is then dead. */
static mp_ret_t _blake3_room(mp_crypto_blake3_t *ctx, unsigned int size) {
	uint64_t have;
	unsigned int clen;

	clen = _blake3_chunk_len(ctx);
	if(clen > MP_CRYPTO_BLAKE3_CHUNK || ctx->chunk_counter > (UINT64_MAX >> 10)) {
		_blake3_kill(ctx);
		return(FALSE);
	}
	have = (ctx->chunk_counter << 10) + clen;
	if(size > 0 && have > UINT64_MAX - (uint64_t)size) {
		_blake3_kill(ctx);
		return(FALSE);
	}
	return(TRUE);
}

static int _blake3_seek_ok(uint64_t seek, unsigned int out_len) {
	uint64_t counter = seek >> 6;
	unsigned int skip = (unsigned int)(seek & 63u);
	uint64_t rest, blocks;

	if(out_len == 0 || (64u - skip) >= out_len)
		return(1);
	rest = (uint64_t)out_len - (64u - skip);
	blocks = 1u + ((rest + 63u) >> 6);
	if(counter > UINT64_MAX - (blocks - 1u))
		return(0);
	return(1);
}

#define _B3_G(a, b, c, d, x, y) do { \
	v[a] = v[a] + v[b] + m[x]; \
	v[d] = _B3_ROR(v[d] ^ v[a], 16); \
	v[c] = v[c] + v[d]; \
	v[b] = _B3_ROR(v[b] ^ v[c], 12); \
	v[a] = v[a] + v[b] + m[y]; \
	v[d] = _B3_ROR(v[d] ^ v[a], 8); \
	v[c] = v[c] + v[d]; \
	v[b] = _B3_ROR(v[b] ^ v[c], 7); \
} while(0)

static void _blake3_compress(uint32_t out[16], const uint32_t cv[8], const uint32_t m_in[16], uint64_t counter, uint32_t block_len, uint32_t flags) {
	uint32_t m[16], v[16];
	int i, round;

	for(i = 0; i < 16; i++)
		m[i] = m_in[i];
	for(i = 0; i < 8; i++)
		v[i] = cv[i];
	v[8] = _blake3_iv[0];
	v[9] = _blake3_iv[1];
	v[10] = _blake3_iv[2];
	v[11] = _blake3_iv[3];
	v[12] = (uint32_t)counter;
	v[13] = (uint32_t)(counter >> 32);
	v[14] = block_len;
	v[15] = flags;
	for(round = 0; round < 7; round++) {
		const uint8_t *s = _blake3_sigma[round];

		_B3_G(0, 4,  8, 12, s[ 0], s[ 1]);
		_B3_G(1, 5,  9, 13, s[ 2], s[ 3]);
		_B3_G(2, 6, 10, 14, s[ 4], s[ 5]);
		_B3_G(3, 7, 11, 15, s[ 6], s[ 7]);
		_B3_G(0, 5, 10, 15, s[ 8], s[ 9]);
		_B3_G(1, 6, 11, 12, s[10], s[11]);
		_B3_G(2, 7,  8, 13, s[12], s[13]);
		_B3_G(3, 4,  9, 14, s[14], s[15]);
	}
	for(i = 0; i < 8; i++) {
		v[i] ^= v[i + 8];
		v[i + 8] ^= cv[i];
	}
	for(i = 0; i < 16; i++)
		out[i] = v[i];
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(v, sizeof(v));
}

#undef _B3_G

static void _blake3_words_from_bytes(uint32_t w[16], const uint8_t block[MP_CRYPTO_BLAKE3_BLOCK]) {
	int i;

	for(i = 0; i < 16; i++)
		w[i] = mp_ct_load32(block + i * 4);
}

static void _blake3_node_cv(const _blake3_node_t *node, uint32_t cv[8]) {
	uint32_t wide[16];
	int i;

	_blake3_compress(wide, node->cv, node->block, node->counter, node->block_len, node->flags);
	for(i = 0; i < 8; i++)
		cv[i] = wide[i];
	mp_crypto_wipe(wide, sizeof(wide));
}

static void _blake3_chunk_node(const mp_crypto_blake3_t *ctx, _blake3_node_t *node) {
	int i;

	mp_crypto_wipe(node, sizeof(*node));
	node->counter = ctx->chunk_counter;
	node->block_len = ctx->block_len;
	node->flags = ctx->flags | _blake3_start_flag(ctx) | _B3_CHUNK_END;
#ifdef MP_CRYPTO_SCA
	if(ctx->masked) {
		for(i = 0; i < 8; i++) {
			node->scv[i][0] = ctx->sh_cv[i][0];
			node->scv[i][1] = ctx->sh_cv[i][1];
		}
		for(i = 0; i < 16; i++) {
			node->sblock[i][0] = ctx->sh_block[i][0];
			node->sblock[i][1] = ctx->sh_block[i][1];
		}
		return;
	}
#endif
	for(i = 0; i < 8; i++)
		node->cv[i] = ctx->cv[i];
	_blake3_words_from_bytes(node->block, ctx->block);
}

static void _blake3_clear_block(mp_crypto_blake3_t *ctx) {
	mp_crypto_wipe(ctx->block, sizeof(ctx->block));
#ifdef MP_CRYPTO_SCA
	mp_crypto_wipe(ctx->sh_block, sizeof(ctx->sh_block));
#endif
	ctx->block_len = 0;
}

static void _blake3_chunk_reset(mp_crypto_blake3_t *ctx, uint64_t counter) {
	int i;

	ctx->chunk_counter = counter;
	ctx->blocks_compressed = 0;
	_blake3_clear_block(ctx);
#ifdef MP_CRYPTO_SCA
	if(ctx->masked) {
		/* Same shares as the key. The caller refreshes them with a live generator. */
		for(i = 0; i < 8; i++) {
			ctx->sh_cv[i][0] = ctx->sh_key[i][0];
			ctx->sh_cv[i][1] = ctx->sh_key[i][1];
		}
		return;
	}
#else
	(void)i;
#endif
	for(i = 0; i < 8; i++)
		ctx->cv[i] = ctx->key[i];
}

#ifdef MP_CRYPTO_SCA

static void _blake3_xor_rot(uint32_t x[2], const uint32_t y[2], unsigned int n) {
	uint32_t a = mp_ct_barrier(x[0] ^ y[0]);
	uint32_t b = mp_ct_barrier(x[1] ^ y[1]);

	x[0] = mp_ct_barrier((a >> n) | (a << (32u - n)));
	x[1] = mp_ct_barrier((b >> n) | (b << (32u - n)));
}

static void _blake3_g(mp_crypto_mask_rng_t *rng, uint32_t v[][2], uint32_t m[][2], int a, int b, int c, int d, int x, int y) {
	mp_crypto_mask_add(rng, v[a], v[a], v[b]);
	mp_crypto_mask_add(rng, v[a], v[a], m[x]);
	_blake3_xor_rot(v[d], v[a], 16);
	mp_crypto_mask_add(rng, v[c], v[c], v[d]);
	_blake3_xor_rot(v[b], v[c], 12);
	mp_crypto_mask_add(rng, v[a], v[a], v[b]);
	mp_crypto_mask_add(rng, v[a], v[a], m[y]);
	_blake3_xor_rot(v[d], v[a], 8);
	mp_crypto_mask_add(rng, v[c], v[c], v[d]);
	_blake3_xor_rot(v[b], v[c], 7);
	MP_CRYPTO_MASK_PROBE(v[b][0]);
}

static void _blake3_compress_m(mp_crypto_mask_rng_t *rng, uint32_t out[][2], const uint32_t cv[][2], const uint32_t m_in[][2], uint64_t counter, uint32_t block_len, uint32_t flags) {
	uint32_t m[16][2], v[16][2], cv0[8][2];
	uint32_t clo, chi;
	int i, round;

	clo = (uint32_t)counter;
	chi = (uint32_t)(counter >> 32);
	for(i = 0; i < 8; i++) {
		cv0[i][0] = cv[i][0];
		cv0[i][1] = cv[i][1];
		v[i][0] = cv[i][0];
		v[i][1] = cv[i][1];
		mp_crypto_mask_refresh(rng, v[i]);
	}
	for(i = 0; i < 16; i++) {
		m[i][0] = m_in[i][0];
		m[i][1] = m_in[i][1];
		mp_crypto_mask_refresh(rng, m[i]);
		MP_CRYPTO_MASK_PROBE(m[i][0]);
	}
	for(i = 0; i < 4; i++) {
		v[8 + i][0] = _blake3_iv[i];
		v[8 + i][1] = 0;
	}
	v[12][0] = clo;
	v[12][1] = 0;
	v[13][0] = chi;
	v[13][1] = 0;
	v[14][0] = block_len;
	v[14][1] = 0;
	v[15][0] = flags;
	v[15][1] = 0;
	for(round = 0; round < 7; round++) {
		const uint8_t *s = _blake3_sigma[round];

		_blake3_g(rng, v, m, 0, 4,  8, 12, s[ 0], s[ 1]);
		_blake3_g(rng, v, m, 1, 5,  9, 13, s[ 2], s[ 3]);
		_blake3_g(rng, v, m, 2, 6, 10, 14, s[ 4], s[ 5]);
		_blake3_g(rng, v, m, 3, 7, 11, 15, s[ 6], s[ 7]);
		_blake3_g(rng, v, m, 0, 5, 10, 15, s[ 8], s[ 9]);
		_blake3_g(rng, v, m, 1, 6, 11, 12, s[10], s[11]);
		_blake3_g(rng, v, m, 2, 7,  8, 13, s[12], s[13]);
		_blake3_g(rng, v, m, 3, 4,  9, 14, s[14], s[15]);
	}
	for(i = 0; i < 8; i++) {
		out[i][0] = mp_ct_barrier(v[i][0] ^ v[i + 8][0]);
		out[i + 8][0] = mp_ct_barrier(v[i + 8][0] ^ cv0[i][0]);
	}
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < 8; i++) {
		out[i][1] = mp_ct_barrier(v[i][1] ^ v[i + 8][1]);
		out[i + 8][1] = mp_ct_barrier(v[i + 8][1] ^ cv0[i][1]);
	}
	MP_CRYPTO_MASK_PROBE(out[0][0]);
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(cv0, sizeof(cv0));
	mp_crypto_wipe(&clo, sizeof(clo));
	mp_crypto_wipe(&chi, sizeof(chi));
}

static void _blake3_node_cv_m(mp_crypto_mask_rng_t *rng, const _blake3_node_t *node, uint32_t cv[][2]) {
	uint32_t wide[16][2];
	int i;

	_blake3_compress_m(rng, wide, node->scv, node->sblock, node->counter, node->block_len, node->flags);
	for(i = 0; i < 8; i++) {
		cv[i][0] = wide[i][0];
		cv[i][1] = wide[i][1];
		mp_crypto_mask_refresh(rng, cv[i]);
	}
	mp_crypto_wipe(wide, sizeof(wide));
}

/* one byte into a shared block. s1 is 0 for a public byte. */
static void _blake3_put_byte(uint32_t block[][2], unsigned int index, uint8_t s0, uint8_t s1) {
	unsigned int wi = index >> 2;
	unsigned int sh = (index & 3u) << 3;
	uint32_t mask = UINT32_C(0xff) << sh;

	block[wi][0] = (block[wi][0] & ~mask) | ((uint32_t)s0 << sh);
	block[wi][1] = (block[wi][1] & ~mask) | ((uint32_t)s1 << sh);
	mp_crypto_wipe(&s0, sizeof(s0));
	mp_crypto_wipe(&s1, sizeof(s1));
}

static void _blake3_absorb_byte(mp_crypto_mask_rng_t *rng, uint32_t block[][2], unsigned int index, uint8_t b0, const uint8_t *p1, int secret) {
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
	_blake3_put_byte(block, index, s0, s1);
	mp_crypto_wipe(&s0, sizeof(s0));
	mp_crypto_wipe(&s1, sizeof(s1));
}

static void _blake3_share_word(mp_crypto_mask_rng_t *rng, uint32_t out[2], const uint8_t *k0, const uint8_t *k1, unsigned int word) {
	unsigned int base = (unsigned int)word << 2;
	unsigned int b;

	out[0] = 0;
	out[1] = 0;
	for(b = 0; b < 4u; b++) {
		unsigned int sh = b << 3;
		uint8_t s0, s1;

		if(k1) {
			s0 = k0[base + b];
			s1 = k1[base + b];
		}
		else {
			s1 = (uint8_t)mp_crypto_mask_word(rng);
			s0 = (uint8_t)(k0[base + b] ^ s1);
		}
		out[0] |= (uint32_t)s0 << sh;
		out[1] |= (uint32_t)s1 << sh;
		mp_crypto_wipe(&s0, sizeof(s0));
		mp_crypto_wipe(&s1, sizeof(s1));
	}
	mp_crypto_mask_refresh(rng, out);
	MP_CRYPTO_MASK_PROBE(out[0]);
}

static void _blake3_compress_cv(mp_crypto_blake3_t *ctx, mp_crypto_mask_rng_t *rng) {
	uint32_t wide[16][2];
	uint32_t flags;
	int i;

	flags = ctx->flags | _blake3_start_flag(ctx);
	_blake3_compress_m(rng, wide, ctx->sh_cv, ctx->sh_block, ctx->chunk_counter, MP_CRYPTO_BLAKE3_BLOCK, flags);
	for(i = 0; i < 8; i++) {
		ctx->sh_cv[i][0] = wide[i][0];
		ctx->sh_cv[i][1] = wide[i][1];
		mp_crypto_mask_refresh(rng, ctx->sh_cv[i]);
	}
	mp_crypto_wipe(wide, sizeof(wide));
	_blake3_clear_block(ctx);
}

#endif

static void _blake3_compress_cv_pub(mp_crypto_blake3_t *ctx) {
	uint32_t wide[16], block[16];
	uint32_t flags;
	int i;

	flags = ctx->flags | _blake3_start_flag(ctx);
	_blake3_words_from_bytes(block, ctx->block);
	_blake3_compress(wide, ctx->cv, block, ctx->chunk_counter, MP_CRYPTO_BLAKE3_BLOCK, flags);
	for(i = 0; i < 8; i++)
		ctx->cv[i] = wide[i];
	mp_crypto_wipe(wide, sizeof(wide));
	mp_crypto_wipe(block, sizeof(block));
	_blake3_clear_block(ctx);
}

static void _blake3_parent(mp_crypto_blake3_t *ctx, _blake3_node_t *node, const uint32_t left[8], const uint32_t right[8]
#ifdef MP_CRYPTO_SCA
	, const uint32_t sleft[][2], const uint32_t sright[][2]
#endif
) {
	int i;

	mp_crypto_wipe(node, sizeof(*node));
	node->counter = 0;
	node->block_len = MP_CRYPTO_BLAKE3_BLOCK;
	node->flags = _B3_PARENT | ctx->flags;
#ifdef MP_CRYPTO_SCA
	if(ctx->masked) {
		for(i = 0; i < 8; i++) {
			node->scv[i][0] = ctx->sh_key[i][0];
			node->scv[i][1] = ctx->sh_key[i][1];
			node->sblock[i][0] = sleft[i][0];
			node->sblock[i][1] = sleft[i][1];
			node->sblock[8 + i][0] = sright[i][0];
			node->sblock[8 + i][1] = sright[i][1];
		}
		return;
	}
#endif
	for(i = 0; i < 8; i++) {
		node->cv[i] = ctx->key[i];
		node->block[i] = left[i];
		node->block[8 + i] = right[i];
	}
}

static mp_ret_t _blake3_push(mp_crypto_blake3_t *ctx, _B3_RNG const uint32_t cv[8]
#ifdef MP_CRYPTO_SCA
	, const uint32_t scv[][2]
#endif
) {
	unsigned int n;
	int i;

	if(ctx->stack_len >= MP_CRYPTO_BLAKE3_MAX_DEPTH) {
		_blake3_kill(ctx);
		return(FALSE);
	}
	n = ctx->stack_len;
#ifdef MP_CRYPTO_SCA
	if(ctx->masked) {
		for(i = 0; i < 8; i++) {
			ctx->sh_stack[n][i][0] = scv[i][0];
			ctx->sh_stack[n][i][1] = scv[i][1];
			mp_crypto_mask_refresh(rng, ctx->sh_stack[n][i]);
		}
		ctx->stack_len = (uint8_t)(n + 1u);
		return(TRUE);
	}
#else
	(void)0;
#endif
	for(i = 0; i < 8; i++)
		ctx->stack[n][i] = cv[i];
	ctx->stack_len = (uint8_t)(n + 1u);
	return(TRUE);
}

static mp_ret_t _blake3_add(mp_crypto_blake3_t *ctx, _B3_RNG uint32_t cv[8]
#ifdef MP_CRYPTO_SCA
	, uint32_t scv[][2]
#endif
	, uint64_t total) {
	while((total & 1ull) == 0ull) {
		_blake3_node_t node;
		uint32_t left[8], merged[8];
#ifdef MP_CRYPTO_SCA
		uint32_t sleft[8][2], smerged[8][2];
#endif
		int i;

		if(ctx->stack_len == 0 || total == 0) {
			_blake3_kill(ctx);
			return(FALSE);
		}
		mp_crypto_wipe(left, sizeof(left));
		mp_crypto_wipe(merged, sizeof(merged));
		ctx->stack_len--;
#ifdef MP_CRYPTO_SCA
		if(ctx->masked) {
			for(i = 0; i < 8; i++) {
				sleft[i][0] = ctx->sh_stack[ctx->stack_len][i][0];
				sleft[i][1] = ctx->sh_stack[ctx->stack_len][i][1];
			}
			mp_crypto_wipe(ctx->sh_stack[ctx->stack_len], sizeof(ctx->sh_stack[ctx->stack_len]));
			_blake3_parent(ctx, &node, left, cv, sleft, scv);
			_blake3_node_cv_m(rng, &node, smerged);
			for(i = 0; i < 8; i++) {
				scv[i][0] = smerged[i][0];
				scv[i][1] = smerged[i][1];
			}
			mp_crypto_wipe(sleft, sizeof(sleft));
			mp_crypto_wipe(smerged, sizeof(smerged));
		}
		else
#endif
		{
			for(i = 0; i < 8; i++)
				left[i] = ctx->stack[ctx->stack_len][i];
			mp_crypto_wipe(ctx->stack[ctx->stack_len], sizeof(ctx->stack[ctx->stack_len]));
#ifdef MP_CRYPTO_SCA
			_blake3_parent(ctx, &node, left, cv, NULL, NULL);
#else
			_blake3_parent(ctx, &node, left, cv);
#endif
			_blake3_node_cv(&node, merged);
			for(i = 0; i < 8; i++)
				cv[i] = merged[i];
		}
		mp_crypto_wipe(&node, sizeof(node));
		mp_crypto_wipe(left, sizeof(left));
		mp_crypto_wipe(merged, sizeof(merged));
		total >>= 1;
	}
#ifdef MP_CRYPTO_SCA
	return(_blake3_push(ctx, _B3_PASS cv, scv));
#else
	return(_blake3_push(ctx, cv));
#endif
}

#ifdef MP_CRYPTO_SCA
static void _blake3_refresh_cv_from_key(mp_crypto_mask_rng_t *rng, mp_crypto_blake3_t *ctx);
#endif

#ifdef MP_CRYPTO_SCA
static mp_ret_t _blake3_roll(mp_crypto_blake3_t *ctx, mp_crypto_mask_rng_t *rng) {
#else
static mp_ret_t _blake3_roll(mp_crypto_blake3_t *ctx) {
#endif
	_blake3_node_t node;
	uint32_t cv[8];
#ifdef MP_CRYPTO_SCA
	uint32_t scv[8][2];
#endif
	uint64_t total;
	mp_ret_t ok;

	if(ctx->chunk_counter == UINT64_MAX) {
		_blake3_kill(ctx);
		return(FALSE);
	}
	total = ctx->chunk_counter + 1u;
	mp_crypto_wipe(cv, sizeof(cv));
#ifdef MP_CRYPTO_SCA
	mp_crypto_wipe(scv, sizeof(scv));
#endif
	_blake3_chunk_node(ctx, &node);
#ifdef MP_CRYPTO_SCA
	if(ctx->masked)
		_blake3_node_cv_m(rng, &node, scv);
	else
#endif
		_blake3_node_cv(&node, cv);
	mp_crypto_wipe(&node, sizeof(node));
#ifdef MP_CRYPTO_SCA
	ok = _blake3_add(ctx, _B3_PASS cv, scv, total);
	mp_crypto_wipe(scv, sizeof(scv));
#else
	ok = _blake3_add(ctx, cv, total);
#endif
	mp_crypto_wipe(cv, sizeof(cv));
	if(ok != TRUE)
		return(FALSE);
	_blake3_chunk_reset(ctx, total);
#ifdef MP_CRYPTO_SCA
	if(ctx->masked)
		_blake3_refresh_cv_from_key(rng, ctx);
#endif
	return(TRUE);
}

static uint8_t _blake3_pick_byte(uint32_t word, unsigned int index) {
	return((uint8_t)(word >> ((index & 3u) << 3)));
}

static void _blake3_emit(mp_crypto_blake3_t *ctx, _B3_RNG const _blake3_node_t *node, uint64_t seek, uint8_t *out0, uint8_t *out1, unsigned int out_len) {
	uint64_t counter = seek >> 6;
	unsigned int skip = (unsigned int)(seek & 63u);

#ifndef MP_CRYPTO_SCA
	(void)ctx;
	(void)out1;
#endif
	while(out_len) {
		unsigned int b;
		unsigned int ntake;

#ifdef MP_CRYPTO_SCA
		if(ctx->masked) {
			uint32_t wide[16][2];

			_blake3_compress_m(rng, wide, node->scv, node->sblock, counter, node->block_len, node->flags | _B3_ROOT);
			ntake = 0;
			if(out1) {
				for(b = skip; b < 64u && ntake < out_len; b++) {
					out0[ntake] = _blake3_pick_byte(wide[b >> 2][0], b);
					ntake++;
				}
				mp_crypto_mask_scrub(rng);
				ntake = 0;
				for(b = skip; b < 64u && ntake < out_len; b++) {
					out1[ntake] = _blake3_pick_byte(wide[b >> 2][1], b);
					ntake++;
				}
			}
			else {
				for(b = skip; b < 64u && ntake < out_len; b++) {
					uint32_t s0 = mp_ct_barrier(_blake3_pick_byte(wide[b >> 2][0], b));
					uint32_t s1 = mp_ct_barrier(_blake3_pick_byte(wide[b >> 2][1], b));

					out0[ntake] = (uint8_t)(s0 ^ s1);
					ntake++;
					mp_crypto_wipe(&s0, sizeof(s0));
					mp_crypto_wipe(&s1, sizeof(s1));
				}
			}
			mp_crypto_wipe(wide, sizeof(wide));
		}
		else
#endif
		{
			uint32_t wide[16];

			_blake3_compress(wide, node->cv, node->block, counter, node->block_len, node->flags | _B3_ROOT);
			ntake = 0;
			for(b = skip; b < 64u && ntake < out_len; b++) {
				out0[ntake] = _blake3_pick_byte(wide[b >> 2], b);
				ntake++;
			}
			mp_crypto_wipe(wide, sizeof(wide));
		}
		out0 += ntake;
		if(out1)
			out1 += ntake;
		out_len -= ntake;
		skip = 0;
		counter++;
	}
}

static void _blake3_finish(mp_crypto_blake3_t *ctx, _B3_RNG uint64_t seek, uint8_t *out0, uint8_t *out1, unsigned int out_len) {
	_blake3_node_t node;
	unsigned int remaining;

	_blake3_chunk_node(ctx, &node);
	remaining = ctx->stack_len;
	while(remaining > 0) {
		uint32_t right[8], left[8];
#ifdef MP_CRYPTO_SCA
		uint32_t sright[8][2], sleft[8][2];
#endif
		int i;

		remaining--;
		mp_crypto_wipe(left, sizeof(left));
		mp_crypto_wipe(right, sizeof(right));
#ifdef MP_CRYPTO_SCA
		if(ctx->masked) {
			_blake3_node_cv_m(rng, &node, sright);
			for(i = 0; i < 8; i++) {
				sleft[i][0] = ctx->sh_stack[remaining][i][0];
				sleft[i][1] = ctx->sh_stack[remaining][i][1];
			}
			_blake3_parent(ctx, &node, left, right, sleft, sright);
			mp_crypto_wipe(sleft, sizeof(sleft));
			mp_crypto_wipe(sright, sizeof(sright));
		}
		else
#endif
		{
			_blake3_node_cv(&node, right);
			for(i = 0; i < 8; i++)
				left[i] = ctx->stack[remaining][i];
#ifdef MP_CRYPTO_SCA
			_blake3_parent(ctx, &node, left, right, NULL, NULL);
#else
			_blake3_parent(ctx, &node, left, right);
#endif
		}
		mp_crypto_wipe(left, sizeof(left));
		mp_crypto_wipe(right, sizeof(right));
	}
	_blake3_emit(ctx, _B3_PASS &node, seek, out0, out1, out_len);
	mp_crypto_wipe(&node, sizeof(node));
}

#ifdef MP_CRYPTO_SCA
static void _blake3_refresh_cv_from_key(mp_crypto_mask_rng_t *rng, mp_crypto_blake3_t *ctx) {
	int i;

	for(i = 0; i < 8; i++) {
		ctx->sh_cv[i][0] = ctx->sh_key[i][0];
		ctx->sh_cv[i][1] = ctx->sh_key[i][1];
		mp_crypto_mask_refresh(rng, ctx->sh_cv[i]);
	}
}
#endif

/* The chunk reset copies the key onto the CV. Refresh needs a live generator,
 * so the reset used during update does it, and init does it before stop. */
static mp_ret_t _blake3_feed(mp_crypto_blake3_t *ctx, const uint8_t *p0,
#ifdef MP_CRYPTO_SCA
	const uint8_t *p1, int secret,
#endif
	unsigned int size) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	int armed = 0;
#endif

	if(_blake3_room(ctx, size) != TRUE)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(ctx->masked) {
		if(mp_crypto_mask_start(&rng) != TRUE)
			return(FALSE);
		armed = 1;
	}
#endif
	while(size > 0) {
		unsigned int want, take, i;

		if(_blake3_chunk_len(ctx) == MP_CRYPTO_BLAKE3_CHUNK) {
#ifdef MP_CRYPTO_SCA
			if(_blake3_roll(ctx, armed ? &rng : NULL) != TRUE) {
				if(armed)
					mp_crypto_mask_stop(&rng);
				return(FALSE);
			}
#else
			if(_blake3_roll(ctx) != TRUE)
				return(FALSE);
#endif
		}
		want = MP_CRYPTO_BLAKE3_CHUNK - _blake3_chunk_len(ctx);
		take = size > want ? want : size;
		i = 0;
		while(i < take) {
			unsigned int room, n, k;

			if(ctx->block_len == MP_CRYPTO_BLAKE3_BLOCK) {
#ifdef MP_CRYPTO_SCA
				if(ctx->masked)
					_blake3_compress_cv(ctx, &rng);
				else
#endif
					_blake3_compress_cv_pub(ctx);
				ctx->blocks_compressed++;
			}
			room = MP_CRYPTO_BLAKE3_BLOCK - ctx->block_len;
			n = take - i;
			if(n > room)
				n = room;
#ifdef MP_CRYPTO_SCA
			if(ctx->masked) {
				for(k = 0; k < n; k++)
					_blake3_absorb_byte(&rng, ctx->sh_block, ctx->block_len + k, p0[i + k], p1 ? p1 + i + k : NULL, secret);
			}
			else
#endif
			{
				memcpy(ctx->block + ctx->block_len, p0 + i, n);
				(void)k;
			}
			ctx->block_len = (uint8_t)(ctx->block_len + n);
			i += n;
		}
		p0 += take;
#ifdef MP_CRYPTO_SCA
		if(p1)
			p1 += take;
#endif
		size -= take;
	}
#ifdef MP_CRYPTO_SCA
	if(armed)
		mp_crypto_mask_stop(&rng);
#endif
	return(TRUE);
}

static void _blake3_init_words(mp_crypto_blake3_t *ctx, const uint32_t key[8], uint32_t flags) {
	mp_crypto_wipe(ctx, sizeof(*ctx));
	memcpy(ctx->key, key, sizeof(ctx->key));
	memcpy(ctx->cv, key, sizeof(ctx->cv));
	ctx->flags = flags;
	ctx->dead = 0;
}

#ifdef MP_CRYPTO_SCA
static mp_ret_t _blake3_init_masked(mp_crypto_blake3_t *ctx, const uint8_t *k0, const uint8_t *k1, uint32_t flags) {
	mp_crypto_mask_rng_t rng;
	int i;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(mp_crypto_mask_start(&rng) != TRUE) {
		ctx->dead = 1;
		return(FALSE);
	}
	for(i = 0; i < 8; i++)
		_blake3_share_word(&rng, ctx->sh_key[i], k0, k1, (unsigned int)i);
	_blake3_refresh_cv_from_key(&rng, ctx);
	ctx->flags = flags;
	ctx->masked = 1;
	ctx->dead = 0;
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}

static mp_ret_t _blake3_init_iv_masked(mp_crypto_blake3_t *ctx) {
	mp_crypto_mask_rng_t rng;
	int i;

	mp_crypto_wipe(ctx, sizeof(*ctx));
	if(mp_crypto_mask_start(&rng) != TRUE) {
		ctx->dead = 1;
		return(FALSE);
	}
	for(i = 0; i < 8; i++) {
		uint32_t w = _blake3_iv[i];

		ctx->sh_key[i][0] = mp_crypto_mask_word(&rng);
		ctx->sh_key[i][1] = mp_ct_barrier(w ^ ctx->sh_key[i][0]);
		MP_CRYPTO_MASK_PROBE(ctx->sh_key[i][0]);
		mp_crypto_wipe(&w, sizeof(w));
	}
	_blake3_refresh_cv_from_key(&rng, ctx);
	ctx->flags = 0;
	ctx->masked = 1;
	ctx->dead = 0;
	mp_crypto_mask_stop(&rng);
	return(TRUE);
}
#endif

/**
 * @brief Start an unkeyed public digest
 * @param[in] ctx Context, owned by the caller
 * @return FALSE when ctx is NULL
 */
mp_ret_t mp_crypto_blake3_init(mp_crypto_blake3_t *ctx) {
	if(!ctx)
		return(FALSE);
	_blake3_init_words(ctx, _blake3_iv, 0);
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA
/**
 * @brief Start from two shares of a 32-byte key
 * @param[in] ctx Context
 * @param[in] key0 First share, only read
 * @param[in] key1 Second share, only read
 * @param[in] keylen 0 or MP_CRYPTO_BLAKE3_KEY
 * @return FALSE when the key is rejected or the generator has no entropy
 */
mp_ret_t mp_crypto_blake3_init_key_shares(mp_crypto_blake3_t *ctx, const uint8_t *key0, const uint8_t *key1, unsigned int keylen) {
	if(!ctx || (keylen != 0 && keylen != MP_CRYPTO_BLAKE3_KEY) ||
		(keylen > 0 && (!key0 || !key1 || _blake3_overlap(key0, keylen, ctx, sizeof(*ctx)) ||
			_blake3_overlap(key1, keylen, ctx, sizeof(*ctx))))) {
		if(ctx)
			_blake3_kill(ctx);
		return(FALSE);
	}
	if(keylen == 0)
		return(mp_crypto_blake3_init(ctx));
	return(_blake3_init_masked(ctx, key0, key1, _B3_KEYED));
}

/**
 * @brief Unkeyed digest with a shared chaining value
 * @param[in] ctx Context
 * @return FALSE when the generator has no entropy
 */
mp_ret_t mp_crypto_blake3_init_secret(mp_crypto_blake3_t *ctx) {
	if(!ctx)
		return(FALSE);
	return(_blake3_init_iv_masked(ctx));
}
#endif

/**
 * @brief Start a keyed digest, or unkeyed when keylen is 0
 * @param[in] ctx Context
 * @param[in] key Key bytes, ignored when keylen is 0
 * @param[in] keylen 0 or MP_CRYPTO_BLAKE3_KEY
 * @return FALSE when the key is rejected or cannot be shared
 */
mp_ret_t mp_crypto_blake3_init_key(mp_crypto_blake3_t *ctx, const void *key, unsigned int keylen) {
	if(!ctx || (keylen != 0 && keylen != MP_CRYPTO_BLAKE3_KEY) ||
		(keylen > 0 && (!key || _blake3_overlap(key, keylen, ctx, sizeof(*ctx))))) {
		if(ctx)
			_blake3_kill(ctx);
		return(FALSE);
	}
	if(keylen == 0)
		return(mp_crypto_blake3_init(ctx));
#ifdef MP_CRYPTO_SCA
	return(_blake3_init_masked(ctx, key, NULL, _B3_KEYED));
#else
	{
	uint32_t words[8];
	int i;

	for(i = 0; i < 8; i++)
		words[i] = mp_ct_load32((const uint8_t *)key + i * 4);
	_blake3_init_words(ctx, words, _B3_KEYED);
	mp_crypto_wipe(words, sizeof(words));
	return(TRUE);
	}
#endif
}

/**
 * @brief Start derive-key mode from a public context string
 * @param[in] ctx Context
 * @param[in] context Domain string
 * @param[in] context_len Length of context
 * @return FALSE when the context is missing or the material hasher cannot be masked
 */
mp_ret_t mp_crypto_blake3_init_derive(mp_crypto_blake3_t *ctx, const void *context, unsigned int context_len) {
	uint8_t key[MP_CRYPTO_BLAKE3_KEY];
	mp_ret_t ok;

	if(!ctx || (context_len && (!context || _blake3_overlap(context, context_len, ctx, sizeof(*ctx))))) {
		if(ctx)
			_blake3_kill(ctx);
		return(FALSE);
	}
	/* The context string is public. Reuse the caller's context for both
	 * stages so derive does not reserve a second full tree on the stack. */
	_blake3_init_words(ctx, _blake3_iv, _B3_DERIVE_CTX);
	ok = mp_crypto_blake3_update(ctx, context, context_len);
	if(ok == TRUE)
		ok = mp_crypto_blake3_final(ctx, key, MP_CRYPTO_BLAKE3_KEY);
	if(ok != TRUE) {
		mp_crypto_wipe(key, sizeof(key));
		_blake3_kill(ctx);
		return(FALSE);
	}
#ifdef MP_CRYPTO_SCA
	ok = _blake3_init_masked(ctx, key, NULL, _B3_DERIVE_MAT);
#else
	{
		uint32_t words[8];
		int i;

		for(i = 0; i < 8; i++)
			words[i] = mp_ct_load32(key + i * 4);
		_blake3_init_words(ctx, words, _B3_DERIVE_MAT);
		mp_crypto_wipe(words, sizeof(words));
		ok = TRUE;
	}
#endif
	mp_crypto_wipe(key, sizeof(key));
	return(ok);
}

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_blake3_update_shares(mp_crypto_blake3_t *ctx, const uint8_t *in0, const uint8_t *in1, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(!ctx->masked || (size > 0 && (!in0 || !in1 || _blake3_overlap(in0, size, ctx, sizeof(*ctx)) ||
		_blake3_overlap(in1, size, ctx, sizeof(*ctx))))) {
		_blake3_kill(ctx);
		return(FALSE);
	}
	if(!size)
		return(TRUE);
	return(_blake3_feed(ctx, in0, in1, 0, size));
}

mp_ret_t mp_crypto_blake3_update_secret(mp_crypto_blake3_t *ctx, const void *data, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(!ctx->masked || (size > 0 && (!data || _blake3_overlap(data, size, ctx, sizeof(*ctx))))) {
		_blake3_kill(ctx);
		return(FALSE);
	}
	if(!size)
		return(TRUE);
	return(_blake3_feed(ctx, data, NULL, 1, size));
}
#endif

/**
 * @brief Absorb public bytes
 * @param[in] ctx Context
 * @param[in] data Bytes
 * @param[in] size Number of bytes
 * @return FALSE when the context is dead, the buffer is missing, entropy is missing, or the length wraps
 */
mp_ret_t mp_crypto_blake3_update(mp_crypto_blake3_t *ctx, const void *data, unsigned int size) {
	if(!ctx || ctx->dead)
		return(FALSE);
	if(size > 0 && (!data || _blake3_overlap(data, size, ctx, sizeof(*ctx))))
		return(FALSE);
	if(!size)
		return(TRUE);
#ifdef MP_CRYPTO_SCA
	return(_blake3_feed(ctx, data, NULL, 0, size));
#else
	return(_blake3_feed(ctx, data, size));
#endif
}

static mp_ret_t _blake3_final_at(mp_crypto_blake3_t *ctx, uint64_t seek, uint8_t *out0, uint8_t *out1, unsigned int out_len, int shares) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
#endif

	if(!ctx || ctx->dead)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(shares) {
		if(!ctx->masked || (out_len && (!out0 || !out1 ||
			_blake3_overlap(out0, out_len, out1, out_len) ||
			_blake3_overlap(out0, out_len, ctx, sizeof(*ctx)) ||
			_blake3_overlap(out1, out_len, ctx, sizeof(*ctx))))) {
			_blake3_kill(ctx);
			return(FALSE);
		}
	}
	else if(out1)
		return(FALSE);
#else
	(void)out1;
	(void)shares;
#endif
	if(out_len && (!out0 || _blake3_overlap(out0, out_len, ctx, sizeof(*ctx))))
		return(FALSE);
	if(!_blake3_seek_ok(seek, out_len))
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	if(ctx->masked) {
		if(mp_crypto_mask_start(&rng) != TRUE)
			return(FALSE);
		_blake3_finish(ctx, &rng, seek, out0, shares ? out1 : NULL, out_len);
		mp_crypto_mask_stop(&rng);
	}
	else
		_blake3_finish(ctx, NULL, seek, out0, NULL, out_len);
#else
	_blake3_finish(ctx, seek, out0, NULL, out_len);
#endif
	mp_crypto_wipe(ctx, sizeof(*ctx));
	ctx->dead = 1;
	return(TRUE);
}

#ifdef MP_CRYPTO_SCA
mp_ret_t mp_crypto_blake3_final_at_shares(mp_crypto_blake3_t *ctx, uint64_t seek, uint8_t *out0, uint8_t *out1, unsigned int out_len) {
	return(_blake3_final_at(ctx, seek, out0, out1, out_len, 1));
}

mp_ret_t mp_crypto_blake3_final_shares(mp_crypto_blake3_t *ctx, uint8_t *out0, uint8_t *out1, unsigned int out_len) {
	return(mp_crypto_blake3_final_at_shares(ctx, 0, out0, out1, out_len));
}
#endif

/**
 * @brief XOF at a seek, then wipe the context
 * @param[in] ctx Context
 * @param[in] seek Output offset
 * @param[out] out Buffer of out_len bytes
 * @param[in] out_len Number of bytes
 * @return FALSE when the context is dead, the buffer is missing, it overlaps the context, or entropy is missing
 */
mp_ret_t mp_crypto_blake3_final_at(mp_crypto_blake3_t *ctx, uint64_t seek, uint8_t *out, unsigned int out_len) {
	return(_blake3_final_at(ctx, seek, out, NULL, out_len, 0));
}

/**
 * @brief XOF at offset 0, then wipe the context
 * @param[in] ctx Context
 * @param[out] out Buffer of out_len bytes
 * @param[in] out_len Number of bytes
 * @return FALSE when the context is dead, the buffer is missing, or entropy is missing
 */
mp_ret_t mp_crypto_blake3_final(mp_crypto_blake3_t *ctx, uint8_t *out, unsigned int out_len) {
	return(mp_crypto_blake3_final_at(ctx, 0, out, out_len));
}

mp_ret_t mp_crypto_blake3(const void *data, unsigned int size, uint8_t *out, unsigned int out_len) {
	mp_crypto_blake3_t ctx;
	mp_ret_t ok;

	if((out_len && !out) || (size && !data))
		return(FALSE);
	if(mp_crypto_blake3_init(&ctx) != TRUE)
		return(FALSE);
	ok = mp_crypto_blake3_update(&ctx, data, size);
	if(ok == TRUE)
		ok = mp_crypto_blake3_final(&ctx, out, out_len);
	if(ok != TRUE)
		mp_crypto_wipe(&ctx, sizeof(ctx));
	return(ok);
}

mp_ret_t mp_crypto_blake3_keyed(const void *key, const void *data, unsigned int size, uint8_t *out, unsigned int out_len) {
	mp_crypto_blake3_t ctx;
	mp_ret_t ok;

	if((out_len && !out) || (size && !data) || !key)
		return(FALSE);
	if(mp_crypto_blake3_init_key(&ctx, key, MP_CRYPTO_BLAKE3_KEY) != TRUE)
		return(FALSE);
	ok = mp_crypto_blake3_update(&ctx, data, size);
	if(ok == TRUE)
		ok = mp_crypto_blake3_final(&ctx, out, out_len);
	if(ok != TRUE)
		mp_crypto_wipe(&ctx, sizeof(ctx));
	return(ok);
}

mp_ret_t mp_crypto_blake3_derive(const void *context, unsigned int context_len, const void *material, unsigned int material_len, uint8_t *out, unsigned int out_len) {
	mp_crypto_blake3_t ctx;
	mp_ret_t ok;

	if((out_len && !out) || (material_len && !material))
		return(FALSE);
	if(mp_crypto_blake3_init_derive(&ctx, context, context_len) != TRUE)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	ok = mp_crypto_blake3_update_secret(&ctx, material, material_len);
#else
	ok = mp_crypto_blake3_update(&ctx, material, material_len);
#endif
	if(ok == TRUE)
		ok = mp_crypto_blake3_final(&ctx, out, out_len);
	if(ok != TRUE)
		mp_crypto_wipe(&ctx, sizeof(ctx));
	return(ok);
}

/**@}*/

#endif
