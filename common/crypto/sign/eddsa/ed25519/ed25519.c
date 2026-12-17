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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ED25519

#include <crypto/mask.h>
#include <crypto/edwards25519.h>

/**
@defgroup mpCommonEd25519 Ed25519

@ingroup mpCommon

@brief Ed25519 signatures (RFC 8032)

The field is 2^255 - 19, sixteen limbs of 16 bits, and a point is kept in
extended coordinates so addition has no special case. A scalar multiplication
is a fixed 256-step ladder (double, add, cmov). Limb products go through
mp_ct_muls. The scalar, which is a multiple of the group order L, is reduced
with the bignum. The signature stays the RFC 8032 digest when MP_CRYPTO_SCA
is off; nothing is hedged. With MP_CRYPTO_SCA the stored key is a0 || a1 ||
prefix0 || prefix1 || A. Import hashes the seed once on Boolean shares,
clamps on the shares, and turns them into integer shares with
mp_crypto_mask_b2a_wide. Each share is reduced mod L and the public offset
2^(bits+64) mod L is subtracted from one share, so a is never recombined.
A = a0*B + a1*B. Signing refreshes the shares in scratch. sign writes them
back in one pass when the call succeeds; sign_to writes them to a second
buffer and does not write priv. The nonce is SHA-512 of a fresh 32-byte Z,
the prefix shares and the message, Z and the prefix filling the first
128-byte block (the rest of that block is zeros) so no message byte is
compressed with the prefix. That digest stays shared, the same conversion
produces r0, r1, and r is never formed. R = r0*B + r1*B. Each multiplication
uses the share plus a random 32-bit multiple of L, 288 bits, every bit
processed, and a base scaled by a random field element. s is the share sum
mod L and only s is opened. No entropy fails the call. Verification and the
fuse path are unchanged.
MP_CRYPTO_ED25519_VERIFY_SIGNED checks it before return and wipes it on a
mismatch. Nothing is allocated. The limbs live in MP_CRYPTO_ED25519_SLOTS
workspaces; a caller takes one and waits when all are held. Bignum calls
run after that, between mp_crypto_bn_enter and mp_crypto_bn_leave.

@{
*/

#ifdef MP_CRYPTO_SCA
/* a0, a1 additive mod L; prefix0, prefix1 Boolean; A is the public key. */
#define _OFF_A0 0u
#define _OFF_A1 32u
#define _OFF_P0 64u
#define _OFF_P1 96u
#define _OFF_PK 128u
#endif

#ifndef MP_CRYPTO_SCA
static void _public_from(mp_crypto_ed25519_ws *ws, const uint8_t priv[32], uint8_t pub[32], uint8_t prefix[32]) {
	uint8_t h[64];
	uint8_t s[32];

	mp_crypto_ed25519_ready(ws);
	mp_crypto_sha512(priv, 32, h);
	memcpy(s, h, 32);
	if(prefix)
		memcpy(prefix, h + 32, 32);
	mp_crypto_ed25519_clamp(s);
	mp_crypto_ed25519_scalarmult(ws, &ws->acc, s, &ws->base);
	mp_crypto_ed25519_encode(ws, pub, &ws->acc);
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(s, sizeof(s));
}
#endif

#ifdef MP_CRYPTO_ED25519_TEST_FAULT
/* Set by the host test. Runs after R||S is written and before the fault check. */
void (*mp_crypto_ed25519_test_fault)(uint8_t *sig);
#endif

static mp_bool_t _ed25519_verify_locked(mp_crypto_ed25519_ws *ws, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen);
static void _ed25519_public_locked(mp_crypto_ed25519_ws *ws, const void *priv, void *pub);
static mp_ret_t _ed25519_import_locked(mp_crypto_ed25519_ws *ws, const void *seed32, void *priv);

#ifndef MP_CRYPTO_SCA
static mp_ret_t _ed25519_import_locked(mp_crypto_ed25519_ws *ws, const void *seed32, void *priv) {
	(void)ws;
	if(!seed32 || !priv)
		return(FALSE);
	memcpy(priv, seed32, MP_CRYPTO_ED25519_SEED);
	return(TRUE);
}
#endif

