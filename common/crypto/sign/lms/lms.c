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
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include <mp.h>

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_LMS

#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonLms LMS

@ingroup mpCommon

@brief Stateful hash-based signatures, RFC 8554, LMS_SHA256_M32_H5

The stored private key is the 16-byte identifier I, a 32-byte seed and q.
Key generation takes 32 or 48 bytes. 48 or more stores the first 32 as
SEED and the next 16 as I. 32 to 47 stores the first 32 as SEED and sets
I to the first 16 bytes of SHA-256(SEED || u16str(0xffff) || u8(0xff)).
That preimage is 35 bytes, which neither x[i] nor C uses, so the published
I does not reveal SEED. x[i] and C are SHA-256 of I, q and SEED, so the
Merkle tree is rebuilt on demand. C is SHA-256(I || u32str(q) ||
u16str(0xfffd) || u8(0xff) || SEED). The public key is the root and the
signature is q, the LM-OTS signature and the authentication path.

Each leaf q is used at most once. Sign reserves that leaf under a pool of
one slot, releases it, and calls persist before it writes a signature.
Two signatures never observe the same q, including two of one key whose
workspaces then run at once. persist stores the new q in non-volatile
storage and does not run under either pool. load, when set, must read
that q back first. When the read-back is below the highest q reserved for
the key, another signer wrote an older q after ours; sign writes the
highest one again, a bounded number of times. NULL or FALSE wipes the
signature and leaves q advanced, so a write that landed cannot be reused. A power loss after
persist returns and before the signature is published wastes that leaf.
q >= 2^h stays exhausted. Key generation, the signature and verification
each take one workspace (MP_CRYPTO_LMS_SLOTS) and wait when all are held.

The seed and the LM-OTS private elements only enter SHA-256. Chain lengths
come from the message hash and C, which travel in the signature. q is
published in the signature. The page only verifies: it has no store for q.

With MP_CRYPTO_SCA, SEED is Boolean shares for that operation. A 32-byte
keygen seed derives I on the masked SHA-256 and opens it, because the
public key carries I. The hashes that derive x[i] and C run on that same
hash, and SEED does not enter plain SHA-256. MP_CRYPTO_SCA_HASHSIG keeps
the Winternitz steps below the revealed position on that hash. Otherwise
the chain and the Merkle tree stay on plain SHA-256.

