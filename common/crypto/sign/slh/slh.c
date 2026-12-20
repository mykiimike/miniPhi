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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_SLH

#include <crypto/ct.h>
#ifndef MP_CRYPTO_SLH_DETERMINISTIC
#include <crypto/rng.h>
#endif
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
#include <crypto/lock.h>
#else
typedef unsigned char mp_crypto_lock_t;
#endif

/**
@defgroup mpCommonSlh SLH-DSA

@ingroup mpCommon

@brief Stateless hash-based post-quantum signatures, FIPS 205, SLH-DSA-SHA2-128s

Category 1 (n=16): n=16, h=63, d=7, h'=9, a=12, k=14, lg_w=4, m=30. The
hash family is SHA-2 and, at n=16, every tweakable hash call is SHA-256
(F, H, T_l, PRF), H_msg is MGF1-SHA-256 and PRF_msg is HMAC-SHA-256, so
this needs SHA-256 and HMAC but not SHAKE or SHA-512. The private key is
64 bytes (SK.seed, SK.prf, PK.seed, PK.root), the public key is 32 bytes
(PK.seed, PK.root) and the signature is 7856 bytes.

Constant time with respect to the secret: SK.seed and SK.prf only ever
enter a SHA-256 or HMAC input. No branch, table index or memory address is
ever derived from a secret. The message and signature are public, so
data-dependent timing on them is acceptable. The page only verifies a
stored signature; signing is slow on this class of CPU.
MP_CRYPTO_SLH_SLOTS workspaces run at once. A caller waits when every
one is held. Verify does not take one.

With MP_CRYPTO_SCA, the workspace keeps SK.seed and SK.prf as Boolean
shares and runs PRF and PRF_msg on the masked SHA-256. MP_CRYPTO_SCA_HASHSIG
keeps the secret chain values on that hash until a byte is published.
Otherwise the WOTS and FORS chains and the hypertree stay on plain SHA-256.

@{
*/

#include "slh.h"
#include <string.h>

/* ---- ADRS (32 bytes, 8 big-endian words) -------------------------------- *
 * word0: layer address, word1: (unused), word2-3: tree address,
 * word4: type, word5: keypair address, word6: chain/treeheight,
 * word7: hash address / tree index. */

typedef struct {
	uint8_t b[32];
} mp_crypto_slh_adrs_t;

static void adrs_set_u32(uint8_t *w, uint32_t v) {
	w[0] = (uint8_t)(v >> 24);
	w[1] = (uint8_t)(v >> 16);
	w[2] = (uint8_t)(v >> 8);
	w[3] = (uint8_t)(v);
}

static uint32_t adrs_get_u32(const uint8_t *w) {
	return ((uint32_t)w[0] << 24) | ((uint32_t)w[1] << 16) |
	       ((uint32_t)w[2] << 8) | (uint32_t)w[3];
}

static void adrs_zero(mp_crypto_slh_adrs_t *a) { memset(a->b, 0, 32); }
static void adrs_set_layer(mp_crypto_slh_adrs_t *a, uint32_t l) { adrs_set_u32(a->b + 0, l); }
static void adrs_set_tree(mp_crypto_slh_adrs_t *a, uint64_t t) {
	/* tree address is 64-bit, words 2..3 */
	adrs_set_u32(a->b + 8, (uint32_t)(t >> 32));
	adrs_set_u32(a->b + 12, (uint32_t)t);
}
static void adrs_set_type(mp_crypto_slh_adrs_t *a, uint32_t t) { adrs_set_u32(a->b + 16, t); }
/* set type and clear the final 12 bytes (keypair/chain/hash) */
static void adrs_set_type_clear(mp_crypto_slh_adrs_t *a, uint32_t t) {
	adrs_set_u32(a->b + 16, t);
	memset(a->b + 20, 0, 12);
}
static void adrs_set_keypair(mp_crypto_slh_adrs_t *a, uint32_t k) { adrs_set_u32(a->b + 20, k); }
static void adrs_set_chain(mp_crypto_slh_adrs_t *a, uint32_t c) { adrs_set_u32(a->b + 24, c); }
static void adrs_set_treeheight(mp_crypto_slh_adrs_t *a, uint32_t h) { adrs_set_u32(a->b + 24, h); }
static void adrs_set_hash(mp_crypto_slh_adrs_t *a, uint32_t h) { adrs_set_u32(a->b + 28, h); }
static void adrs_set_treeindex(mp_crypto_slh_adrs_t *a, uint32_t i) { adrs_set_u32(a->b + 28, i); }
static uint32_t adrs_get_keypair(const mp_crypto_slh_adrs_t *a) { return adrs_get_u32(a->b + 20); }

/* ---- base_2b: read `total` values of `bits` bits each from `in` --------- */
static void slh_base_2b(const uint8_t *in, unsigned bits, uint32_t *out, unsigned total) {
	unsigned inbit = 0;
	unsigned i;
	for (i = 0; i < total; i++) {
		uint32_t v = 0;
		unsigned j;
		for (j = 0; j < bits; j++) {
			unsigned byte = inbit >> 3;
			unsigned bit = 7 - (inbit & 7);
			v = (v << 1) | ((in[byte] >> bit) & 1);
			inbit++;
		}
		out[i] = v;
	}
}

/* ---- thash (category 1, n=16): Trunc16(SHA-256(PK.seed || 0^48 || ADRS_c(22) || msg))
 * ADRS_c = ADRS[3] || ADRS[8:16] || ADRS[19] || ADRS[20:32]  (22 bytes)      */
static void slh_thash(uint8_t out[MP_CRYPTO_SLH_N], const uint8_t *msg, unsigned msglen,
		const uint8_t pkseed[MP_CRYPTO_SLH_N], const mp_crypto_slh_adrs_t *adrs) {
	static const uint8_t zero48[48] = {0};
	uint8_t adrs_c[22];
	mp_crypto_sha256_t ctx;

	adrs_c[0] = adrs->b[3];
	memcpy(adrs_c + 1, adrs->b + 8, 8);
	adrs_c[9] = adrs->b[19];
	memcpy(adrs_c + 10, adrs->b + 20, 12);

	mp_crypto_sha256_init(&ctx);
	mp_crypto_sha256_update(&ctx, pkseed, MP_CRYPTO_SLH_N);
	mp_crypto_sha256_update(&ctx, zero48, 48);
	mp_crypto_sha256_update(&ctx, adrs_c, 22);
	if (msglen) mp_crypto_sha256_update(&ctx, msg, msglen);
	uint8_t d[MP_CRYPTO_SHA256_SIZE];
	mp_crypto_sha256_final(&ctx, d);
	memcpy(out, d, MP_CRYPTO_SLH_N);
	mp_crypto_wipe(d, sizeof(d));
}

/* ---- MGF1-SHA-256 ------------------------------------------------------ */
static void slh_mgf1(const uint8_t *seed, unsigned seedlen, uint8_t *mask, unsigned masklen) {
	uint8_t ctr[4];
	uint8_t d[MP_CRYPTO_SHA256_SIZE];
	unsigned pos = 0;
	uint32_t c = 0;
	while (pos < masklen) {
		adrs_set_u32(ctr, c);
		mp_crypto_sha256_t ctx;
		mp_crypto_sha256_init(&ctx);
		mp_crypto_sha256_update(&ctx, seed, seedlen);
		mp_crypto_sha256_update(&ctx, ctr, 4);
		mp_crypto_sha256_final(&ctx, d);
		unsigned n = masklen - pos;
		if (n > MP_CRYPTO_SHA256_SIZE) n = MP_CRYPTO_SHA256_SIZE;
		memcpy(mask + pos, d, n);
		pos += n;
		c++;
	}
}

/* One workspace per held slot. The key bytes stay in the caller's buffer. */
struct _slh_ws {
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	uint8_t skseed[2][MP_CRYPTO_SLH_N];
	uint8_t skprf[2][MP_CRYPTO_SLH_N];
	unsigned int sca;
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
	unsigned int held_slot;
	mp_crypto_lock_t held_key;
#endif
#if MP_CRYPTO_SCA_HASHSIG
	/* Chain tops of one WOTS+ key, two shares. */
	uint8_t w0[MP_CRYPTO_SLH_LEN * MP_CRYPTO_SLH_N];
	uint8_t w1[MP_CRYPTO_SLH_LEN * MP_CRYPTO_SLH_N];
#endif
#endif
	mp_bool_t fuse_said;
};

static struct _slh_ws _slh_ws[MP_CRYPTO_SLH_SLOTS];
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
MP_CRYPTO_POOL(_slh_pool, MP_CRYPTO_SLH_SLOTS);
#endif