static mp_ret_t _ed25519_keypair_locked(mp_crypto_ed25519_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	if(!seed || !priv || !pub || seedlen < MP_CRYPTO_ED25519_SEED)
		return(FALSE);
	if(_ed25519_import_locked(ws, seed, priv) != TRUE)
		return(FALSE);
	_ed25519_public_locked(ws, priv, pub);
	return(TRUE);
}


/**
 * @brief Private key and its public key
 *
 * @param[in] seed MP_CRYPTO_ED25519_SEED bytes
 * @param[in] seedlen Must be at least that
 * @param[out] priv MP_CRYPTO_ED25519_PRIV bytes. With MP_CRYPTO_SCA this is the masked layout, not the seed
 * @param[out] pub 32 bytes
 * @return FALSE when the seed is shorter, or when MP_CRYPTO_SCA has no mask entropy
 */
mp_ret_t mp_crypto_ed25519_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lock_t key;
	mp_crypto_ed25519_ws *ws;
	mp_ret_t ret;

	key = mp_crypto_ed25519_ws_take(&ws);
	ret = _ed25519_keypair_locked(ws, seed, seedlen, priv, pub);
	mp_crypto_ed25519_wipe(ws);
	mp_crypto_ed25519_ws_give(ws, key);
	return(ret);
}

static void _ed25519_public_locked(mp_crypto_ed25519_ws *ws, const void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	(void)ws;
	memcpy(pub, (const uint8_t *)priv + _OFF_PK, MP_CRYPTO_ED25519_PUB);
	/* A is the public key. Sign and verify branch on it as public data. */
	mp_ct_public_mem(pub, MP_CRYPTO_ED25519_PUB);
#else
	_public_from(ws, priv, pub, NULL);
#endif
}



/**
 * @brief Public key of a private key
 *
 * @param[in] priv MP_CRYPTO_ED25519_PRIV bytes
 * @param[out] pub 32 bytes
 */