@{
*/

#define D_PBLC 0x8080
#define D_MESG 0x8181
#define D_LEAF 0x8282
#define D_INTR 0x8383

/* One keygen, signature or verification. The mask generator belongs to
 * that operation. */
struct _lms_ws {
	uint8_t ch[MP_CRYPTO_LMS_N];
	uint8_t y[MP_CRYPTO_LMS_N * MP_CRYPTO_LMS_P];
	uint8_t Q[MP_CRYPTO_LMS_N + 2];
	uint8_t cur[MP_CRYPTO_LMS_LEAVES][MP_CRYPTO_LMS_M];
	uint8_t nxt[MP_CRYPTO_LMS_LEAVES / 2][MP_CRYPTO_LMS_M];
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t sca_rng;
	uint8_t sca_I[2][16];
	uint8_t sca_seed[2][32];
	unsigned int sca;
#endif
};

static struct _lms_ws _lms_ws[MP_CRYPTO_LMS_SLOTS];
MP_CRYPTO_POOL(_lms_pool, MP_CRYPTO_LMS_SLOTS);

/* Read of q, store of q+1, copy of the snapshot. One slot: two
 * signatures cannot take the same leaf. Released before persist and
 * before a workspace, so different keys (and one key, on distinct
 * leaves) sign at once. Never taken while a workspace is held. */
MP_CRYPTO_POOL(_lms_q_pool, 1);

/* persist calls of one signature before it gives up and burns its leaf.
 * Each retry follows a lower q that another signer wrote after ours. */
#define _LMS_PERSIST_TRIES 4

static void _u32(uint8_t *o, uint32_t v) {
	o[0] = (uint8_t)(v >> 24);
	o[1] = (uint8_t)(v >> 16);
	o[2] = (uint8_t)(v >> 8);
	o[3] = (uint8_t)v;
}

static void _u16(uint8_t *o, uint16_t v) {
	o[0] = (uint8_t)(v >> 8);
	o[1] = (uint8_t)v;
}

#ifdef MP_CRYPTO_SCA
/* Shares live in the workspace. The stored key stays I || seed || q. */

static void _sca_share(struct _lms_ws *ws, uint8_t *a, uint8_t *b, const uint8_t *sec, unsigned int n) {
	unsigned int i;

	mp_crypto_mask_fill(&ws->sca_rng, b, n);
	for(i = 0; i < n; i++) {
		uint32_t m = b[i];

		a[i] = (uint8_t)mp_ct_barrier((uint32_t)sec[i] ^ m);
		b[i] = (uint8_t)mp_ct_barrier(m);
	}
}

static void _sca_refresh(struct _lms_ws *ws, uint8_t *a, uint8_t *b, unsigned int n) {
	unsigned int off;

	for(off = 0; off < n; off += 4) {
		uint32_t w[2];

		memcpy(&w[0], a + off, 4);
		memcpy(&w[1], b + off, 4);
		mp_crypto_mask_refresh(&ws->sca_rng, w);
		MP_CRYPTO_MASK_PROBE(w[0]);
		memcpy(a + off, &w[0], 4);
		memcpy(b + off, &w[1], 4);
	}
}

static void _sca_probe(const uint8_t *p, unsigned int n) {
	unsigned int off;

	for(off = 0; off + 4 <= n; off += 4) {
		uint32_t w;

		memcpy(&w, p + off, 4);
		MP_CRYPTO_MASK_PROBE(w);
		(void)w;
	}
}

static void _sca_end(struct _lms_ws *ws) {
	ws->sca = 0;
	mp_crypto_wipe(ws->sca_I, sizeof(ws->sca_I));
	mp_crypto_wipe(ws->sca_seed, sizeof(ws->sca_seed));
	mp_crypto_mask_stop(&ws->sca_rng);
}

/* SEED first. I is public and is shared only after the caller has it. */
static mp_ret_t _sca_seed_on(struct _lms_ws *ws, const uint8_t seed[32]) {
	if(mp_crypto_mask_start(&ws->sca_rng) != TRUE)
		return(FALSE);
	_sca_share(ws, ws->sca_seed[0], ws->sca_seed[1], seed, 32);
	ws->sca = 1;
	return(TRUE);
}

static void _sca_I_on(struct _lms_ws *ws, const uint8_t I[16]) {
	_sca_share(ws, ws->sca_I[0], ws->sca_I[1], I, 16);
}

static mp_ret_t _sca_begin(struct _lms_ws *ws, const uint8_t I[16], const uint8_t seed[32]) {
	if(_sca_seed_on(ws, seed) != TRUE)
		return(FALSE);
	_sca_I_on(ws, I);
	return(TRUE);
}

static void _sca_recombine(uint8_t *dst, const uint8_t *a, const uint8_t *b, unsigned int n) {
	unsigned int i;

	_sca_probe(a, n);
	for(i = 0; i < n; i++)
		dst[i] = (uint8_t)(a[i] ^ b[i]);
}

/* I || pre || SEED, as two shares. prelen is at most 8. */
static void _sca_seed_hash_shares(struct _lms_ws *ws, uint8_t out0[32], uint8_t out1[32], const uint8_t *pre, unsigned int prelen) {
	uint8_t m0[16 + 8 + 32], m1[16 + 8 + 32];
	mp_crypto_mask_sha256_t ctx;
	unsigned int i, n;

	if(!ws->sca) {
		mp_crypto_wipe(out0, 32);
		mp_crypto_wipe(out1, 32);
		return;
	}
	_sca_refresh(ws, ws->sca_I[0], ws->sca_I[1], 16);
	_sca_refresh(ws, ws->sca_seed[0], ws->sca_seed[1], 32);
	memcpy(m0, ws->sca_I[0], 16);
	memcpy(m1, ws->sca_I[1], 16);
	mp_crypto_mask_fill(&ws->sca_rng, m1 + 16, prelen);
	for(i = 0; i < prelen; i++)
		m0[16 + i] = (uint8_t)mp_ct_barrier((uint32_t)pre[i] ^ m1[16 + i]);
	memcpy(m0 + 16 + prelen, ws->sca_seed[0], 32);
	memcpy(m1 + 16 + prelen, ws->sca_seed[1], 32);
	n = 16 + prelen + 32;
	mp_crypto_mask_sha256_init(&ctx);
	mp_crypto_mask_sha256_update(&ctx, &ws->sca_rng, m0, m1, n);
	mp_crypto_mask_sha256_final(&ctx, &ws->sca_rng, out0, out1);
	_sca_probe(out0, 32);
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(&ctx, sizeof(ctx));
}

/* SHA-256(SEED || suf) on the SEED shares. suflen is at most 8.
 * I is not an input. SEED stays shared. */
static void _sca_seed_suffix_shares(struct _lms_ws *ws, uint8_t out0[32], uint8_t out1[32], const uint8_t *suf, unsigned int suflen) {
	uint8_t m0[32 + 8], m1[32 + 8];
	mp_crypto_mask_sha256_t ctx;
	unsigned int i, n;

	if(!ws->sca) {
		mp_crypto_wipe(out0, 32);
		mp_crypto_wipe(out1, 32);
		return;
	}
	_sca_refresh(ws, ws->sca_seed[0], ws->sca_seed[1], 32);
	memcpy(m0, ws->sca_seed[0], 32);
	memcpy(m1, ws->sca_seed[1], 32);
	mp_crypto_mask_fill(&ws->sca_rng, m1 + 32, suflen);
	for(i = 0; i < suflen; i++)
		m0[32 + i] = (uint8_t)mp_ct_barrier((uint32_t)suf[i] ^ m1[32 + i]);
	n = 32 + suflen;
	mp_crypto_mask_sha256_init(&ctx);
	mp_crypto_mask_sha256_update(&ctx, &ws->sca_rng, m0, m1, n);
	mp_crypto_mask_sha256_final(&ctx, &ws->sca_rng, out0, out1);
	_sca_probe(out0, 32);
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
	mp_crypto_wipe(&ctx, sizeof(ctx));
}

/* First 16 bytes of SHA-256(SEED || u16str(0xffff) || u8(0xff)).
 * The other 16 bytes of the digest are not opened. I is public. */
static void _sca_I_from_seed(struct _lms_ws *ws, uint8_t I[16]) {
	uint8_t suf[3];
	uint8_t a[32], b[32];

	_u16(suf, 0xffff);
	suf[2] = 0xff;
	_sca_seed_suffix_shares(ws, a, b, suf, 3);
	_sca_recombine(I, a, b, 16);
	mp_ct_public_mem(I, 16);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(suf, sizeof(suf));
}

/* Recombines. The caller marks the bytes public when they are published. */
static void _sca_seed_hash(struct _lms_ws *ws, uint8_t out[32], const uint8_t *pre, unsigned int prelen) {
	uint8_t a[32], b[32];

	_sca_seed_hash_shares(ws, a, b, pre, prelen);
	_sca_recombine(out, a, b, 32);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

#if MP_CRYPTO_SCA_HASHSIG
/* count steps of H(I || q || i || j || tmp) on shares. count is public.
 * I, q, i and j are public. tmp starts as the shared x[i]. */
static void _chain_m(struct _lms_ws *ws, uint8_t out0[32], uint8_t out1[32], const uint8_t *in0, const uint8_t *in1,
		unsigned int start, unsigned int count, const uint8_t I[16], uint32_t q, unsigned int i) {
	uint8_t c0[32], c1[32], n0[32], n1[32];
	uint8_t pre[23], p0[23], p1[23];
	uint8_t m0[55], m1[55];
	mp_crypto_mask_sha256_t ctx;
	unsigned int k, t;

	memcpy(c0, in0, 32);
	memcpy(c1, in1, 32);
	memcpy(pre, I, 16);
	_u32(pre + 16, q);
	_u16(pre + 20, (uint16_t)i);
	for(k = 0; k < count; k++) {
		pre[22] = (uint8_t)(start + k);
		mp_crypto_mask_fill(&ws->sca_rng, p1, 23);
		for(t = 0; t < 23; t++)
			p0[t] = (uint8_t)mp_ct_barrier((uint32_t)pre[t] ^ p1[t]);
		_sca_refresh(ws, c0, c1, 32);
		memcpy(m0, p0, 23);
		memcpy(m1, p1, 23);
		memcpy(m0 + 23, c0, 32);
		memcpy(m1 + 23, c1, 32);
		mp_crypto_mask_sha256_init(&ctx);
		mp_crypto_mask_sha256_update(&ctx, &ws->sca_rng, m0, m1, 55);
		mp_crypto_mask_sha256_final(&ctx, &ws->sca_rng, n0, n1);
		_sca_probe(n0, 32);
		memcpy(c0, n0, 32);
		memcpy(c1, n1, 32);
		mp_crypto_wipe(&ctx, sizeof(ctx));
	}
	memcpy(out0, c0, 32);
	memcpy(out1, c1, 32);
	mp_crypto_wipe(c0, sizeof(c0));
	mp_crypto_wipe(c1, sizeof(c1));
	mp_crypto_wipe(n0, sizeof(n0));
	mp_crypto_wipe(n1, sizeof(n1));
	mp_crypto_wipe(pre, sizeof(pre));
	mp_crypto_wipe(p0, sizeof(p0));
	mp_crypto_wipe(p1, sizeof(p1));
	mp_crypto_wipe(m0, sizeof(m0));
	mp_crypto_wipe(m1, sizeof(m1));
}
#endif
#endif

#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
/* x[i] stays shared. The caller chains it before recombining. */
static void _lmots_x_shares(struct _lms_ws *ws, uint8_t out0[32], uint8_t out1[32], uint32_t q, unsigned int i) {
	uint8_t pre[7];

	_u32(pre, q);
	_u16(pre + 4, (uint16_t)i);
	pre[6] = 0xff;
	_sca_seed_hash_shares(ws, out0, out1, pre, 7);
	mp_crypto_wipe(pre, sizeof(pre));
}
#endif

/* x[i] for leaf q, chain i, from the seed (RFC 8554 Appendix A style).
 * With MP_CRYPTO_SCA_HASHSIG the chain uses _lmots_x_shares instead. */
#if !defined(MP_CRYPTO_SCA) || !MP_CRYPTO_SCA_HASHSIG
static void _lmots_x(struct _lms_ws *ws, uint8_t out[MP_CRYPTO_LMS_N], const uint8_t I[16], uint32_t q, unsigned int i, const uint8_t seed[32]) {
#ifdef MP_CRYPTO_SCA
	uint8_t pre[7];

	(void)I;
	(void)seed;
	_u32(pre, q);
	_u16(pre + 4, (uint16_t)i);
	pre[6] = 0xff;
	_sca_seed_hash(ws, out, pre, 7);
#else
	uint8_t q4[4], i2[2], one[1];
	mp_crypto_sha256_t ctx;

	(void)ws;
	_u32(q4, q);
	_u16(i2, (uint16_t)i);
	one[0] = 0xff;
	mp_crypto_sha256_init(&ctx);
	mp_crypto_sha256_update(&ctx, I, 16);
	mp_crypto_sha256_update(&ctx, q4, 4);
	mp_crypto_sha256_update(&ctx, i2, 2);
	mp_crypto_sha256_update(&ctx, one, 1);
	mp_crypto_sha256_update(&ctx, seed, 32);
	mp_crypto_sha256_final(&ctx, out);
	mp_crypto_wipe(&ctx, sizeof(ctx));
#endif
}
#endif

/* C = SHA-256(I || u32str(q) || u16str(0xfffd) || u8(0xff) || SEED).
 * 0xfffd is the randomizer index, then the same 0xff byte as x[i]. */
static void _lmots_c(struct _lms_ws *ws, uint8_t out[MP_CRYPTO_LMS_N], const uint8_t I[16], uint32_t q, const uint8_t seed[32]) {
#ifdef MP_CRYPTO_SCA
	uint8_t pre[7];

	(void)I;
	(void)seed;
	_u32(pre, q);
	_u16(pre + 4, 0xfffd);
	pre[6] = 0xff;
	_sca_seed_hash(ws, out, pre, 7);
#else
	uint8_t q4[4], tag[2], one[1];
	mp_crypto_sha256_t ctx;

	(void)ws;
	_u32(q4, q);
	_u16(tag, 0xfffd);
	one[0] = 0xff;
	mp_crypto_sha256_init(&ctx);
	mp_crypto_sha256_update(&ctx, I, 16);
	mp_crypto_sha256_update(&ctx, q4, 4);
	mp_crypto_sha256_update(&ctx, tag, 2);
	mp_crypto_sha256_update(&ctx, one, 1);
	mp_crypto_sha256_update(&ctx, seed, 32);
	mp_crypto_sha256_final(&ctx, out);
	mp_crypto_wipe(&ctx, sizeof(ctx));
#endif
	/* C is the randomizer field of the signature. */
	mp_ct_public_mem(out, MP_CRYPTO_LMS_N);
}

/* out = chain(in, start, count): count rounds of the Winternitz hash */
static void _chain(struct _lms_ws *ws, uint8_t out[MP_CRYPTO_LMS_N], const uint8_t in[MP_CRYPTO_LMS_N], unsigned int start, unsigned int count, const uint8_t I[16], uint32_t q, unsigned int i) {
	uint8_t q4[4], i2[2], j1[1];
	unsigned int k;
	mp_crypto_sha256_t ctx;

	memcpy(ws->ch, in, MP_CRYPTO_LMS_N);
	_u32(q4, q);
	_u16(i2, (uint16_t)i);
	for(k = 0; k < count; k++) {
		j1[0] = (uint8_t)(start + k);
		mp_crypto_sha256_init(&ctx);
		mp_crypto_sha256_update(&ctx, I, 16);
		mp_crypto_sha256_update(&ctx, q4, 4);
		mp_crypto_sha256_update(&ctx, i2, 2);
		mp_crypto_sha256_update(&ctx, j1, 1);
		mp_crypto_sha256_update(&ctx, ws->ch, MP_CRYPTO_LMS_N);
		mp_crypto_sha256_final(&ctx, ws->ch);
		mp_crypto_wipe(&ctx, sizeof(ctx));
	}
	memcpy(out, ws->ch, MP_CRYPTO_LMS_N);
	mp_crypto_wipe(ws->ch, sizeof(ws->ch));
}

/* Q = H(I || u32str(q) || u16str(D_MESG) || C || message); Q holds Q||Cksm */
static void _msg_hash(struct _lms_ws *ws, const uint8_t I[16], uint32_t q, const uint8_t C[MP_CRYPTO_LMS_N], const void *msg, unsigned int len) {
	uint8_t q4[4], d[2];
	mp_crypto_sha256_t ctx;

	_u32(q4, q);
	_u16(d, D_MESG);
	mp_crypto_sha256_init(&ctx);
	mp_crypto_sha256_update(&ctx, I, 16);
	mp_crypto_sha256_update(&ctx, q4, 4);
	mp_crypto_sha256_update(&ctx, d, 2);
	mp_crypto_sha256_update(&ctx, C, MP_CRYPTO_LMS_N);
	if(len)
		mp_crypto_sha256_update(&ctx, msg, len);
	mp_crypto_sha256_final(&ctx, ws->Q);
	mp_crypto_wipe(&ctx, sizeof(ctx));
}

/* checksum: sum of (255 - byte) over Q, big-endian into Q[32..33] */
static void _cksm(struct _lms_ws *ws) {
	unsigned int i;
	uint32_t sum = 0;

	for(i = 0; i < MP_CRYPTO_LMS_N; i++)
		sum += 0xff - ws->Q[i];
	ws->Q[MP_CRYPTO_LMS_N] = (uint8_t)(sum >> 8);
	ws->Q[MP_CRYPTO_LMS_N + 1] = (uint8_t)sum;
}

/* K = H(I || u32str(q) || u16str(D_PBLC) || y[0]..y[p-1]); y held in the workspace */
static void _pblc(struct _lms_ws *ws, uint8_t out[MP_CRYPTO_LMS_N], const uint8_t I[16], uint32_t q) {
	uint8_t q4[4], d[2];
	mp_crypto_sha256_t ctx;

	_u32(q4, q);
	_u16(d, D_PBLC);
	mp_crypto_sha256_init(&ctx);
	mp_crypto_sha256_update(&ctx, I, 16);
	mp_crypto_sha256_update(&ctx, q4, 4);
	mp_crypto_sha256_update(&ctx, d, 2);
	mp_crypto_sha256_update(&ctx, ws->y, MP_CRYPTO_LMS_N * MP_CRYPTO_LMS_P);
	mp_crypto_sha256_final(&ctx, out);
}

static void _leaf(uint8_t out[MP_CRYPTO_LMS_M], const uint8_t I[16], uint32_t r, const uint8_t K[MP_CRYPTO_LMS_N]) {
	uint8_t r4[4], d[2];
	mp_crypto_sha256_t ctx;

	_u32(r4, r);
	_u16(d, D_LEAF);
	mp_crypto_sha256_init(&ctx);
	mp_crypto_sha256_update(&ctx, I, 16);
	mp_crypto_sha256_update(&ctx, r4, 4);
	mp_crypto_sha256_update(&ctx, d, 2);
	mp_crypto_sha256_update(&ctx, K, MP_CRYPTO_LMS_N);
	mp_crypto_sha256_final(&ctx, out);
}

static void _intr(uint8_t out[MP_CRYPTO_LMS_M], const uint8_t I[16], uint32_t r, const uint8_t a[MP_CRYPTO_LMS_M], const uint8_t b[MP_CRYPTO_LMS_M]) {
	uint8_t r4[4], d[2];
	mp_crypto_sha256_t ctx;

	_u32(r4, r);
	_u16(d, D_INTR);
	mp_crypto_sha256_init(&ctx);
	mp_crypto_sha256_update(&ctx, I, 16);
	mp_crypto_sha256_update(&ctx, r4, 4);
	mp_crypto_sha256_update(&ctx, d, 2);
	mp_crypto_sha256_update(&ctx, a, MP_CRYPTO_LMS_M);
	mp_crypto_sha256_update(&ctx, b, MP_CRYPTO_LMS_M);
	mp_crypto_sha256_final(&ctx, out);
}

/* LMOTS public key K for leaf q: chain every x[i] 255 times, then D_PBLC */
static void _lmots_pub(struct _lms_ws *ws, uint8_t K[MP_CRYPTO_LMS_N], const uint8_t I[16], uint32_t q, const uint8_t seed[32]) {
	uint8_t x[MP_CRYPTO_LMS_N];
	unsigned int i;

	for(i = 0; i < MP_CRYPTO_LMS_P; i++) {
#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
		uint8_t x0[32], x1[32], y0[32], y1[32];

		(void)seed;
		_lmots_x_shares(ws, x0, x1, q, i);
		/* 255 steps: the chain end is not a signature byte. It is opened
		 * here so D_PBLC and the Merkle tree stay on plain SHA-256. */
		_chain_m(ws, y0, y1, x0, x1, 0, 0xff, I, q, i);
		_sca_recombine(ws->y + i * MP_CRYPTO_LMS_N, y0, y1, 32);
		mp_crypto_wipe(x0, sizeof(x0));
		mp_crypto_wipe(x1, sizeof(x1));
		mp_crypto_wipe(y0, sizeof(y0));
		mp_crypto_wipe(y1, sizeof(y1));
#else
		_lmots_x(ws, x, I, q, i, seed);
		_chain(ws, ws->y + i * MP_CRYPTO_LMS_N, x, 0, 0xff, I, q, i);
#endif
		mp_crypto_wipe(x, sizeof(x));
	}
	_pblc(ws, K, I, q);
}

static void _wipe(struct _lms_ws *ws) {
	mp_crypto_wipe(ws->ch, sizeof(ws->ch));
	mp_crypto_wipe(ws->y, sizeof(ws->y));
	mp_crypto_wipe(ws->Q, sizeof(ws->Q));
	mp_crypto_wipe(ws->cur, sizeof(ws->cur));
	mp_crypto_wipe(ws->nxt, sizeof(ws->nxt));
}

/* I from a 32-byte SEED. Under MP_CRYPTO_SCA, SEED is already shared
 * and the hash does not read the plaintext. */
static void _lms_I_derive(struct _lms_ws *ws, uint8_t I[16], const uint8_t seed[32]) {
#ifdef MP_CRYPTO_SCA
	(void)seed;
	_sca_I_from_seed(ws, I);
#else
	uint8_t suf[3];
	uint8_t dig[32];
	mp_crypto_sha256_t ctx;

	(void)ws;
	_u16(suf, 0xffff);
	suf[2] = 0xff;
	mp_crypto_sha256_init(&ctx);
	mp_crypto_sha256_update(&ctx, seed, 32);
	mp_crypto_sha256_update(&ctx, suf, 3);
	mp_crypto_sha256_final(&ctx, dig);
	memcpy(I, dig, 16);
	mp_crypto_wipe(&ctx, sizeof(ctx));
	mp_crypto_wipe(dig, sizeof(dig));
	mp_crypto_wipe(suf, sizeof(suf));
#endif
}

static mp_ret_t _lms_keypair_locked(struct _lms_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lms_priv_t *sk = priv;
	const uint8_t *s = seed;
	uint8_t *pk = pub;
	uint8_t K[MP_CRYPTO_LMS_N];
	unsigned int q, level, n, k;
	uint32_t r;

	if(!seed || !priv || !pub || seedlen < 32)
		return(FALSE);
#ifdef MP_CRYPTO_SCA
	/* Share SEED before I exists, so the 32-byte derivation stays masked. */
	if(_sca_seed_on(ws, s) != TRUE)
		return(FALSE);
#endif
	memcpy(sk->seed, s, 32);
	if(seedlen >= 48)
		memcpy(sk->I, s + 32, 16);
	else
		_lms_I_derive(ws, sk->I, sk->seed);
	mp_ct_public_mem(sk->I, 16);
#ifdef MP_CRYPTO_SCA
	_sca_I_on(ws, sk->I);
#endif
	sk->q = 0;
	sk->persist = NULL;
	sk->load = NULL;
	sk->user = NULL;
	for(q = 0; q < MP_CRYPTO_LMS_LEAVES; q++) {
		_lmots_pub(ws, K, sk->I, q, sk->seed);
		_leaf(ws->cur[q], sk->I, (uint32_t)MP_CRYPTO_LMS_LEAVES + q, K);
	}
	n = MP_CRYPTO_LMS_LEAVES;
	level = 0;
	while(n > 1) {
		for(k = 0; k < n / 2; k++) {
			r = (1u << (MP_CRYPTO_LMS_H - level - 1)) + k;
			_intr(ws->nxt[k], sk->I, r, ws->cur[2 * k], ws->cur[2 * k + 1]);
		}
		memcpy(ws->cur, ws->nxt, (n / 2) * MP_CRYPTO_LMS_M);
		n /= 2;
		level++;
	}
	_u32(pk, MP_CRYPTO_LMS_TYPE);
	_u32(pk + 4, MP_CRYPTO_LMS_OTS_TYPE);
	memcpy(pk + 8, sk->I, 16);
	mp_ct_public_mem(pk + 8, 16);
	memcpy(pk + 24, ws->cur[0], MP_CRYPTO_LMS_M);
	mp_ct_public_mem(pk + 24, MP_CRYPTO_LMS_M);
	_wipe(ws);
	mp_crypto_wipe(K, sizeof(K));
#ifdef MP_CRYPTO_SCA
	_sca_end(ws);
#endif
	return(TRUE);
}


mp_ret_t mp_crypto_lms_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_ret_t ret;

	key = mp_crypto_pool_take(&_lms_pool, &slot);
	ret = _lms_keypair_locked(&_lms_ws[slot], seed, seedlen, priv, pub);
	mp_crypto_pool_give(&_lms_pool, slot, key);
	return(ret);
}

static unsigned int _lms_sign_fail(uint8_t *sig) {
	if(sig)
		mp_crypto_wipe(sig, MP_CRYPTO_LMS_SIG);
	return(0);
}

/* q is the reserved leaf. sk is the snapshot taken with the reservation.
 * The in-memory counter already sits at q+1 and is not touched here. */
static unsigned int _lms_sign_leaf(struct _lms_ws *ws, const mp_crypto_lms_priv_t *sk, uint32_t q, const void *msg, unsigned int len, uint8_t *sig) {
	uint8_t *s;
	uint8_t C[MP_CRYPTO_LMS_N], x[MP_CRYPTO_LMS_N], K[MP_CRYPTO_LMS_N];
	uint32_t node, base;
	unsigned int i, p, cnt, k;
	uint32_t r;

#ifdef MP_CRYPTO_SCA
	if(_sca_begin(ws, sk->I, sk->seed) != TRUE)
		return(_lms_sign_fail(sig));
#endif
	s = sig;
	_u32(s, q);
	_u32(s + 4, MP_CRYPTO_LMS_OTS_TYPE);
	_lmots_c(ws, C, sk->I, q, sk->seed);
	memcpy(s + 8, C, MP_CRYPTO_LMS_N);
	_msg_hash(ws, sk->I, q, C, msg, len);
	_cksm(ws);
	for(i = 0; i < MP_CRYPTO_LMS_P; i++) {
		uint8_t *y = s + 8 + MP_CRYPTO_LMS_N + i * MP_CRYPTO_LMS_N;

#if defined(MP_CRYPTO_SCA) && MP_CRYPTO_SCA_HASHSIG
		uint8_t x0[32], x1[32], y0[32], y1[32];

		_lmots_x_shares(ws, x0, x1, q, i);
		_chain_m(ws, y0, y1, x0, x1, 0, ws->Q[i], sk->I, q, i);
		_sca_recombine(y, y0, y1, 32);
		mp_crypto_wipe(x0, sizeof(x0));
		mp_crypto_wipe(x1, sizeof(x1));
		mp_crypto_wipe(y0, sizeof(y0));
		mp_crypto_wipe(y1, sizeof(y1));
#else
		_lmots_x(ws, x, sk->I, q, i, sk->seed);
		_chain(ws, y, x, 0, ws->Q[i], sk->I, q, i);
#endif
		mp_crypto_wipe(x, sizeof(x));
		/* Revealed chain value, a signature field. */
		mp_ct_public_mem(y, MP_CRYPTO_LMS_N);
	}
	/* authentication path: rebuild each level, take the sibling of the path */
	for(i = 0; i < MP_CRYPTO_LMS_LEAVES; i++) {
		_lmots_pub(ws, K, sk->I, i, sk->seed);
		_leaf(ws->cur[i], sk->I, (uint32_t)MP_CRYPTO_LMS_LEAVES + i, K);
	}
	node = (uint32_t)MP_CRYPTO_LMS_LEAVES + q;
	base = (uint32_t)MP_CRYPTO_LMS_LEAVES;
	cnt = MP_CRYPTO_LMS_LEAVES;
	for(p = 0; p < MP_CRYPTO_LMS_H; p++) {
		k = (unsigned int)(node - base) ^ 1u;
		memcpy(s + 8 + MP_CRYPTO_LMS_N + MP_CRYPTO_LMS_P * MP_CRYPTO_LMS_N + 4 + p * MP_CRYPTO_LMS_M,
			ws->cur[k], MP_CRYPTO_LMS_M);
		mp_ct_public_mem(s + 8 + MP_CRYPTO_LMS_N + MP_CRYPTO_LMS_P * MP_CRYPTO_LMS_N + 4 + p * MP_CRYPTO_LMS_M,
			MP_CRYPTO_LMS_M);
		for(k = 0; k < cnt / 2; k++) {
			r = base / 2 + k;
			_intr(ws->nxt[k], sk->I, r, ws->cur[2 * k], ws->cur[2 * k + 1]);
		}
		memcpy(ws->cur, ws->nxt, (cnt / 2) * MP_CRYPTO_LMS_M);
		cnt /= 2;
		base /= 2;
		node /= 2;
	}
	_u32(s + 8 + MP_CRYPTO_LMS_N + MP_CRYPTO_LMS_P * MP_CRYPTO_LMS_N, MP_CRYPTO_LMS_TYPE);
	_wipe(ws);
	mp_crypto_wipe(C, sizeof(C));
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(K, sizeof(K));
#ifdef MP_CRYPTO_SCA
	_sca_end(ws);
#endif
	return(MP_CRYPTO_LMS_SIG);
}



unsigned int mp_crypto_lms_sign(mp_crypto_lms_priv_t *priv, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_crypto_lms_priv_t snap;
	uint32_t q;
	unsigned int ret = 0;
	unsigned int tries;
	int ready;

	if(!priv || !sig || (!msg && len))
		return(_lms_sign_fail(sig));
	key = mp_crypto_pool_take(&_lms_q_pool, &slot);
	/* Exhausted keys stay exhausted. persist is not called. */
	if(priv->q >= MP_CRYPTO_LMS_LEAVES) {
		mp_crypto_pool_give(&_lms_q_pool, slot, key);
		return(_lms_sign_fail(sig));
	}
#ifdef MP_CRYPTO_SCA
	{
		uint8_t probe[32];
		mp_ret_t ent;

		/* Before the reservation. A failure here must not burn a leaf. */
		ent = mp_crypto_mask_entropy(probe, sizeof(probe));
		mp_crypto_wipe(probe, sizeof(probe));
		if(ent != TRUE) {
			mp_crypto_pool_give(&_lms_q_pool, slot, key);
			return(_lms_sign_fail(sig));
		}
	}
#endif
	q = priv->q;
	priv->q = q + 1;
	snap = *priv;
	mp_crypto_pool_give(&_lms_q_pool, slot, key);
	/* Outside both pools: a flash write must not hold the kernel ceiling.
	 * q stays advanced if persist is missing or fails. Restoring it can
	 * reuse the leaf when the write landed and the return did not.
	 * Another signer of this key can persist a lower q after ours. The
	 * read-back is compared with the highest reserved q and that value is
	 * written again; the last write to land is always checked this way. */
	ready = 0;
	for(tries = 0; tries < _LMS_PERSIST_TRIES; tries++) {
		mp_crypto_lms_priv_t stored;
		uint32_t top;
		int stale;

		if(!snap.persist || snap.persist(&snap, snap.user) != TRUE)
			break;
		if(!snap.load) {
			ready = 1;
			break;
		}
		memset(&stored, 0, sizeof(stored));
		stale = snap.load(&stored, snap.user) != TRUE || stored.q < q + 1;
		key = mp_crypto_pool_take(&_lms_q_pool, &slot);
		top = priv->q;
		mp_crypto_pool_give(&_lms_q_pool, slot, key);
		if(!stale && stored.q >= top)
			ready = 1;
		mp_crypto_wipe(&stored, sizeof(stored));
		if(ready || stale)
			break;
		snap.q = top;
	}
	if(ready) {
		key = mp_crypto_pool_take(&_lms_pool, &slot);
		ret = _lms_sign_leaf(&_lms_ws[slot], &snap, q, msg, len, sig);
		mp_crypto_pool_give(&_lms_pool, slot, key);
	}
	mp_crypto_wipe(&snap, sizeof(snap));
	if(!ret)
		return(_lms_sign_fail(sig));
	return(ret);
}

uint32_t mp_crypto_lms_remaining(const mp_crypto_lms_priv_t *priv) {
	mp_crypto_lock_t key;
	unsigned int slot;
	uint32_t left;

	key = mp_crypto_pool_take(&_lms_q_pool, &slot);
	if(!priv || priv->q >= MP_CRYPTO_LMS_LEAVES)
		left = 0;
	else
		left = (uint32_t)MP_CRYPTO_LMS_LEAVES - priv->q;
	mp_crypto_pool_give(&_lms_q_pool, slot, key);
	return(left);
}

static mp_bool_t _lms_verify_locked(struct _lms_ws *ws, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	const uint8_t *pk = pub;
	const uint8_t *s = sig;
	uint8_t I[16], Kc[MP_CRYPTO_LMS_N], tmp[MP_CRYPTO_LMS_M], T1[MP_CRYPTO_LMS_M];
	uint32_t q, node;
	unsigned int i, p;
	mp_bool_t ok = NO;

	if(!pub || !sig || siglen != MP_CRYPTO_LMS_SIG || (!msg && len))
		return(NO);
	if(((uint32_t)pk[0] << 24 | (uint32_t)pk[1] << 16 | (uint32_t)pk[2] << 8 | pk[3]) != MP_CRYPTO_LMS_TYPE)
		return(NO);
	if(((uint32_t)pk[4] << 24 | (uint32_t)pk[5] << 16 | (uint32_t)pk[6] << 8 | pk[7]) != MP_CRYPTO_LMS_OTS_TYPE)
		return(NO);
	memcpy(I, pk + 8, 16);
	memcpy(T1, pk + 24, MP_CRYPTO_LMS_M);
	q = (uint32_t)s[0] << 24 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 8 | s[3];
	if(((uint32_t)s[4] << 24 | (uint32_t)s[5] << 16 | (uint32_t)s[6] << 8 | s[7]) != MP_CRYPTO_LMS_OTS_TYPE)
		return(NO);
	if(q >= MP_CRYPTO_LMS_LEAVES)
		return(NO);
	if(((uint32_t)s[8 + MP_CRYPTO_LMS_N + MP_CRYPTO_LMS_P * MP_CRYPTO_LMS_N] << 24 |
	    (uint32_t)s[9 + MP_CRYPTO_LMS_N + MP_CRYPTO_LMS_P * MP_CRYPTO_LMS_N] << 16 |
	    (uint32_t)s[10 + MP_CRYPTO_LMS_N + MP_CRYPTO_LMS_P * MP_CRYPTO_LMS_N] << 8 |
	    s[11 + MP_CRYPTO_LMS_N + MP_CRYPTO_LMS_P * MP_CRYPTO_LMS_N]) != MP_CRYPTO_LMS_TYPE)
		return(NO);
	/* LMOTS candidate public key Kc */
	_msg_hash(ws, I, q, s + 8, msg, len);
	_cksm(ws);
	for(i = 0; i < MP_CRYPTO_LMS_P; i++)
		_chain(ws, ws->y + i * MP_CRYPTO_LMS_N, s + 8 + MP_CRYPTO_LMS_N + i * MP_CRYPTO_LMS_N, ws->Q[i], 0xff - ws->Q[i], I, q, i);
	_pblc(ws, Kc, I, q);
	/* walk the authentication path up to the candidate root */
	_leaf(tmp, I, (uint32_t)MP_CRYPTO_LMS_LEAVES + q, Kc);
	node = (uint32_t)MP_CRYPTO_LMS_LEAVES + q;
	p = 0;
	while(node > 1) {
		const uint8_t *path = s + 8 + MP_CRYPTO_LMS_N + MP_CRYPTO_LMS_P * MP_CRYPTO_LMS_N + 4 + p * MP_CRYPTO_LMS_M;
		if(node & 1u)
			_intr(tmp, I, node / 2, path, tmp);
		else
			_intr(tmp, I, node / 2, tmp, path);
		node /= 2;
		p++;
	}
	ok = (memcmp(tmp, T1, MP_CRYPTO_LMS_M) == 0) ? YES : NO;
	_wipe(ws);
	memset(I, 0, sizeof(I));
	memset(Kc, 0, sizeof(Kc));
	memset(tmp, 0, sizeof(tmp));
	memset(T1, 0, sizeof(T1));
	return(ok);
}



mp_bool_t mp_crypto_lms_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&_lms_pool, &slot);
	ret = _lms_verify_locked(&_lms_ws[slot], pub, msg, len, sig, siglen);
	mp_crypto_pool_give(&_lms_pool, slot, key);
	return(ret);
}