static struct _slh_ws *_slh_take(unsigned int *slot, mp_crypto_lock_t *key) {
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
	*key = mp_crypto_pool_take(&_slh_pool, slot);
	return(&_slh_ws[*slot]);
#else
	(void)key;
	*slot = 0;
	return(&_slh_ws[0]);
#endif
}

static void _slh_give(unsigned int slot, mp_crypto_lock_t key) {
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
	mp_crypto_pool_give(&_slh_pool, slot, key);
#else
	(void)slot;
	(void)key;
#endif
}

#ifdef MP_CRYPTO_SCA
/* The slot this caller holds. The index picks a workspace. */
static struct _slh_ws *_slh_mine(void) {
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
	return(&_slh_ws[mp_crypto_pool_mine(&_slh_pool)]);
#else
	return(&_slh_ws[0]);
#endif
}
#endif

#ifdef MP_CRYPTO_SCA
/* A function that names these has `struct _slh_ws *ws` for its slot. */
#define _slh_rng (ws->rng)
#define _slh_skseed (ws->skseed)
#define _slh_skprf (ws->skprf)
#define _slh_sca (ws->sca)
#if MP_CRYPTO_SCA_HASHSIG
#define _slh_w0 (ws->w0)
#define _slh_w1 (ws->w1)
#endif

static void _slh_share(uint8_t *a, uint8_t *b, const uint8_t *sec, unsigned n) {
	struct _slh_ws *ws;
	unsigned i;

	ws = _slh_mine();
	mp_crypto_mask_fill(&_slh_rng, b, n);
	for(i = 0; i < n; i++) {
		uint32_t m = b[i];

		a[i] = (uint8_t)mp_ct_barrier((uint32_t)sec[i] ^ m);
		b[i] = (uint8_t)mp_ct_barrier(m);
	}
}

static void _slh_refresh(uint8_t *a, uint8_t *b, unsigned n) {
	struct _slh_ws *ws;
	unsigned off;

	ws = _slh_mine();
	for(off = 0; off < n; off += 4) {
		uint32_t w[2];

		memcpy(&w[0], a + off, 4);
		memcpy(&w[1], b + off, 4);
		mp_crypto_mask_refresh(&_slh_rng, w);
		MP_CRYPTO_MASK_PROBE(w[0]);
		memcpy(a + off, &w[0], 4);
		memcpy(b + off, &w[1], 4);
	}
}

static void _slh_probe(const uint8_t *p, unsigned n) {
	unsigned off;

	for(off = 0; off + 4 <= n; off += 4) {
		uint32_t w;

		memcpy(&w, p + off, 4);
		MP_CRYPTO_MASK_PROBE(w);
		(void)w;
	}
}

static void _slh_sca_close(void) {
	struct _slh_ws *ws;
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
	unsigned int slot;
	mp_crypto_lock_t key;
#endif

	ws = _slh_mine();
	_slh_sca = 0;
	mp_crypto_wipe(_slh_skseed, sizeof(_slh_skseed));
	mp_crypto_wipe(_slh_skprf, sizeof(_slh_skprf));
	mp_crypto_mask_stop(&_slh_rng);
#if MP_CRYPTO_SCA_HASHSIG
	mp_crypto_wipe(_slh_w0, sizeof(_slh_w0));
	mp_crypto_wipe(_slh_w1, sizeof(_slh_w1));
#endif
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
	slot = ws->held_slot;
	key = ws->held_key;
	_slh_give(slot, key);
#endif
}

static mp_ret_t _slh_sca_open(const uint8_t *skseed, const uint8_t *skprf) {
	struct _slh_ws *ws;
	unsigned int slot;
	mp_crypto_lock_t key;

	ws = _slh_take(&slot, &key);
	if(mp_crypto_mask_start(&_slh_rng) != TRUE) {
		_slh_give(slot, key);
		return(FALSE);
	}
	_slh_share(_slh_skseed[0], _slh_skseed[1], skseed, MP_CRYPTO_SLH_N);
	if(skprf)
		_slh_share(_slh_skprf[0], _slh_skprf[1], skprf, MP_CRYPTO_SLH_N);
	_slh_sca = 1;
#ifdef SUPPORT_COMMON_CRYPTO_LOCK
	ws->held_slot = slot;
	ws->held_key = key;
#else
	(void)slot;
#endif
	return(TRUE);
}

/* XOR the shares into dst. Does not mark dst public: the caller does that
 * only when these bytes are written to a signature or a public key. */
static void _slh_recombine(uint8_t *dst, const uint8_t *a, const uint8_t *b, unsigned n) {
	unsigned i;

	_slh_probe(a, n);
	for(i = 0; i < n; i++)
		dst[i] = (uint8_t)(a[i] ^ b[i]);
}

/* Trunc_n(SHA-256(PK.seed || 0^48 || ADRS_c || msg)) on Boolean shares.
 * msg0/msg1 stay shared; n bytes of each digest share are returned.
 * msglen is a multiple of 4 (every SLH-DSA block this hashes). */
static void slh_thash_m(uint8_t out0[MP_CRYPTO_SLH_N], uint8_t out1[MP_CRYPTO_SLH_N],
		uint8_t *msg0, uint8_t *msg1, unsigned msglen,
		const uint8_t pkseed[MP_CRYPTO_SLH_N], const mp_crypto_slh_adrs_t *adrs) {
	struct _slh_ws *ws;
	enum { PUB = MP_CRYPTO_SLH_N + 48 + 22 };
	uint8_t pub[PUB];
	uint8_t p0[PUB], p1[PUB];
	uint8_t d0[MP_CRYPTO_SHA256_SIZE], d1[MP_CRYPTO_SHA256_SIZE];
	mp_crypto_mask_sha256_t ctx;
	unsigned i;

	ws = _slh_mine();
	memcpy(pub, pkseed, MP_CRYPTO_SLH_N);
	memset(pub + MP_CRYPTO_SLH_N, 0, 48);
	pub[64] = adrs->b[3];
	memcpy(pub + 65, adrs->b + 8, 8);
	pub[73] = adrs->b[19];
	memcpy(pub + 74, adrs->b + 20, 12);
	mp_crypto_mask_fill(&_slh_rng, p1, PUB);
	for(i = 0; i < PUB; i++)
		p0[i] = (uint8_t)mp_ct_barrier((uint32_t)pub[i] ^ p1[i]);
	if(msglen)
		_slh_refresh(msg0, msg1, msglen);
	mp_crypto_mask_sha256_init(&ctx);
	mp_crypto_mask_sha256_update(&ctx, &_slh_rng, p0, p1, PUB);
	if(msglen)
		mp_crypto_mask_sha256_update(&ctx, &_slh_rng, msg0, msg1, msglen);
	mp_crypto_mask_sha256_final(&ctx, &_slh_rng, d0, d1);
	_slh_probe(d0, MP_CRYPTO_SHA256_SIZE);
	memcpy(out0, d0, MP_CRYPTO_SLH_N);
	memcpy(out1, d1, MP_CRYPTO_SLH_N);
	mp_crypto_wipe(pub, sizeof(pub));
	mp_crypto_wipe(p0, sizeof(p0));
	mp_crypto_wipe(p1, sizeof(p1));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(&ctx, sizeof(ctx));
}

/* PRF shares: thash of the shared SK.seed. Not recombined. */
static void _slh_prf_shares(uint8_t out0[MP_CRYPTO_SLH_N], uint8_t out1[MP_CRYPTO_SLH_N],
		const uint8_t pkseed[MP_CRYPTO_SLH_N], const mp_crypto_slh_adrs_t *adrs) {
	struct _slh_ws *ws;

	ws = _slh_mine();
	if(!_slh_sca) {
		mp_crypto_wipe(out0, MP_CRYPTO_SLH_N);
		mp_crypto_wipe(out1, MP_CRYPTO_SLH_N);
		return;
	}
	_slh_refresh(_slh_skseed[0], _slh_skseed[1], MP_CRYPTO_SLH_N);
	slh_thash_m(out0, out1, _slh_skseed[0], _slh_skseed[1], MP_CRYPTO_SLH_N, pkseed, adrs);
}

#if MP_CRYPTO_SCA_HASHSIG
/* steps hashes of a shared chain value. steps is public. */
static void slh_chain_m(uint8_t *out0, uint8_t *out1, const uint8_t *x0, const uint8_t *x1,
		uint32_t start, uint32_t steps, const uint8_t pkseed[MP_CRYPTO_SLH_N],
		mp_crypto_slh_adrs_t *adrs) {
	uint8_t a0[MP_CRYPTO_SLH_N], a1[MP_CRYPTO_SLH_N];
	uint8_t b0[MP_CRYPTO_SLH_N], b1[MP_CRYPTO_SLH_N];
	uint32_t i;

	memcpy(a0, x0, MP_CRYPTO_SLH_N);
	memcpy(a1, x1, MP_CRYPTO_SLH_N);
	for(i = 0; i < steps; i++) {
		adrs_set_hash(adrs, start + i);
		slh_thash_m(b0, b1, a0, a1, MP_CRYPTO_SLH_N, pkseed, adrs);
		memcpy(a0, b0, MP_CRYPTO_SLH_N);
		memcpy(a1, b1, MP_CRYPTO_SLH_N);
	}
	memcpy(out0, a0, MP_CRYPTO_SLH_N);
	memcpy(out1, a1, MP_CRYPTO_SLH_N);
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
}
#endif