void mp_crypto_ed25519_public(const void *priv, void *pub) {
	mp_crypto_lock_t key;
	mp_crypto_ed25519_ws *ws;

	key = mp_crypto_ed25519_ws_take(&ws);
	_ed25519_public_locked(ws, priv, pub);
	mp_crypto_ed25519_wipe(ws);
	mp_crypto_ed25519_ws_give(ws, key);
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

/** a0 += r, a1 -= r mod L. r is uniform from 64 random bytes. */
static void _sca_refresh_a(mp_crypto_mask_rng_t *rng, uint8_t a0[32], uint8_t a1[32]) {
	uint8_t wide[64], r[32];

	mp_crypto_mask_fill(rng, wide, 64);
	mp_crypto_ed25519_reduce(r, wide, 64);
	mp_crypto_ed25519_add_mod(a0, a0, r);
	mp_crypto_mask_scrub(rng);
	mp_crypto_ed25519_sub_mod(a1, a1, r);
	mp_crypto_wipe(wide, sizeof(wide));
	mp_crypto_wipe(r, sizeof(r));
}

/** prefix0 ^= m, prefix1 ^= m. */
static void _sca_refresh_p(mp_crypto_mask_rng_t *rng, uint8_t p0[32], uint8_t p1[32]) {
	uint8_t m[32];
	unsigned int i;

	mp_crypto_mask_fill(rng, m, 32);
	for(i = 0; i < 32; i++)
		p0[i] = (uint8_t)(p0[i] ^ m[i]);
	mp_crypto_mask_scrub(rng);
	for(i = 0; i < 32; i++)
		p1[i] = (uint8_t)(p1[i] ^ m[i]);
	mp_crypto_wipe(m, sizeof(m));
}

static void _sca_load(mp_crypto_mask_rng_t *rng, const uint8_t *sk, uint8_t a0[32], uint8_t a1[32], uint8_t p0[32], uint8_t p1[32], uint8_t pub[32]) {
	memcpy(a0, sk + _OFF_A0, 32);
	memcpy(p0, sk + _OFF_P0, 32);
	memcpy(pub, sk + _OFF_PK, MP_CRYPTO_ED25519_PUB);
	mp_ct_public_mem(pub, MP_CRYPTO_ED25519_PUB);
	mp_crypto_mask_scrub(rng);
	memcpy(a1, sk + _OFF_A1, 32);
	memcpy(p1, sk + _OFF_P1, 32);
}

/** One pass: both share 0s, then both share 1s. A is left as stored. */
static void _sca_commit(mp_crypto_mask_rng_t *rng, uint8_t *sk, const uint8_t a0[32], const uint8_t a1[32], const uint8_t p0[32], const uint8_t p1[32]) {
	memcpy(sk + _OFF_A0, a0, 32);
	memcpy(sk + _OFF_P0, p0, 32);
	mp_crypto_mask_scrub(rng);
	memcpy(sk + _OFF_A1, a1, 32);
	memcpy(sk + _OFF_P1, p1, 32);
}

/** Shares, then A. A is the public key. */
static void _sca_store(mp_crypto_mask_rng_t *rng, uint8_t *sk, const uint8_t a0[32], const uint8_t a1[32], const uint8_t p0[32], const uint8_t p1[32], const uint8_t pub[32]) {
	_sca_commit(rng, sk, a0, a1, p0, p1);
	memcpy(sk + _OFF_PK, pub, MP_CRYPTO_ED25519_PUB);
	mp_ct_public_mem(sk + _OFF_PK, MP_CRYPTO_ED25519_PUB);
}

static void _clamp_shares(uint8_t h0[32], uint8_t h1[32]) {
	h0[0] &= 248;
	h1[0] &= 248;
	h0[31] &= 63;
	h1[31] &= 63;
	h0[31] = (uint8_t)(h0[31] ^ 64);
}

static mp_ret_t _ed25519_import_locked(mp_crypto_ed25519_ws *ws, const void *seed32, void *priv) {
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_sha512_t msha;
	uint8_t b0[32], b1[32], h0[64], h1[64];
	uint8_t a0[32], a1[32], pub[32];
	mp_ret_t ok = FALSE;

	if(!seed32 || !priv)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	mp_crypto_ed25519_ready(ws);
	b_split(&rng, b0, b1, seed32, MP_CRYPTO_ED25519_SEED);
	mp_crypto_mask_sha512_init(&msha, 64);
	mp_crypto_mask_sha512_update(&msha, &rng, b0, b1, MP_CRYPTO_ED25519_SEED);
	mp_crypto_mask_sha512_final(&msha, &rng, h0, h1);
	_clamp_shares(h0, h1);
	/* Clamped a is below 2^255. B has order L, so (a mod L)*B = a*B. */
	if(mp_crypto_ed25519_shares_mod(&rng, a0, a1, h0, h1, 32, 255) == TRUE) {
		mp_crypto_wipe(h0, 32);
		mp_crypto_wipe(h1, 32);
		_sca_refresh_p(&rng, h0 + 32, h1 + 32);
		mp_crypto_ed25519_sum_base(ws, &ws->acc, &rng, a0, a1);
		mp_crypto_ed25519_encode(ws, pub, &ws->acc);
		mp_ct_public_mem(pub, MP_CRYPTO_ED25519_PUB);
		_sca_store(&rng, priv, a0, a1, h0 + 32, h1 + 32, pub);
		ok = TRUE;
	}
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(h0, sizeof(h0));
	mp_crypto_wipe(h1, sizeof(h1));
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(pub, sizeof(pub));
	mp_crypto_wipe(&msha, sizeof(msha));
	mp_crypto_mask_stop(&rng);
	return(ok);
}
#endif

/**
 * @brief Seed to the stored private key
 *
 * @param[in] seed32 MP_CRYPTO_ED25519_SEED bytes
 * @param[out] priv MP_CRYPTO_ED25519_PRIV bytes
 * @return FALSE when a pointer is missing or MP_CRYPTO_SCA has no mask entropy. priv is not written on failure
 *
 * With MP_CRYPTO_SCA the seed is not stored. A caller that needs it keeps a copy.
 */
mp_ret_t mp_crypto_ed25519_priv_import(const void *seed32, void *priv) {
	mp_crypto_lock_t key;
	mp_crypto_ed25519_ws *ws;
	mp_ret_t ret;

	key = mp_crypto_ed25519_ws_take(&ws);
	ret = _ed25519_import_locked(ws, seed32, priv);
	mp_crypto_ed25519_wipe(ws);
	mp_crypto_ed25519_ws_give(ws, key);
	return(ret);
}

/** 1 when the two ranges share a byte. n is the key size. */
static int _bytes_overlap(const void *a, const void *b, unsigned int n) {
	const uint8_t *x = a;
	const uint8_t *y = b;

	if(!x || !y)
		return(1);
	return(x < y + n && y < x + n);
}

static unsigned int _ed25519_sign_locked(mp_crypto_ed25519_ws *ws, const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	uint8_t pub[32], h[64], k[32];
#ifndef MP_CRYPTO_SCA
	uint8_t prefix[32], s[32], r[32];
#endif
	mp_crypto_sha512_t sha;
	unsigned int ret = 0;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	int rng_on = 0;
	int have = 0;
	uint8_t a0[32], a1[32], p0[32], p1[32], f0[32], f1[32], r0[32], r1[32];
#endif

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
#ifdef MP_CRYPTO_SCA
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	rng_on = 1;
	mp_crypto_ed25519_ready(ws);
	_sca_load(&rng, priv, a0, a1, f0, f1, pub);
	_sca_refresh_a(&rng, a0, a1);
	_sca_refresh_p(&rng, f0, f1);
	{
		uint8_t h0[64], h1[64];
		uint8_t b0[128], b1[128];
		mp_crypto_mask_sha512_t msha;

		/* Z || prefix || 0^64. The prefix shares are not recombined.
		 * The message starts at the next block. */
		mp_crypto_mask_fill(&rng, b0, 32);
		mp_crypto_mask_fill(&rng, b1, 32);
		memcpy(b0 + 32, f0, 32);
		memcpy(b1 + 32, f1, 32);
		mp_crypto_mask_fill(&rng, b0 + 64, 64);
		memcpy(b1 + 64, b0 + 64, 64);
		b_refresh(&rng, b0, b1, 128);
		mp_crypto_mask_sha512_init(&msha, 64);
		mp_crypto_mask_sha512_update(&msha, &rng, b0, b1, 128);
		if(len)
			mp_crypto_mask_sha512_update(&msha, &rng, (const uint8_t *)msg, NULL, len);
		mp_crypto_mask_sha512_final(&msha, &rng, h0, h1);
		/* The digest is 512 bits. r is not formed. */
		if(mp_crypto_ed25519_shares_mod(&rng, r0, r1, h0, h1, 64, 512) == TRUE)
			have = 1;
		mp_crypto_wipe(h0, sizeof(h0));
		mp_crypto_wipe(h1, sizeof(h1));
		mp_crypto_wipe(b0, sizeof(b0));
		mp_crypto_wipe(b1, sizeof(b1));
		mp_crypto_wipe(&msha, sizeof(msha));
	}
	if(have) {
		uint32_t w;

		mp_crypto_ed25519_sum_base(ws, &ws->acc, &rng, r0, r1);
		mp_crypto_ed25519_encode(ws, sig, &ws->acc);
		/* R is published. k = H(R || A || M) is public. */
		mp_ct_public_mem(sig, 32);
		mp_crypto_sha512_init(&sha);
		mp_crypto_sha512_update(&sha, sig, 32);
		mp_crypto_sha512_update(&sha, pub, 32);
		if(len)
			mp_crypto_sha512_update(&sha, msg, len);
		mp_crypto_sha512_final(&sha, h);
		mp_crypto_ed25519_reduce(k, h, 64);
		mp_crypto_ed25519_mul_shares(&rng, p0, p1, k, a0, a1);
		w = (uint32_t)p0[0] | ((uint32_t)p0[1] << 8) | ((uint32_t)p0[2] << 16) | ((uint32_t)p0[3] << 24);
		MP_CRYPTO_MASK_PROBE(w);
		(void)w;
		/* r0, k*a0, r1, k*a1: neither r nor k*a is a standalone sum. */
		mp_crypto_ed25519_add_mod(r0, r0, p0);
		mp_crypto_ed25519_add_mod(r0, r0, r1);
		mp_crypto_ed25519_add_mod(sig + 32, r0, p1);
		mp_ct_public_mem(sig + 32, 32);
		ret = MP_CRYPTO_ED25519_SIG;
	}
#else
	_public_from(ws, priv, pub, prefix);
	mp_crypto_sha512(priv, 32, h);
	memcpy(s, h, 32);
	mp_crypto_ed25519_clamp(s);
	mp_crypto_sha512_init(&sha);
	mp_crypto_sha512_update(&sha, prefix, 32);
	if(len)
		mp_crypto_sha512_update(&sha, msg, len);
	mp_crypto_sha512_final(&sha, h);
	mp_crypto_ed25519_reduce(r, h, 64);
	mp_crypto_ed25519_scalarmult(ws, &ws->acc, r, &ws->base);
	mp_crypto_ed25519_encode(ws, sig, &ws->acc);
	mp_crypto_sha512_init(&sha);
	mp_crypto_sha512_update(&sha, sig, 32);
	mp_crypto_sha512_update(&sha, pub, 32);
	if(len)
		mp_crypto_sha512_update(&sha, msg, len);
	mp_crypto_sha512_final(&sha, h);
	mp_crypto_ed25519_reduce(k, h, 64);
	mp_crypto_ed25519_muladd(sig + 32, k, s, r);
	ret = MP_CRYPTO_ED25519_SIG;
#endif
#ifdef MP_CRYPTO_ED25519_TEST_FAULT
	if(ret == MP_CRYPTO_ED25519_SIG && mp_crypto_ed25519_test_fault)
		mp_crypto_ed25519_test_fault(sig);
#endif
#ifdef MP_CRYPTO_ED25519_VERIFY_SIGNED
	if(ret == MP_CRYPTO_ED25519_SIG && _ed25519_verify_locked(ws, pub, msg, len, sig, MP_CRYPTO_ED25519_SIG) != YES) {
		mp_crypto_wipe(sig, MP_CRYPTO_ED25519_SIG);
		ret = 0;
	}
#endif
#ifdef MP_CRYPTO_SCA
	if(ret == MP_CRYPTO_ED25519_SIG)
		_sca_store(&rng, priv_out, a0, a1, f0, f1, pub);
#else
	if(ret == MP_CRYPTO_ED25519_SIG && priv_out != priv)
		memcpy(priv_out, priv, MP_CRYPTO_ED25519_PRIV);
#endif
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(&sha, sizeof(sha));
#ifndef MP_CRYPTO_SCA
	mp_crypto_wipe(prefix, sizeof(prefix));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(r, sizeof(r));
#else
	mp_crypto_wipe(a0, sizeof(a0));
	mp_crypto_wipe(a1, sizeof(a1));
	mp_crypto_wipe(p0, sizeof(p0));
	mp_crypto_wipe(p1, sizeof(p1));
	mp_crypto_wipe(f0, sizeof(f0));
	mp_crypto_wipe(f1, sizeof(f1));
	mp_crypto_wipe(r0, sizeof(r0));
	mp_crypto_wipe(r1, sizeof(r1));
	if(rng_on)
		mp_crypto_mask_stop(&rng);
#endif
	return(ret);
}



/**
 * @brief Sign
 *
 * @param[in,out] priv MP_CRYPTO_ED25519_PRIV bytes. With MP_CRYPTO_SCA the refreshed shares are written in one pass when the call succeeds. A caller that persists priv must persist a copy, not this live buffer. No entropy leaves it untouched
 * @param[in] msg The message, may be empty
 * @param[in] len Bytes of msg
 * @param[out] sig 64 bytes
 * @return 64, or 0 when priv or sig is missing, entropy is missing under MP_CRYPTO_SCA, or the fault check rejects it
 *
 * With MP_CRYPTO_SCA the signature is not the RFC 8032 deterministic one.
 * The nonce mixes a fresh 32-byte Z ahead of the prefix shares, in its own
 * block. a and the nonce digest stay in shares: s = r0 + r1 + k*a0 + k*a1,
 * and only s is opened. It still verifies.
 */
unsigned int mp_crypto_ed25519_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	mp_crypto_ed25519_ws *ws;
	unsigned int ret;

	key = mp_crypto_ed25519_ws_take(&ws);
	ret = _ed25519_sign_locked(ws, priv, (void *)priv, msg, len, sig);
	mp_crypto_ed25519_wipe(ws);
	mp_crypto_ed25519_ws_give(ws, key);
	return(ret);
}