static unsigned int _lms_sign_fuse_locked(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	/* One notice per boot, not per workspace. */
	static int said;

	if(!sig || (len && !msg))
		return(0);
#ifdef MP_ARCH_LMS
	unsigned int n;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_LMS) != YES)
		return(0);
#endif
	n = mp_arch_lms_sign_fuse(fuse, wrapped, wrappedlen, msg, len, sig);
	if(!n && !__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED))
		mp_printk("LMS: the accelerator refused the fuse");
	return(n);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED))
		mp_printk("LMS: this build has no fuse");
	return(0);
#endif
}



/**
 * @brief Sign with a fuse slot
 *
 * A series that declares an LMS accelerator provides mp_arch_lms_sign_fuse().
 * wrapped is the blob that arch defines.
 *
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_LMS
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig MP_CRYPTO_LMS_SIG bytes
 * @return The signature size, or 0 when this series has no such accelerator
 */
unsigned int mp_crypto_lms_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int slot;
	unsigned int ret;

	key = mp_crypto_pool_take(&_lms_pool, &slot);
	ret = _lms_sign_fuse_locked(fuse, wrapped, wrappedlen, msg, len, sig);
	mp_crypto_pool_give(&_lms_pool, slot, key);
	return(ret);
}


/**@}*/

#endif