/* R = Trunc16(HMAC-SHA-256(SK.prf, opt || M')). R is the first field of
 * the signature, so only those bytes are recombined. */
static void _slh_prf_msg_masked(uint8_t out[MP_CRYPTO_SLH_N], const uint8_t opt[MP_CRYPTO_SLH_N],
		const uint8_t *m, unsigned mlen) {
	uint8_t ip0[MP_CRYPTO_SHA256_BLOCK], ip1[MP_CRYPTO_SHA256_BLOCK];
	uint8_t op0[MP_CRYPTO_SHA256_BLOCK], op1[MP_CRYPTO_SHA256_BLOCK];
	uint8_t in0[MP_CRYPTO_SHA256_SIZE], in1[MP_CRYPTO_SHA256_SIZE];
	uint8_t o0[MP_CRYPTO_SHA256_SIZE], o1[MP_CRYPTO_SHA256_SIZE];
	uint8_t pre[2];
	mp_crypto_mask_sha256_t ctx;
	struct _slh_ws *ws;
	unsigned i;

	ws = _slh_mine();
	if(!_slh_sca) {
		mp_crypto_wipe(out, MP_CRYPTO_SLH_N);
		return;
	}
	_slh_refresh(_slh_skprf[0], _slh_skprf[1], MP_CRYPTO_SLH_N);
	for(i = 0; i < MP_CRYPTO_SLH_N; i++) {
		ip0[i] = (uint8_t)mp_ct_barrier((uint32_t)_slh_skprf[0][i] ^ 0x36u);
		ip1[i] = (uint8_t)mp_ct_barrier(_slh_skprf[1][i]);
		op0[i] = (uint8_t)mp_ct_barrier((uint32_t)_slh_skprf[0][i] ^ 0x5cu);
		op1[i] = (uint8_t)mp_ct_barrier(_slh_skprf[1][i]);
	}
	mp_crypto_mask_fill(&_slh_rng, ip1 + MP_CRYPTO_SLH_N, MP_CRYPTO_SHA256_BLOCK - MP_CRYPTO_SLH_N);
	mp_crypto_mask_fill(&_slh_rng, op1 + MP_CRYPTO_SLH_N, MP_CRYPTO_SHA256_BLOCK - MP_CRYPTO_SLH_N);
	for(i = MP_CRYPTO_SLH_N; i < MP_CRYPTO_SHA256_BLOCK; i++) {
		ip0[i] = (uint8_t)mp_ct_barrier(0x36u ^ ip1[i]);
		op0[i] = (uint8_t)mp_ct_barrier(0x5cu ^ op1[i]);
	}
	_slh_refresh(ip0, ip1, MP_CRYPTO_SHA256_BLOCK);
	_slh_refresh(op0, op1, MP_CRYPTO_SHA256_BLOCK);

	mp_crypto_mask_sha256_init(&ctx);
	mp_crypto_mask_sha256_update(&ctx, &_slh_rng, ip0, ip1, MP_CRYPTO_SHA256_BLOCK);
	mp_crypto_mask_sha256_update(&ctx, &_slh_rng, opt, NULL, MP_CRYPTO_SLH_N);
	pre[0] = 0;
	pre[1] = 0;
	mp_crypto_mask_sha256_update(&ctx, &_slh_rng, pre, NULL, 2);
	if(mlen)
		mp_crypto_mask_sha256_update(&ctx, &_slh_rng, m, NULL, mlen);
	mp_crypto_mask_sha256_final(&ctx, &_slh_rng, in0, in1);
	_slh_probe(in0, MP_CRYPTO_SHA256_SIZE);
	mp_crypto_wipe(&ctx, sizeof(ctx));
	_slh_refresh(in0, in1, MP_CRYPTO_SHA256_SIZE);

	mp_crypto_mask_sha256_init(&ctx);
	mp_crypto_mask_sha256_update(&ctx, &_slh_rng, op0, op1, MP_CRYPTO_SHA256_BLOCK);
	mp_crypto_mask_sha256_update(&ctx, &_slh_rng, in0, in1, MP_CRYPTO_SHA256_SIZE);
	mp_crypto_mask_sha256_final(&ctx, &_slh_rng, o0, o1);
	_slh_probe(o0, MP_CRYPTO_SHA256_SIZE);
	for(i = 0; i < MP_CRYPTO_SLH_N; i++)
		out[i] = (uint8_t)(o0[i] ^ o1[i]);
	/* R is the first field of the signature. */
	mp_ct_public_mem(out, MP_CRYPTO_SLH_N);
	mp_crypto_wipe(ip0, sizeof(ip0));
	mp_crypto_wipe(ip1, sizeof(ip1));
	mp_crypto_wipe(op0, sizeof(op0));
	mp_crypto_wipe(op1, sizeof(op1));
	mp_crypto_wipe(in0, sizeof(in0));
	mp_crypto_wipe(in1, sizeof(in1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	mp_crypto_wipe(pre, sizeof(pre));
	mp_crypto_wipe(&ctx, sizeof(ctx));
}
#endif

/* ---- PRF_msg: R = Trunc16(HMAC-SHA-256(SK.prf, opt || M')) ------------- *
 * Streamed so the message may be arbitrarily large (no alloca).            */
static void slh_prf_msg(uint8_t out[MP_CRYPTO_SLH_N], const uint8_t skprf[MP_CRYPTO_SLH_N],
		const uint8_t opt[MP_CRYPTO_SLH_N], const uint8_t *m, unsigned mlen) {
#ifdef MP_CRYPTO_SCA
	(void)skprf;
	_slh_prf_msg_masked(out, opt, m, mlen);
#else
	uint8_t ipad[MP_CRYPTO_SHA256_BLOCK];
	uint8_t opad[MP_CRYPTO_SHA256_BLOCK];
	unsigned i;
	for (i = 0; i < MP_CRYPTO_SLH_N; i++) {
		ipad[i] = skprf[i] ^ 0x36;
		opad[i] = skprf[i] ^ 0x5c;
	}
	for (; i < MP_CRYPTO_SHA256_BLOCK; i++) {
		ipad[i] = 0x36;
		opad[i] = 0x5c;
	}
	uint8_t inner[MP_CRYPTO_SHA256_SIZE];
	mp_crypto_sha256_t c;
	mp_crypto_sha256_init(&c);
	mp_crypto_sha256_update(&c, ipad, MP_CRYPTO_SHA256_BLOCK);
	mp_crypto_sha256_update(&c, opt, MP_CRYPTO_SLH_N);
	/* Pure SLH-DSA: 0x00 || |ctx| || ctx || M, empty context. */
	{
		uint8_t pre[2] = { 0, 0 };
		mp_crypto_sha256_update(&c, pre, 2);
	}
	if (mlen) mp_crypto_sha256_update(&c, m, mlen);
	mp_crypto_sha256_final(&c, inner);

	mp_crypto_sha256_init(&c);
	mp_crypto_sha256_update(&c, opad, MP_CRYPTO_SHA256_BLOCK);
	mp_crypto_sha256_update(&c, inner, MP_CRYPTO_SHA256_SIZE);
	mp_crypto_sha256_final(&c, inner);
	memcpy(out, inner, MP_CRYPTO_SLH_N);
	/* R is the first field of the signature. */
	mp_ct_public_mem(out, MP_CRYPTO_SLH_N);
	mp_crypto_wipe(ipad, sizeof(ipad));
	mp_crypto_wipe(opad, sizeof(opad));
	mp_crypto_wipe(inner, sizeof(inner));
#endif
}

/* ---- H_msg: MGF1-SHA-256(R || PK.seed || SHA-256(R || PK.seed || PK.root || M'), m) */
static void slh_h_msg(uint8_t *digest, const uint8_t r[MP_CRYPTO_SLH_N],
		const uint8_t pkseed[MP_CRYPTO_SLH_N], const uint8_t pkroot[MP_CRYPTO_SLH_N],
		const uint8_t *m, unsigned mlen) {
	/* inner = SHA-256(R || PK.seed || PK.root || M') */
	mp_crypto_sha256_t c;
	uint8_t inner[MP_CRYPTO_SHA256_SIZE];
	mp_crypto_sha256_init(&c);
	mp_crypto_sha256_update(&c, r, MP_CRYPTO_SLH_N);
	mp_crypto_sha256_update(&c, pkseed, MP_CRYPTO_SLH_N);
	mp_crypto_sha256_update(&c, pkroot, MP_CRYPTO_SLH_N);
	/* Pure SLH-DSA: 0x00 || |ctx| || ctx || M, empty context. */
	{
		uint8_t pre[2] = { 0, 0 };
		mp_crypto_sha256_update(&c, pre, 2);
	}
	if (mlen) mp_crypto_sha256_update(&c, m, mlen);
	mp_crypto_sha256_final(&c, inner);

	/* seed = R || PK.seed || inner  (16 + 16 + 32 = 64 bytes) */
	uint8_t seed[MP_CRYPTO_SLH_N + MP_CRYPTO_SLH_N + MP_CRYPTO_SHA256_SIZE];
	memcpy(seed, r, MP_CRYPTO_SLH_N);
	memcpy(seed + MP_CRYPTO_SLH_N, pkseed, MP_CRYPTO_SLH_N);
	memcpy(seed + 2*MP_CRYPTO_SLH_N, inner, MP_CRYPTO_SHA256_SIZE);
	slh_mgf1(seed, sizeof(seed), digest, MP_CRYPTO_SLH_M);
}

/* ---- PRF: Trunc16(SHA-256(PK.seed || 0^48 || ADRS_c || SK.seed)) ------- *
 * This is thash with msg = SK.seed. With MP_CRYPTO_SCA_HASHSIG the chain
 * callers use _slh_prf_shares and this recombining wrapper is not linked. */
#if !defined(MP_CRYPTO_SCA) || !MP_CRYPTO_SCA_HASHSIG
static void slh_prf(uint8_t out[MP_CRYPTO_SLH_N], const uint8_t pkseed[MP_CRYPTO_SLH_N],
		const uint8_t skseed[MP_CRYPTO_SLH_N], const mp_crypto_slh_adrs_t *adrs) {
#ifdef MP_CRYPTO_SCA
	uint8_t a[MP_CRYPTO_SLH_N], b[MP_CRYPTO_SLH_N];

	(void)skseed;
	_slh_prf_shares(a, b, pkseed, adrs);
	_slh_recombine(out, a, b, MP_CRYPTO_SLH_N);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
#else
	slh_thash(out, skseed, MP_CRYPTO_SLH_N, pkseed, adrs);
#endif
}
#endif

/* apply thash `steps` times, hash address running from `start` */
static void slh_chain(uint8_t *out, const uint8_t *x, uint32_t start, uint32_t steps,
		const uint8_t pkseed[MP_CRYPTO_SLH_N], mp_crypto_slh_adrs_t *adrs) {
	memcpy(out, x, MP_CRYPTO_SLH_N);
	uint32_t i;
	for (i = 0; i < steps; i++) {
		adrs_set_hash(adrs, start + i);
		uint8_t tmp[MP_CRYPTO_SLH_N];
		slh_thash(tmp, out, MP_CRYPTO_SLH_N, pkseed, adrs);
		memcpy(out, tmp, MP_CRYPTO_SLH_N);
		mp_crypto_wipe(tmp, sizeof(tmp));
	}
}

/* len1 base-w values from m, plus len2 checksum values */
static void slh_wots_lengths(uint32_t lengths[MP_CRYPTO_SLH_LEN], const uint8_t m[MP_CRYPTO_SLH_N]) {
	slh_base_2b(m, MP_CRYPTO_SLH_LG_W, lengths, MP_CRYPTO_SLH_LEN1);
	uint32_t csum = 0;
	unsigned i;
	for (i = 0; i < MP_CRYPTO_SLH_LEN1; i++)
		csum += (MP_CRYPTO_SLH_W - 1) - lengths[i];
	unsigned shift = (8 - (MP_CRYPTO_SLH_LEN2 * MP_CRYPTO_SLH_LG_W) % 8) % 8;
	csum <<= shift;
	uint8_t cb[2] = { (uint8_t)(csum >> 8), (uint8_t)(csum & 0xff) };
	slh_base_2b(cb, MP_CRYPTO_SLH_LG_W, lengths + MP_CRYPTO_SLH_LEN1, MP_CRYPTO_SLH_LEN2);
}

/* wots_pkGen: derive sk_i via PRF (type WOTS_PRF), chain w-1 steps (type
 * WOTS_HASH), compress with T_l (type WOTS_PK). kp = keypair address.
 * MP_CRYPTO_SCA_HASHSIG uses slh_wots_pkGen_m instead. */
#if !defined(MP_CRYPTO_SCA) || !MP_CRYPTO_SCA_HASHSIG
static void slh_wots_pkGen(uint8_t pk[MP_CRYPTO_SLH_N], uint32_t kp,
		const uint8_t skseed[MP_CRYPTO_SLH_N], const uint8_t pkseed[MP_CRYPTO_SLH_N],
		const mp_crypto_slh_adrs_t *base) {
	uint8_t buf[MP_CRYPTO_SLH_LEN * MP_CRYPTO_SLH_N];
	unsigned i;
	for (i = 0; i < MP_CRYPTO_SLH_LEN; i++) {
		mp_crypto_slh_adrs_t a = *base;
		adrs_set_type(&a, MP_CRYPTO_SLH_ADRS_WOTS_PRF);
		adrs_set_keypair(&a, kp);
		adrs_set_chain(&a, i);
		adrs_set_hash(&a, 0);
		uint8_t ski[MP_CRYPTO_SLH_N];
		slh_prf(ski, pkseed, skseed, &a);

		mp_crypto_slh_adrs_t c = *base;
		adrs_set_type(&c, MP_CRYPTO_SLH_ADRS_WOTS_HASH);
		adrs_set_keypair(&c, kp);
		adrs_set_chain(&c, i);
		adrs_set_hash(&c, 0);
		slh_chain(buf + i * MP_CRYPTO_SLH_N, ski, 0, MP_CRYPTO_SLH_W - 1, pkseed, &c);
		mp_crypto_wipe(ski, sizeof(ski));
	}
	mp_crypto_slh_adrs_t p = *base;
	adrs_set_type(&p, MP_CRYPTO_SLH_ADRS_WOTS_PK);
	adrs_set_keypair(&p, kp);
	slh_thash(pk, buf, MP_CRYPTO_SLH_LEN * MP_CRYPTO_SLH_N, pkseed, &p);
}
#endif

/* wots_sign: chain each sk_i `lengths[i]` steps; output len*n bytes */
static void slh_wots_sign(uint8_t *sig, const uint8_t m[MP_CRYPTO_SLH_N], uint32_t kp,
		const uint8_t skseed[MP_CRYPTO_SLH_N], const uint8_t pkseed[MP_CRYPTO_SLH_N],
		const mp_crypto_slh_adrs_t *base) {
	uint32_t lengths[MP_CRYPTO_SLH_LEN];
	slh_wots_lengths(lengths, m);
	unsigned i;
	for (i = 0; i < MP_CRYPTO_SLH_LEN; i++) {
		mp_crypto_slh_adrs_t a = *base;
		adrs_set_type(&a, MP_CRYPTO_SLH_ADRS_WOTS_PRF);
		adrs_set_keypair(&a, kp);
		adrs_set_chain(&a, i);
		adrs_set_hash(&a, 0);
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
		uint8_t s0[MP_CRYPTO_SLH_N], s1[MP_CRYPTO_SLH_N];
		uint8_t c0[MP_CRYPTO_SLH_N], c1[MP_CRYPTO_SLH_N];
		mp_crypto_slh_adrs_t c = *base;

		(void)skseed;
		_slh_prf_shares(s0, s1, pkseed, &a);
		adrs_set_type(&c, MP_CRYPTO_SLH_ADRS_WOTS_HASH);
		adrs_set_keypair(&c, kp);
		adrs_set_chain(&c, i);
		adrs_set_hash(&c, 0);
		slh_chain_m(c0, c1, s0, s1, 0, lengths[i], pkseed, &c);
		_slh_recombine(sig + i * MP_CRYPTO_SLH_N, c0, c1, MP_CRYPTO_SLH_N);
		mp_crypto_wipe(s0, sizeof(s0));
		mp_crypto_wipe(s1, sizeof(s1));
		mp_crypto_wipe(c0, sizeof(c0));
		mp_crypto_wipe(c1, sizeof(c1));
#else
		uint8_t ski[MP_CRYPTO_SLH_N];
		slh_prf(ski, pkseed, skseed, &a);

		mp_crypto_slh_adrs_t c = *base;
		adrs_set_type(&c, MP_CRYPTO_SLH_ADRS_WOTS_HASH);
		adrs_set_keypair(&c, kp);
		adrs_set_chain(&c, i);
		adrs_set_hash(&c, 0);
		slh_chain(sig + i * MP_CRYPTO_SLH_N, ski, 0, lengths[i], pkseed, &c);
		mp_crypto_wipe(ski, sizeof(ski));
#endif
		/* The revealed chain value is a signature field. */
		mp_ct_public_mem(sig + i * MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N);
	}
}

/* wots_pkFromSig: chain each sig value (w-1 - lengths[i]) steps, then T_l */
static void slh_wots_pkFromSig(uint8_t pk[MP_CRYPTO_SLH_N], const uint8_t *sig,
		const uint8_t m[MP_CRYPTO_SLH_N], uint32_t kp,
		const uint8_t pkseed[MP_CRYPTO_SLH_N], const mp_crypto_slh_adrs_t *base) {
	uint32_t lengths[MP_CRYPTO_SLH_LEN];
	slh_wots_lengths(lengths, m);
	uint8_t buf[MP_CRYPTO_SLH_LEN * MP_CRYPTO_SLH_N];
	unsigned i;
	for (i = 0; i < MP_CRYPTO_SLH_LEN; i++) {
		mp_crypto_slh_adrs_t c = *base;
		adrs_set_type(&c, MP_CRYPTO_SLH_ADRS_WOTS_HASH);
		adrs_set_keypair(&c, kp);
		adrs_set_chain(&c, i);
		adrs_set_hash(&c, 0);
		slh_chain(buf + i * MP_CRYPTO_SLH_N, sig + i * MP_CRYPTO_SLH_N, lengths[i],
			(MP_CRYPTO_SLH_W - 1) - lengths[i], pkseed, &c);
	}
	mp_crypto_slh_adrs_t p = *base;
	adrs_set_type(&p, MP_CRYPTO_SLH_ADRS_WOTS_PK);
	adrs_set_keypair(&p, kp);
	slh_thash(pk, buf, MP_CRYPTO_SLH_LEN * MP_CRYPTO_SLH_N, pkseed, &p);
}

/* ---- XMSS (subtree height h') ------------------------------------------ */

#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
/* Full WOTS+ chains and T_l on shares. The chain tops are not published. */
static void slh_wots_pkGen_m(uint8_t pk0[MP_CRYPTO_SLH_N], uint8_t pk1[MP_CRYPTO_SLH_N],
		uint32_t kp, const uint8_t pkseed[MP_CRYPTO_SLH_N], const mp_crypto_slh_adrs_t *base) {
	struct _slh_ws *ws;
	unsigned i;

	ws = _slh_mine();
	for(i = 0; i < MP_CRYPTO_SLH_LEN; i++) {
		mp_crypto_slh_adrs_t a = *base;
		mp_crypto_slh_adrs_t c = *base;
		uint8_t s0[MP_CRYPTO_SLH_N], s1[MP_CRYPTO_SLH_N];

		adrs_set_type(&a, MP_CRYPTO_SLH_ADRS_WOTS_PRF);
		adrs_set_keypair(&a, kp);
		adrs_set_chain(&a, i);
		adrs_set_hash(&a, 0);
		_slh_prf_shares(s0, s1, pkseed, &a);
		adrs_set_type(&c, MP_CRYPTO_SLH_ADRS_WOTS_HASH);
		adrs_set_keypair(&c, kp);
		adrs_set_chain(&c, i);
		adrs_set_hash(&c, 0);
		slh_chain_m(_slh_w0 + i * MP_CRYPTO_SLH_N, _slh_w1 + i * MP_CRYPTO_SLH_N,
			s0, s1, 0, MP_CRYPTO_SLH_W - 1, pkseed, &c);
		mp_crypto_wipe(s0, sizeof(s0));
		mp_crypto_wipe(s1, sizeof(s1));
	}
	{
		mp_crypto_slh_adrs_t p = *base;

		adrs_set_type(&p, MP_CRYPTO_SLH_ADRS_WOTS_PK);
		adrs_set_keypair(&p, kp);
		slh_thash_m(pk0, pk1, _slh_w0, _slh_w1, MP_CRYPTO_SLH_LEN * MP_CRYPTO_SLH_N, pkseed, &p);
	}
	mp_crypto_wipe(_slh_w0, sizeof(_slh_w0));
	mp_crypto_wipe(_slh_w1, sizeof(_slh_w1));
}

/* Same ADRS updates as slh_xmss_node. The node stays shared. */
static void slh_xmss_node_m(uint8_t out0[MP_CRYPTO_SLH_N], uint8_t out1[MP_CRYPTO_SLH_N],
		uint32_t i, uint32_t h, const uint8_t pkseed[MP_CRYPTO_SLH_N], mp_crypto_slh_adrs_t *adrs) {
	if(h == 0) {
		adrs_set_type_clear(adrs, MP_CRYPTO_SLH_ADRS_WOTS_HASH);
		adrs_set_keypair(adrs, i);
		slh_wots_pkGen_m(out0, out1, i, pkseed, adrs);
		return;
	}
	{
		uint8_t l0[MP_CRYPTO_SLH_N], l1[MP_CRYPTO_SLH_N];
		uint8_t r0[MP_CRYPTO_SLH_N], r1[MP_CRYPTO_SLH_N];
		uint8_t m0[2 * MP_CRYPTO_SLH_N], m1[2 * MP_CRYPTO_SLH_N];

		slh_xmss_node_m(l0, l1, 2 * i, h - 1, pkseed, adrs);
		slh_xmss_node_m(r0, r1, 2 * i + 1, h - 1, pkseed, adrs);
		adrs_set_type_clear(adrs, MP_CRYPTO_SLH_ADRS_TREE);
		adrs_set_treeheight(adrs, h);
		adrs_set_treeindex(adrs, i);
		memcpy(m0, l0, MP_CRYPTO_SLH_N);
		memcpy(m0 + MP_CRYPTO_SLH_N, r0, MP_CRYPTO_SLH_N);
		memcpy(m1, l1, MP_CRYPTO_SLH_N);
		memcpy(m1 + MP_CRYPTO_SLH_N, r1, MP_CRYPTO_SLH_N);
		slh_thash_m(out0, out1, m0, m1, 2 * MP_CRYPTO_SLH_N, pkseed, adrs);
		mp_crypto_wipe(l0, sizeof(l0));
		mp_crypto_wipe(l1, sizeof(l1));
		mp_crypto_wipe(r0, sizeof(r0));
		mp_crypto_wipe(r1, sizeof(r1));
		mp_crypto_wipe(m0, sizeof(m0));
		mp_crypto_wipe(m1, sizeof(m1));
	}
}
#endif

/* recursive: root of subtree at (index i, height h) */
static void slh_xmss_node(uint8_t out[MP_CRYPTO_SLH_N], uint32_t i, uint32_t h,
		const uint8_t skseed[MP_CRYPTO_SLH_N], const uint8_t pkseed[MP_CRYPTO_SLH_N],
		mp_crypto_slh_adrs_t *adrs) {
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
	uint8_t a[MP_CRYPTO_SLH_N], b[MP_CRYPTO_SLH_N];

	(void)skseed;
	slh_xmss_node_m(a, b, i, h, pkseed, adrs);
	_slh_recombine(out, a, b, MP_CRYPTO_SLH_N);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
#else
	if (h == 0) {
		adrs_set_type_clear(adrs, MP_CRYPTO_SLH_ADRS_WOTS_HASH);
		adrs_set_keypair(adrs, i);
		slh_wots_pkGen(out, i, skseed, pkseed, adrs);
		return;
	}
	uint8_t left[MP_CRYPTO_SLH_N], right[MP_CRYPTO_SLH_N];
	slh_xmss_node(left, 2*i, h-1, skseed, pkseed, adrs);
	slh_xmss_node(right, 2*i+1, h-1, skseed, pkseed, adrs);
	adrs_set_type_clear(adrs, MP_CRYPTO_SLH_ADRS_TREE);
	adrs_set_treeheight(adrs, h);
	adrs_set_treeindex(adrs, i);
	uint8_t msg[2*MP_CRYPTO_SLH_N];
	memcpy(msg, left, MP_CRYPTO_SLH_N);
	memcpy(msg + MP_CRYPTO_SLH_N, right, MP_CRYPTO_SLH_N);
	slh_thash(out, msg, 2*MP_CRYPTO_SLH_N, pkseed, adrs);
#endif
}

/* xmss_sign: writes (h'+len)*n bytes into sig */
static void slh_xmss_sign(uint8_t *sig, const uint8_t m[MP_CRYPTO_SLH_N], uint32_t idx,
		const uint8_t skseed[MP_CRYPTO_SLH_N], const uint8_t pkseed[MP_CRYPTO_SLH_N],
		mp_crypto_slh_adrs_t *adrs) {
	uint32_t j;
	for (j = 0; j < MP_CRYPTO_SLH_HP; j++) {
		uint32_t k = (idx >> j) ^ 1;
		slh_xmss_node(sig + MP_CRYPTO_SLH_LEN*MP_CRYPTO_SLH_N + j*MP_CRYPTO_SLH_N,
			k, j, skseed, pkseed, adrs);
		/* Authentication-path node. */
		mp_ct_public_mem(sig + MP_CRYPTO_SLH_LEN*MP_CRYPTO_SLH_N + j*MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N);
	}
	adrs_set_type_clear(adrs, MP_CRYPTO_SLH_ADRS_WOTS_HASH);
	adrs_set_keypair(adrs, idx);
	slh_wots_sign(sig, m, idx, skseed, pkseed, adrs);
}

/* xmss_pkFromSig: sig = wots(len*n) || AUTH(h'*n); returns root */
static void slh_xmss_pkFromSig(uint8_t root[MP_CRYPTO_SLH_N], uint32_t idx,
		const uint8_t *sig, const uint8_t m[MP_CRYPTO_SLH_N],
		const uint8_t pkseed[MP_CRYPTO_SLH_N], mp_crypto_slh_adrs_t *adrs) {
	const uint8_t *wots = sig;
	const uint8_t *auth = sig + MP_CRYPTO_SLH_LEN*MP_CRYPTO_SLH_N;
	adrs_set_type_clear(adrs, MP_CRYPTO_SLH_ADRS_WOTS_HASH);
	adrs_set_keypair(adrs, idx);
	uint8_t node[2][MP_CRYPTO_SLH_N];
	slh_wots_pkFromSig(node[0], wots, m, idx, pkseed, adrs);
	adrs_set_type_clear(adrs, MP_CRYPTO_SLH_ADRS_TREE);
	uint32_t treeidx = idx;
	adrs_set_treeindex(adrs, treeidx);
	uint32_t j;
	for (j = 0; j < MP_CRYPTO_SLH_HP; j++) {
		adrs_set_treeheight(adrs, j+1);
		uint8_t msg[2*MP_CRYPTO_SLH_N];
		if (((idx >> j) & 1) == 0) {
			treeidx = treeidx / 2;
			adrs_set_treeindex(adrs, treeidx);
			memcpy(msg, node[0], MP_CRYPTO_SLH_N);
			memcpy(msg + MP_CRYPTO_SLH_N, auth + j*MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N);
		} else {
			treeidx = (treeidx - 1) / 2;
			adrs_set_treeindex(adrs, treeidx);
			memcpy(msg, auth + j*MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N);
			memcpy(msg + MP_CRYPTO_SLH_N, node[0], MP_CRYPTO_SLH_N);
		}
		slh_thash(node[1], msg, 2*MP_CRYPTO_SLH_N, pkseed, adrs);
		memcpy(node[0], node[1], MP_CRYPTO_SLH_N);
	}
	memcpy(root, node[0], MP_CRYPTO_SLH_N);
}

/* ---- Hypertree --------------------------------------------------------- */

/* ht_sign: writes (h + d*len)*n = d*(h'+len)*n bytes into sig */
static void slh_ht_sign(uint8_t *sig, const uint8_t m[MP_CRYPTO_SLH_N],
		const uint8_t skseed[MP_CRYPTO_SLH_N], const uint8_t pkseed[MP_CRYPTO_SLH_N],
		uint64_t idx_tree, uint32_t idx_leaf) {
	mp_crypto_slh_adrs_t adrs;
	adrs_zero(&adrs);
	adrs_set_tree(&adrs, idx_tree);
	slh_xmss_sign(sig, m, idx_leaf, skseed, pkseed, &adrs);
	uint8_t pk[MP_CRYPTO_SLH_N];
	slh_xmss_pkFromSig(pk, idx_leaf, sig, m, pkseed, &adrs);
	uint32_t layer;
	for (layer = 1; layer < MP_CRYPTO_SLH_D; layer++) {
		idx_leaf = idx_tree & ((1u << MP_CRYPTO_SLH_HP) - 1);
		idx_tree = idx_tree >> MP_CRYPTO_SLH_HP;
		adrs_set_layer(&adrs, layer);
		adrs_set_tree(&adrs, idx_tree);
		uint8_t *sl = sig + layer * (MP_CRYPTO_SLH_HP + MP_CRYPTO_SLH_LEN) * MP_CRYPTO_SLH_N;
		slh_xmss_sign(sl, pk, idx_leaf, skseed, pkseed, &adrs);
		if (layer < MP_CRYPTO_SLH_D - 1)
			slh_xmss_pkFromSig(pk, idx_leaf, sl, pk, pkseed, &adrs);
	}
}

/* ht_verify: returns 1 if the recomputed top-layer root equals pkroot */
static int slh_ht_verify(const uint8_t m[MP_CRYPTO_SLH_N], const uint8_t *sig,
		const uint8_t pkseed[MP_CRYPTO_SLH_N], const uint8_t pkroot[MP_CRYPTO_SLH_N],
		uint64_t idx_tree, uint32_t idx_leaf) {
	mp_crypto_slh_adrs_t adrs;
	adrs_zero(&adrs);
	adrs_set_tree(&adrs, idx_tree);
	const uint8_t *sl = sig;
	uint8_t pk[MP_CRYPTO_SLH_N];
	slh_xmss_pkFromSig(pk, idx_leaf, sl, m, pkseed, &adrs);
	uint32_t layer;
	for (layer = 1; layer < MP_CRYPTO_SLH_D; layer++) {
		idx_leaf = idx_tree & ((1u << MP_CRYPTO_SLH_HP) - 1);
		idx_tree = idx_tree >> MP_CRYPTO_SLH_HP;
		adrs_set_layer(&adrs, layer);
		adrs_set_tree(&adrs, idx_tree);
		sl = sig + layer * (MP_CRYPTO_SLH_HP + MP_CRYPTO_SLH_LEN) * MP_CRYPTO_SLH_N;
		slh_xmss_pkFromSig(pk, idx_leaf, sl, pk, pkseed, &adrs);
	}
	return memcmp(pk, pkroot, MP_CRYPTO_SLH_N) == 0;
}

/* ---- FORS -------------------------------------------------------------- */

#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
static void slh_fors_sk_shares(uint8_t out0[MP_CRYPTO_SLH_N], uint8_t out1[MP_CRYPTO_SLH_N],
		const uint8_t pkseed[MP_CRYPTO_SLH_N], const mp_crypto_slh_adrs_t *adrs, uint32_t idx) {
	mp_crypto_slh_adrs_t a = *adrs;

	adrs_set_type_clear(&a, MP_CRYPTO_SLH_ADRS_FORS_PRF);
	adrs_set_keypair(&a, adrs_get_keypair(adrs));
	adrs_set_treeindex(&a, idx);
	_slh_prf_shares(out0, out1, pkseed, &a);
}

/* Secret leaf is hashed on shares. The node at height h stays shared. */
static void slh_fors_node_m(uint8_t out0[MP_CRYPTO_SLH_N], uint8_t out1[MP_CRYPTO_SLH_N],
		uint32_t i, uint32_t h, const uint8_t pkseed[MP_CRYPTO_SLH_N], mp_crypto_slh_adrs_t *adrs) {
	if(h == 0) {
		uint8_t s0[MP_CRYPTO_SLH_N], s1[MP_CRYPTO_SLH_N];

		slh_fors_sk_shares(s0, s1, pkseed, adrs, i);
		adrs_set_treeheight(adrs, 0);
		adrs_set_treeindex(adrs, i);
		slh_thash_m(out0, out1, s0, s1, MP_CRYPTO_SLH_N, pkseed, adrs);
		mp_crypto_wipe(s0, sizeof(s0));
		mp_crypto_wipe(s1, sizeof(s1));
		return;
	}
	{
		uint8_t l0[MP_CRYPTO_SLH_N], l1[MP_CRYPTO_SLH_N];
		uint8_t r0[MP_CRYPTO_SLH_N], r1[MP_CRYPTO_SLH_N];
		uint8_t m0[2 * MP_CRYPTO_SLH_N], m1[2 * MP_CRYPTO_SLH_N];

		slh_fors_node_m(l0, l1, 2 * i, h - 1, pkseed, adrs);
		slh_fors_node_m(r0, r1, 2 * i + 1, h - 1, pkseed, adrs);
		adrs_set_treeheight(adrs, h);
		adrs_set_treeindex(adrs, i);
		memcpy(m0, l0, MP_CRYPTO_SLH_N);
		memcpy(m0 + MP_CRYPTO_SLH_N, r0, MP_CRYPTO_SLH_N);
		memcpy(m1, l1, MP_CRYPTO_SLH_N);
		memcpy(m1 + MP_CRYPTO_SLH_N, r1, MP_CRYPTO_SLH_N);
		slh_thash_m(out0, out1, m0, m1, 2 * MP_CRYPTO_SLH_N, pkseed, adrs);
		mp_crypto_wipe(l0, sizeof(l0));
		mp_crypto_wipe(l1, sizeof(l1));
		mp_crypto_wipe(r0, sizeof(r0));
		mp_crypto_wipe(r1, sizeof(r1));
		mp_crypto_wipe(m0, sizeof(m0));
		mp_crypto_wipe(m1, sizeof(m1));
	}
}
#else
static void slh_fors_skGen(uint8_t out[MP_CRYPTO_SLH_N], const uint8_t skseed[MP_CRYPTO_SLH_N],
		const uint8_t pkseed[MP_CRYPTO_SLH_N], const mp_crypto_slh_adrs_t *adrs, uint32_t idx) {
	mp_crypto_slh_adrs_t a = *adrs;
	adrs_set_type_clear(&a, MP_CRYPTO_SLH_ADRS_FORS_PRF);
	adrs_set_keypair(&a, adrs_get_keypair(adrs));
	adrs_set_treeindex(&a, idx);
	slh_prf(out, pkseed, skseed, &a);
}
#endif

static void slh_fors_node(uint8_t out[MP_CRYPTO_SLH_N], uint32_t i, uint32_t h,
		const uint8_t skseed[MP_CRYPTO_SLH_N], const uint8_t pkseed[MP_CRYPTO_SLH_N],
		mp_crypto_slh_adrs_t *adrs) {
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
	uint8_t a[MP_CRYPTO_SLH_N], b[MP_CRYPTO_SLH_N];

	(void)skseed;
	slh_fors_node_m(a, b, i, h, pkseed, adrs);
	_slh_recombine(out, a, b, MP_CRYPTO_SLH_N);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
#else
	if (h == 0) {
		uint8_t sk[MP_CRYPTO_SLH_N];
		slh_fors_skGen(sk, skseed, pkseed, adrs, i);
		adrs_set_treeheight(adrs, 0);
		adrs_set_treeindex(adrs, i);
		slh_thash(out, sk, MP_CRYPTO_SLH_N, pkseed, adrs);
		mp_crypto_wipe(sk, sizeof(sk));
		return;
	}
	uint8_t left[MP_CRYPTO_SLH_N], right[MP_CRYPTO_SLH_N];
	slh_fors_node(left, 2*i, h-1, skseed, pkseed, adrs);
	slh_fors_node(right, 2*i+1, h-1, skseed, pkseed, adrs);
	adrs_set_treeheight(adrs, h);
	adrs_set_treeindex(adrs, i);
	uint8_t msg[2*MP_CRYPTO_SLH_N];
	memcpy(msg, left, MP_CRYPTO_SLH_N);
	memcpy(msg + MP_CRYPTO_SLH_N, right, MP_CRYPTO_SLH_N);
	slh_thash(out, msg, 2*MP_CRYPTO_SLH_N, pkseed, adrs);
#endif
}

/* fors_sign: writes k*(a+1)*n bytes into sig */
static void slh_fors_sign(uint8_t *sig, const uint8_t *md,
		const uint8_t skseed[MP_CRYPTO_SLH_N], const uint8_t pkseed[MP_CRYPTO_SLH_N],
		mp_crypto_slh_adrs_t *adrs) {
	uint32_t idx[MP_CRYPTO_SLH_K];
	slh_base_2b(md, MP_CRYPTO_SLH_A, idx, MP_CRYPTO_SLH_K);
	unsigned i;
	for (i = 0; i < MP_CRYPTO_SLH_K; i++) {
		uint8_t *skp = sig + i*(MP_CRYPTO_SLH_A+1)*MP_CRYPTO_SLH_N;
		unsigned j;
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
		{
			uint8_t s0[MP_CRYPTO_SLH_N], s1[MP_CRYPTO_SLH_N];

			(void)skseed;
			slh_fors_sk_shares(s0, s1, pkseed, adrs, i*(1u<<MP_CRYPTO_SLH_A) + idx[i]);
			_slh_recombine(skp, s0, s1, MP_CRYPTO_SLH_N);
			mp_crypto_wipe(s0, sizeof(s0));
			mp_crypto_wipe(s1, sizeof(s1));
		}
#else
		slh_fors_skGen(skp, skseed, pkseed, adrs, i*(1u<<MP_CRYPTO_SLH_A) + idx[i]);
#endif
		/* The revealed FORS secret is a signature field. */
		mp_ct_public_mem(skp, MP_CRYPTO_SLH_N);
		for (j = 0; j < MP_CRYPTO_SLH_A; j++) {
			uint32_t sib = i*(1u << (MP_CRYPTO_SLH_A - j)) + ((idx[i] >> j) ^ 1);
			slh_fors_node(skp + (j+1)*MP_CRYPTO_SLH_N, sib, j, skseed, pkseed, adrs);
			mp_ct_public_mem(skp + (j+1)*MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N);
		}
	}
}

/* fors_pkFromSig: sig is k*(a+1)*n bytes; returns the FORS public key (n) */
static void slh_fors_pkFromSig(uint8_t pk[MP_CRYPTO_SLH_N], const uint8_t *sig,
		const uint8_t *md, const uint8_t pkseed[MP_CRYPTO_SLH_N], mp_crypto_slh_adrs_t *adrs) {
	uint32_t idx[MP_CRYPTO_SLH_K];
	slh_base_2b(md, MP_CRYPTO_SLH_A, idx, MP_CRYPTO_SLH_K);
	uint8_t roots[MP_CRYPTO_SLH_K * MP_CRYPTO_SLH_N];
	unsigned i;
	for (i = 0; i < MP_CRYPTO_SLH_K; i++) {
		const uint8_t *sk = sig + i*(MP_CRYPTO_SLH_A+1)*MP_CRYPTO_SLH_N;
		const uint8_t *auth = sk + MP_CRYPTO_SLH_N;
		adrs_set_treeheight(adrs, 0);
		adrs_set_treeindex(adrs, i*(1u<<MP_CRYPTO_SLH_A) + idx[i]);
		uint8_t node[2][MP_CRYPTO_SLH_N];
		slh_thash(node[0], sk, MP_CRYPTO_SLH_N, pkseed, adrs);
		uint32_t treeidx = i*(1u<<MP_CRYPTO_SLH_A) + idx[i];
		unsigned j;
		for (j = 0; j < MP_CRYPTO_SLH_A; j++) {
			adrs_set_treeheight(adrs, j+1);
			uint8_t msg[2*MP_CRYPTO_SLH_N];
			if (((idx[i] >> j) & 1) == 0) {
				treeidx = treeidx / 2;
				adrs_set_treeindex(adrs, treeidx);
				memcpy(msg, node[0], MP_CRYPTO_SLH_N);
				memcpy(msg + MP_CRYPTO_SLH_N, auth + j*MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N);
			} else {
				treeidx = (treeidx - 1) / 2;
				adrs_set_treeindex(adrs, treeidx);
				memcpy(msg, auth + j*MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N);
				memcpy(msg + MP_CRYPTO_SLH_N, node[0], MP_CRYPTO_SLH_N);
			}
			slh_thash(node[1], msg, 2*MP_CRYPTO_SLH_N, pkseed, adrs);
			memcpy(node[0], node[1], MP_CRYPTO_SLH_N);
		}
		memcpy(roots + i*MP_CRYPTO_SLH_N, node[0], MP_CRYPTO_SLH_N);
	}
	mp_crypto_slh_adrs_t p = *adrs;
	adrs_set_type_clear(&p, MP_CRYPTO_SLH_ADRS_FORS_ROOTS);
	adrs_set_keypair(&p, adrs_get_keypair(adrs));
	slh_thash(pk, roots, MP_CRYPTO_SLH_K * MP_CRYPTO_SLH_N, pkseed, &p);
}

/* ---- SLH-DSA top level ------------------------------------------------- */

/* message-digest + index split (shared by sign and verify) */
static void slh_split_digest(uint8_t *md, uint64_t *idx_tree, uint32_t *idx_leaf,
		const uint8_t digest[MP_CRYPTO_SLH_M]) {
	memcpy(md, digest, 21);
	const uint8_t *tt = digest + 21;
	const uint8_t *tl = digest + 21 + 7;
	uint64_t tr = ((uint64_t)tt[0]<<48)|((uint64_t)tt[1]<<40)|((uint64_t)tt[2]<<32)|
	             ((uint64_t)tt[3]<<24)|((uint64_t)tt[4]<<16)|((uint64_t)tt[5]<<8)|tt[6];
	/* FIPS 205: the integer modulo 2^(h-h'), the low bits. */
	tr &= ((uint64_t)1 << (MP_CRYPTO_SLH_H - MP_CRYPTO_SLH_HP)) - 1;
	*idx_tree = tr;
	uint32_t lf = ((uint32_t)tl[0] << 8) | tl[1];
	lf &= (1u << MP_CRYPTO_SLH_HP) - 1;
	*idx_leaf = lf;
}

#ifdef MP_CRYPTO_SCA
#undef _slh_rng
#undef _slh_skseed
#undef _slh_skprf
#undef _slh_sca
#if MP_CRYPTO_SCA_HASHSIG
#undef _slh_w0
#undef _slh_w1
#endif
#endif

mp_ret_t mp_crypto_slh_keypair(const void *seedv, unsigned int seedlen, void *privv, void *pubv) {
	unsigned int slot;
	mp_crypto_lock_t key;

	if (seedlen < 48)
		return FALSE;
	const uint8_t *seed = seedv;
	(void)_slh_take(&slot, &key);
#ifdef MP_CRYPTO_SCA
	if(_slh_sca_open(seed, NULL) != TRUE) {
		_slh_give(slot, key);
		return FALSE;
	}
#endif
	uint8_t *sk = privv;
	uint8_t *pk = pubv;
	const uint8_t *skseed = sk;
	const uint8_t *pkseed = sk + 2*MP_CRYPTO_SLH_N;
	uint8_t *pkroot = sk + 3*MP_CRYPTO_SLH_N;
	memcpy(sk, seed, 48);
	memcpy(pk, seed + 2*MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N); /* PK.seed */
	mp_ct_public_mem(pk, MP_CRYPTO_SLH_N);
	mp_crypto_slh_adrs_t adrs;
	adrs_zero(&adrs);
	adrs_set_layer(&adrs, MP_CRYPTO_SLH_D - 1);
	slh_xmss_node(pkroot, 0, MP_CRYPTO_SLH_HP, skseed, pkseed, &adrs);
	mp_ct_public_mem(pkroot, MP_CRYPTO_SLH_N);
	memcpy(pk + MP_CRYPTO_SLH_N, pkroot, MP_CRYPTO_SLH_N);
	mp_ct_public_mem(pk + MP_CRYPTO_SLH_N, MP_CRYPTO_SLH_N);
#ifdef MP_CRYPTO_SCA
	_slh_sca_close();
#endif
	_slh_give(slot, key);
	return TRUE;
}

unsigned int mp_crypto_slh_sign(const void *privv, const void *msgv, unsigned int mlen, uint8_t *sig) {
	const uint8_t *sk = privv;
	const uint8_t *m = msgv;
	const uint8_t *skseed = sk;
	const uint8_t *skprf = sk + MP_CRYPTO_SLH_N;
	const uint8_t *pkseed = sk + 2*MP_CRYPTO_SLH_N;
	const uint8_t *pkroot = sk + 3*MP_CRYPTO_SLH_N;
	uint8_t *R = sig;
	uint8_t opt[MP_CRYPTO_SLH_N];
	unsigned int slot;
	mp_crypto_lock_t key;

	(void)_slh_take(&slot, &key);
#ifdef MP_CRYPTO_SCA
	if(_slh_sca_open(skseed, skprf) != TRUE) {
		_slh_give(slot, key);
		return(0);
	}
#endif
	/* FIPS 205: opt_rand is PK.seed when deterministic, fresh bytes when hedged. */
#ifdef MP_CRYPTO_SLH_DETERMINISTIC
	memcpy(opt, pkseed, MP_CRYPTO_SLH_N);
#else
	if(mp_crypto_rng_bytes(opt, MP_CRYPTO_SLH_N) != TRUE)
		memcpy(opt, pkseed, MP_CRYPTO_SLH_N);
#endif
	slh_prf_msg(R, skprf, opt, m, mlen);
	mp_crypto_wipe(opt, sizeof(opt));
	uint8_t digest[MP_CRYPTO_SLH_M];
	slh_h_msg(digest, R, pkseed, pkroot, m, mlen);
	uint8_t md[21];
	uint32_t idx_leaf;
	uint64_t idx_tree;
	slh_split_digest(md, &idx_tree, &idx_leaf, digest);
	uint8_t *sig_fors = sig + MP_CRYPTO_SLH_N;
	uint8_t *sig_ht = sig_fors + MP_CRYPTO_SLH_K*(MP_CRYPTO_SLH_A+1)*MP_CRYPTO_SLH_N;
	mp_crypto_slh_adrs_t adrs;
	adrs_zero(&adrs);
	adrs_set_layer(&adrs, 0);
	adrs_set_tree(&adrs, idx_tree);
	adrs_set_type_clear(&adrs, MP_CRYPTO_SLH_ADRS_FORS_TREE);
	adrs_set_keypair(&adrs, idx_leaf);
	slh_fors_sign(sig_fors, md, skseed, pkseed, &adrs);
	uint8_t pk_fors[MP_CRYPTO_SLH_N];
	slh_fors_pkFromSig(pk_fors, sig_fors, md, pkseed, &adrs);
	slh_ht_sign(sig_ht, pk_fors, skseed, pkseed, idx_tree, idx_leaf);
#ifdef MP_CRYPTO_SCA
	_slh_sca_close();
#endif
	_slh_give(slot, key);
	return MP_CRYPTO_SLH_SIG_SIZE;
}

/* Published bytes only: no workspace, so this does not take a slot. */
mp_bool_t mp_crypto_slh_verify(const void *pubv, const void *msgv, unsigned int mlen,
		const void *sigv, unsigned int siglen) {
	if (siglen != MP_CRYPTO_SLH_SIG_SIZE)
		return NO;
	const uint8_t *pk = pubv;
	const uint8_t *m = msgv;
	const uint8_t *sig = sigv;
	const uint8_t *pkseed = pk;
	const uint8_t *pkroot = pk + MP_CRYPTO_SLH_N;
	const uint8_t *R = sig;
	const uint8_t *sig_fors = sig + MP_CRYPTO_SLH_N;
	const uint8_t *sig_ht = sig_fors + MP_CRYPTO_SLH_K*(MP_CRYPTO_SLH_A+1)*MP_CRYPTO_SLH_N;
	uint8_t digest[MP_CRYPTO_SLH_M];
	slh_h_msg(digest, R, pkseed, pkroot, m, mlen);
	uint8_t md[21];
	uint32_t idx_leaf;
	uint64_t idx_tree;
	slh_split_digest(md, &idx_tree, &idx_leaf, digest);
	mp_crypto_slh_adrs_t adrs;
	adrs_zero(&adrs);
	adrs_set_layer(&adrs, 0);
	adrs_set_tree(&adrs, idx_tree);
	adrs_set_type_clear(&adrs, MP_CRYPTO_SLH_ADRS_FORS_TREE);
	adrs_set_keypair(&adrs, idx_leaf);
	uint8_t pk_fors[MP_CRYPTO_SLH_N];
	slh_fors_pkFromSig(pk_fors, sig_fors, md, pkseed, &adrs);
	return slh_ht_verify(pk_fors, sig_ht, pkseed, pkroot, idx_tree, idx_leaf) ? YES : NO;
}

/**
 * @brief Sign with a fuse slot
 *
 * A series that declares an SLH-DSA accelerator provides mp_arch_slh_sign_fuse().
 * wrapped is the blob that arch defines.
 *
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_SLH
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig MP_CRYPTO_SLH_SIG_SIZE bytes
 * @return The signature size, or 0 when this series has no such accelerator
 */
unsigned int mp_crypto_slh_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	struct _slh_ws *ws;
	unsigned int slot;
	mp_crypto_lock_t key;
	unsigned int n;

	ws = _slh_take(&slot, &key);
	n = 0;
	if(!sig || (len && !msg)) {
		_slh_give(slot, key);
		return(0);
	}
#ifdef MP_ARCH_SLH
#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_SLH) != YES) {
		_slh_give(slot, key);
		return(0);
	}
#endif
	n = mp_arch_slh_sign_fuse(fuse, wrapped, wrappedlen, msg, len, sig);
	if(!n && ws->fuse_said == NO) {
		mp_printk("SLH-DSA: the accelerator refused the fuse");
		ws->fuse_said = YES;
	}
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(ws->fuse_said == NO) {
		mp_printk("SLH-DSA: this build has no fuse");
		ws->fuse_said = YES;
	}
#endif
	_slh_give(slot, key);
	return(n);
}

/**@}*/

#endif /* SUPPORT_COMMON_CRYPTO_SIGN_SLH */