/**
 * @brief Sign into a second key buffer
 *
 * @param[in] priv MP_CRYPTO_ED25519_PRIV bytes, not written
 * @param[out] priv_out Refreshed key. Without MP_CRYPTO_SCA, a copy of priv. Not written when the call returns 0
 * @param[in] msg The message, may be empty
 * @param[in] len Bytes of msg
 * @param[out] sig 64 bytes
 * @return As mp_crypto_ed25519_sign(). 0, and nothing written, when priv_out is missing or overlaps priv
 *
 * With MP_CRYPTO_SCA the refreshed shares go to priv_out. priv stays as it was.
 */
unsigned int mp_crypto_ed25519_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	mp_crypto_ed25519_ws *ws;
	unsigned int ret;

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	if(_bytes_overlap(priv, priv_out, MP_CRYPTO_ED25519_PRIV))
		return(0);
	key = mp_crypto_ed25519_ws_take(&ws);
	ret = _ed25519_sign_locked(ws, priv, priv_out, msg, len, sig);
	mp_crypto_ed25519_wipe(ws);
	mp_crypto_ed25519_ws_give(ws, key);
	return(ret);
}

static mp_bool_t _ed25519_verify_locked(mp_crypto_ed25519_ws *ws, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	const uint8_t *in = sig;
	uint8_t h[64], k[32], left[32], right[32];
	mp_crypto_sha512_t sha;

	if(!pub || !sig || siglen != MP_CRYPTO_ED25519_SIG || (len && !msg))
		return(NO);
	if(!mp_crypto_ed25519_lt_L(in + 32))
		return(NO);
	mp_crypto_ed25519_ready(ws);
	if(!mp_crypto_ed25519_decode(ws, &ws->A, pub) || !mp_crypto_ed25519_decode(ws, &ws->R, in))
		return(NO);
	mp_crypto_sha512_init(&sha);
	mp_crypto_sha512_update(&sha, in, 32);
	mp_crypto_sha512_update(&sha, pub, 32);
	if(len)
		mp_crypto_sha512_update(&sha, msg, len);
	mp_crypto_sha512_final(&sha, h);
	mp_crypto_ed25519_reduce(k, h, 64);
	mp_crypto_ed25519_scalarmult(ws, &ws->acc, in + 32, &ws->base);
	mp_crypto_ed25519_encode(ws, left, &ws->acc);
	mp_crypto_ed25519_scalarmult(ws, &ws->acc, k, &ws->A);
	mp_crypto_ed25519_add(ws, &ws->acc, &ws->acc, &ws->R);
	mp_crypto_ed25519_encode(ws, right, &ws->acc);
	memset(h, 0, sizeof(h));
	memset(k, 0, sizeof(k));
	return(memcmp(left, right, 32) == 0 ? YES : NO);
}



/**
 * @brief Check a signature
 *
 * @param[in] pub 32 bytes
 * @param[in] msg The message
 * @param[in] len Bytes of msg
 * @param[in] sig 64 bytes
 * @param[in] siglen Must be 64
 * @return YES when it checks
 */
mp_bool_t mp_crypto_ed25519_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key;
	mp_crypto_ed25519_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_ed25519_ws_take(&ws);
	ret = _ed25519_verify_locked(ws, pub, msg, len, sig, siglen);
	mp_crypto_ed25519_wipe(ws);
	mp_crypto_ed25519_ws_give(ws, key);
	return(ret);
}

static unsigned int _ed25519_sign_fuse_locked(mp_crypto_ed25519_ws *ws, const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	if(!sig || (len && !msg))
		return(0);
#ifdef MP_ARCH_ED25519
	unsigned int n;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_ED25519) != YES)
		return(0);
#endif
	n = mp_arch_ed25519_sign_fuse(fuse, wrapped, wrappedlen, msg, len, sig);
	if(!n && ws->said == NO) {
		mp_printk("Ed25519: the accelerator refused the fuse");
		ws->said = YES;
	}
	return(n);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(ws->said == NO) {
		mp_printk("Ed25519: this build has no fuse");
		ws->said = YES;
	}
	return(0);
#endif
}



/**
 * @brief Sign with a fuse slot
 *
 * A series that declares an Ed25519 accelerator provides
 * mp_arch_ed25519_sign_fuse(). wrapped is the blob that arch defines.
 *
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_ED25519
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig MP_CRYPTO_ED25519_SIG bytes
 * @return The signature size, or 0 when this series has no such accelerator
 */
unsigned int mp_crypto_ed25519_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	mp_crypto_ed25519_ws *ws;
	unsigned int ret;

	key = mp_crypto_ed25519_ws_take(&ws);
	ret = _ed25519_sign_fuse_locked(ws, fuse, wrapped, wrappedlen, msg, len, sig);
	mp_crypto_ed25519_wipe(ws);
	mp_crypto_ed25519_ws_give(ws, key);
	return(ret);
}


/**@}*/

#endif
