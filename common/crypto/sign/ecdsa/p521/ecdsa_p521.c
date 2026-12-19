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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_ECDSA_P521

#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/sha512.h>
#include "../../../ecc/weierstrass/weierstrass.h"
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif
#ifndef MP_CRYPTO_ECDSA_P521_DETERMINISTIC
	#ifdef SUPPORT_COMMON_CRYPTO_RNG
		#include <crypto/rng.h>
	#endif
#endif
#ifndef MP_CRYPTO_SCA
	#include <crypto/hmac.h>
#endif

/**
@defgroup mpCommonEcdsaP521 ECDSA P-521

@ingroup mpCommon

@brief ECDSA on NIST P-521, SHA-512, RFC 6979

Points and the public-key check come from the Weierstrass module. The
ordinary private key is 66 bytes. Signing is HMAC-SHA-512 RFC 6979.
Each candidate is the leftmost 521 bits of two hash blocks. Eight rounds
always run and the first acceptable nonce is kept. With MP_CRYPTO_SCA the
private key is two additive shares (17 limbs each), two Boolean shares of
the 66-byte encoding, and the public key. The nonce comes from the same
RFC 6979 construction on Boolean shares of K and V. Each share is
multiplied by the generator through its own blinded ladder. The
signature and the refreshed shares are written only after that signature
verifies, and a missing mask generator writes nothing. Verification of a
supplied signature is not masked. It rejects r or s outside 1..n-1.

@{
*/

#define L 17
#define Q 66
#define H 64
#define DS (L * 4)
#define QLEN 521
/* Coordinate and scalar octets. HMAC state is H, not Q. */
#define B Q

/* Points live in the Weierstrass pool. This slot is the operation. */
struct _ecdsa_p521_ws {
	unsigned int live;
};
static struct _ecdsa_p521_ws _ecdsa_p521_ws[MP_CRYPTO_ECDSA_P521_SLOTS];
MP_CRYPTO_POOL(_ecdsa_p521_pool, MP_CRYPTO_ECDSA_P521_SLOTS);

#ifdef MP_CRYPTO_ECDSA_P521_ACCOUNT
static unsigned int _ecdsa_p521_held_now;
static unsigned int _ecdsa_p521_held_max;

static void _ecdsa_p521_account_up(void) {
	unsigned int n, m;

	n = __atomic_add_fetch(&_ecdsa_p521_held_now, 1u, __ATOMIC_RELAXED);
	m = __atomic_load_n(&_ecdsa_p521_held_max, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&_ecdsa_p521_held_max, &m, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

static void _ecdsa_p521_account_down(void) {
	__atomic_sub_fetch(&_ecdsa_p521_held_now, 1u, __ATOMIC_RELAXED);
}
#endif

static mp_crypto_lock_t p521_hold(unsigned int *slot, mp_crypto_lock_t *bn) {
	mp_crypto_lock_t key;

	key = mp_crypto_pool_take(&_ecdsa_p521_pool, slot);
	*bn = mp_crypto_bn_enter();
	if(_ecdsa_p521_pool_slots[*slot].depth == 1)
		_ecdsa_p521_ws[*slot].live = 1;
#ifdef MP_CRYPTO_ECDSA_P521_ACCOUNT
	if(_ecdsa_p521_pool_slots[*slot].depth == 1)
		_ecdsa_p521_account_up();
#endif
	return(key);
}

static void p521_drop(unsigned int slot, mp_crypto_lock_t key, mp_crypto_lock_t bn) {
#ifdef MP_CRYPTO_ECDSA_P521_ACCOUNT
	if(_ecdsa_p521_pool_slots[slot].depth == 1)
		_ecdsa_p521_account_down();
#endif
	if(_ecdsa_p521_pool_slots[slot].depth == 1)
		_ecdsa_p521_ws[slot].live = 0;
	mp_crypto_bn_clean();
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_ecdsa_p521_pool, slot, key);
}

static const mp_crypto_weierstrass_curve_t *curve(void) {
	return(mp_crypto_weierstrass_p521());
}

static uint32_t limb_zero(const uint32_t *a) {
	return((uint32_t)mp_crypto_bn_is_zero_ct(a, L));
}

static uint32_t limb_below(const uint32_t *a, const uint32_t *m) {
	uint32_t tmp[L];
	uint32_t br = mp_crypto_bn_sub(tmp, a, m, L);

	mp_crypto_wipe(tmp, sizeof(tmp));
	return(br);
}

static void limb_cmov(uint32_t *dst, const uint32_t *src, uint32_t bit) {
	mp_crypto_bn_cmov(dst, src, L, bit);
}

/* One subtract. A 521-bit integer is below 2n: n sits above 2^520. */
static void sc_reduce(uint32_t *r, const uint32_t *a) {
	uint32_t tmp[L];
	uint32_t br = mp_crypto_bn_sub(tmp, a, curve()->n, L);

	mp_crypto_bn_copy(r, a, L);
	limb_cmov(r, tmp, br ^ 1u);
	mp_crypto_wipe(tmp, sizeof(tmp));
}

static void sc_mul(uint32_t *r, const uint32_t *a, const uint32_t *b) {
	uint32_t t[L * 2];

	mp_crypto_bn_mul(t, a, b, L);
	mp_crypto_bn_mod(r, t, L + L, curve()->n, L);
	mp_crypto_wipe(t, sizeof(t));
}

static void sc_add(uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_add_mod(r, a, b, curve()->n, L);
}

static void hash_int(uint32_t e[L], const uint8_t digest[H]) {
	/* SHA-512 is 512 bits and n is 521, so the digest is already below n. */
	mp_crypto_bn_from_be(e, L, digest, H);
	sc_reduce(e, e);
}

static int _overlap(const void *a, size_t na, const void *b, size_t nb) {
	uintptr_t pa = (uintptr_t)a;
	uintptr_t pb = (uintptr_t)b;

	if(!na || !nb || !a || !b)
		return(0);
	return(pa <= pb ? pb - pa < na : pa - pb < nb);
}

#ifndef MP_CRYPTO_SCA
/* 0 when d is 0 or d >= n. */
static int load_priv(uint32_t d[L], const uint8_t priv[B]) {
	uint32_t bad;

	mp_crypto_bn_from_be(d, L, priv, B);
	bad = limb_zero(d) | (limb_below(d, curve()->n) ^ 1u);
	if(mp_ct_public(bad))
		return(0);
	return(1);
}

static void shr_bits(uint32_t *a, int n, unsigned int sh) {
	unsigned int words = sh >> 5;
	unsigned int bits = sh & 31u;
	int i;

	for(i = 0; i < n; i++) {
		unsigned int j = (unsigned int)i + words;
		uint32_t lo = (j < (unsigned int)n) ? a[j] : 0;
		uint32_t hi = (bits && j + 1u < (unsigned int)n) ? a[j + 1u] : 0;

		a[i] = bits ? (lo >> bits) | (hi << (32u - bits)) : lo;
	}
}

/* Leftmost QLEN bits. One SHA-512 block is 512 bits, short of the order. */
static void bits2int(uint32_t out[L], const uint8_t *t, unsigned int tbytes) {
	uint32_t wide[L * 2];
	unsigned int sh = (tbytes << 3) - (unsigned int)QLEN;

	mp_crypto_bn_zero(wide, L * 2);
	mp_crypto_bn_from_be(wide, L * 2, t, tbytes);
	shr_bits(wide, L * 2, sh);
	mp_crypto_bn_copy(out, wide, L);
	mp_crypto_wipe(wide, sizeof(wide));
}

/* Eight rounds always run. Each draws two HMAC-SHA-512 blocks and keeps the
 * leftmost 521 bits. The first k in 1..n-1 is the one RFC 6979 returns. */
static void rfc6979(uint32_t k[L], const uint8_t priv[Q], const uint8_t digest[H], const uint8_t *extra, unsigned int extralen) {
	uint8_t v[H], K[H], h1[Q], tbuf[H + H];
	uint8_t block[H + 1 + Q + Q + H];
	uint32_t t[L];
	uint32_t taken = 0;
	unsigned int blen;
	int guard;
	int bad = 0;

	if(extralen > H)
		extralen = H;
	mp_crypto_bn_from_be(t, L, digest, H);
	sc_reduce(t, t);
	mp_crypto_bn_to_be(h1, Q, t, L);
	memset(v, 0x01, H);
	memset(K, 0x00, H);
	memcpy(block, v, H);
	block[H] = 0x00;
	memcpy(block + H + 1, priv, Q);
	memcpy(block + H + 1 + Q, h1, Q);
	blen = H + 1 + Q + Q;
	if(extra && extralen) {
		memcpy(block + blen, extra, extralen);
		blen += extralen;
	}
	bad |= mp_crypto_hmac("SHA512", K, H, block, blen, K) != H;
	bad |= mp_crypto_hmac("SHA512", K, H, v, H, v) != H;
	memcpy(block, v, H);
	block[H] = 0x01;
	bad |= mp_crypto_hmac("SHA512", K, H, block, blen, K) != H;
	bad |= mp_crypto_hmac("SHA512", K, H, v, H, v) != H;
	mp_crypto_bn_zero(k, L);
	for(guard = 0; guard < 8; guard++) {
		uint32_t cand[L], tmp[L];
		uint32_t br, ok;

		bad |= mp_crypto_hmac("SHA512", K, H, v, H, v) != H;
		memcpy(tbuf, v, H);
		bad |= mp_crypto_hmac("SHA512", K, H, v, H, v) != H;
		memcpy(tbuf + H, v, H);
		bits2int(cand, tbuf, H + H);
		br = mp_crypto_bn_sub(tmp, cand, curve()->n, L);
		ok = (limb_zero(cand) ^ 1u) & br;
		limb_cmov(k, cand, ok & (taken ^ 1u));
		taken |= ok;
		memcpy(block, v, H);
		block[H] = 0x00;
		bad |= mp_crypto_hmac("SHA512", K, H, block, H + 1, K) != H;
		bad |= mp_crypto_hmac("SHA512", K, H, v, H, v) != H;
		mp_crypto_wipe(cand, sizeof(cand));
		mp_crypto_wipe(tmp, sizeof(tmp));
	}
	if(bad || !mp_ct_public(taken))
		mp_crypto_bn_zero(k, L);
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(K, sizeof(K));
	mp_crypto_wipe(h1, sizeof(h1));
	mp_crypto_wipe(tbuf, sizeof(tbuf));
	mp_crypto_wipe(block, sizeof(block));
	mp_crypto_wipe(t, sizeof(t));
}

static int mul_g(mp_crypto_lock_t *bn, const uint32_t k[L], uint8_t rx[B], uint8_t ry[B]) {
	uint8_t be[B], gx[B], gy[B];
	int ok;

	mp_crypto_bn_to_be(be, B, k, L);
	/* Weierstrass takes its pool, then BN. */
	mp_crypto_bn_leave(*bn);
	mp_crypto_weierstrass_base(curve(), gx, gy);
	ok = mp_crypto_weierstrass_mul_public(curve(), be, B, gx, gy, rx, ry) == YES;
	*bn = mp_crypto_bn_enter();
	mp_crypto_wipe(be, sizeof(be));
	mp_crypto_wipe(gx, sizeof(gx));
	mp_crypto_wipe(gy, sizeof(gy));
	return(ok);
}

static mp_ret_t _public_locked(mp_crypto_lock_t *bn, const uint8_t *priv, uint8_t *pub) {
	uint32_t d[L];
	int ok = 0;

	if(!load_priv(d, priv))
		goto out;
	ok = mul_g(bn, d, pub, pub + B);
out:
	mp_crypto_wipe(d, sizeof(d));
	return(ok ? TRUE : FALSE);
}

static void seed_mod(uint32_t d[L], const uint8_t *seed, unsigned int seedlen) {
	unsigned int take;
	uint32_t wide[L * 2];
	int words;

	/* 66 octets reach 2^528, past 2n, so every length uses the division. */
	mp_crypto_bn_zero(d, L);
	take = seedlen < 74u ? (unsigned int)Q : seedlen;
	if(take > 132u)
		take = 132u;
	words = (int)((take + 3u) >> 2);
	mp_crypto_bn_zero(wide, L + L);
	mp_crypto_bn_from_be(wide, words, seed, take);
	mp_crypto_bn_mod(d, wide, words, curve()->n, L);
	mp_crypto_wipe(wide, sizeof(wide));
}
#endif

static mp_bool_t _verify_locked(mp_crypto_lock_t *bn, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	const uint8_t *pk = pub;
	const uint8_t *in = sig;
	const mp_crypto_weierstrass_curve_t *c = curve();
	uint8_t digest[H];
	uint8_t u1b[B], u2b[B], xb[B], yb[B];
	uint32_t e[L], r[L], s[L], w[L], u1[L], u2[L], v[L];
	uint32_t bad;
	int ok = 0;

	if(!pub || !sig || siglen != MP_CRYPTO_ECDSA_P521_SIG || (len && !msg))
		return(NO);
	mp_crypto_bn_from_be(r, L, in, B);
	mp_crypto_bn_from_be(s, L, in + B, B);
	bad = limb_zero(r) | (limb_below(r, c->n) ^ 1u);
	bad |= limb_zero(s) | (limb_below(s, c->n) ^ 1u);
	/* Weierstrass takes its pool, then BN. */
	mp_crypto_bn_leave(*bn);
	if(mp_ct_public(bad) || mp_crypto_weierstrass_affine_ok(c, pk, pk + B) != YES) {
		*bn = mp_crypto_bn_enter();
		goto out;
	}
	*bn = mp_crypto_bn_enter();
	mp_crypto_sha512(msg, len, digest);
	hash_int(e, digest);
	if(mp_crypto_bn_modinv(w, s, c->n, L) != TRUE)
		goto out;
	sc_mul(u1, e, w);
	sc_mul(u2, r, w);
	mp_crypto_bn_to_be(u1b, B, u1, L);
	mp_crypto_bn_to_be(u2b, B, u2, L);
	mp_crypto_bn_leave(*bn);
	if(mp_crypto_weierstrass_lincomb(c, u1b, B, u2b, B, pk, pk + B, xb, yb) != YES) {
		*bn = mp_crypto_bn_enter();
		goto out;
	}
	*bn = mp_crypto_bn_enter();
	mp_crypto_bn_from_be(v, L, xb, B);
	sc_reduce(v, v);
	{
		uint32_t diff = 0;
		int i;

		for(i = 0; i < L; i++)
			diff |= v[i] ^ r[i];
		/* v == r, and v is not 0 because r is not 0. The decision is public. */
		ok = mp_ct_public(mp_ct_is_zero(diff)) ? 1 : 0;
	}
out:
	mp_crypto_wipe(digest, sizeof(digest));
	mp_crypto_wipe(u1b, sizeof(u1b));
	mp_crypto_wipe(u2b, sizeof(u2b));
	mp_crypto_wipe(xb, sizeof(xb));
	mp_crypto_wipe(yb, sizeof(yb));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(u1, sizeof(u1));
	mp_crypto_wipe(u2, sizeof(u2));
	mp_crypto_wipe(v, sizeof(v));
	return(ok ? YES : NO);
}

#ifndef MP_CRYPTO_SCA
static unsigned int _sign_locked(mp_crypto_lock_t *bn, const uint8_t *priv, uint8_t *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	uint8_t digest[H], kbe[Q], extra[H], rx[B], ry[B], pub[MP_CRYPTO_ECDSA_P521_PUB];
	uint8_t candidate[MP_CRYPTO_ECDSA_P521_SIG];
	uint32_t d[L], k[L], e[L], r[L], s[L], kinv[L], acc[L];
	unsigned int extralen = 0;
	unsigned int ret = 0;

	if(!priv || !priv_out || !sig || (len && !msg))
		goto out;
	if(!load_priv(d, priv))
		goto out;
	mp_crypto_sha512(msg, len, digest);
	hash_int(e, digest);
#ifndef MP_CRYPTO_ECDSA_P521_DETERMINISTIC
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	/* A failed draw leaves extralen at 0: pure RFC 6979, not a refused signature. */
	if(mp_crypto_rng_bytes(extra, sizeof(extra)) == TRUE)
		extralen = sizeof(extra);
#endif
#endif
	mp_crypto_bn_to_be(kbe, B, d, L);
	rfc6979(k, kbe, digest, extralen ? extra : NULL, extralen);
	if(mp_ct_public(limb_zero(k)))
		goto out;
	if(!mul_g(bn, k, rx, ry))
		goto out;
	mp_crypto_bn_from_be(r, L, rx, B);
	sc_reduce(r, r);
	mp_ct_public_mem(r, sizeof(r));
	if(limb_zero(r))
		goto out;
	if(mp_crypto_bn_modinv(kinv, k, curve()->n, L) != TRUE)
		goto out;
	sc_mul(acc, r, d);
	sc_add(acc, acc, e);
	sc_mul(s, kinv, acc);
	mp_ct_public_mem(s, sizeof(s));
	if(limb_zero(s))
		goto out;
	mp_crypto_bn_to_be(candidate, B, r, L);
	mp_crypto_bn_to_be(candidate + B, B, s, L);
#ifdef MP_CRYPTO_ECDSA_P521_VERIFY_SIGNED
	if(_public_locked(bn, priv, pub) != TRUE || _verify_locked(bn, pub, msg, len, candidate, sizeof(candidate)) != YES)
		goto out;
#endif
	if(priv_out != priv)
		memcpy(priv_out, priv, MP_CRYPTO_ECDSA_P521_PRIV);
	memcpy(sig, candidate, sizeof(candidate));
	ret = MP_CRYPTO_ECDSA_P521_SIG;
out:
	mp_crypto_wipe(candidate, sizeof(candidate));
	mp_crypto_wipe(digest, sizeof(digest));
	mp_crypto_wipe(kbe, sizeof(kbe));
	mp_crypto_wipe(extra, sizeof(extra));
	mp_crypto_wipe(rx, sizeof(rx));
	mp_crypto_wipe(ry, sizeof(ry));
	mp_crypto_wipe(pub, sizeof(pub));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(kinv, sizeof(kinv));
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_bn_clean();
	return(ret);
}
#endif

#ifdef MP_CRYPTO_SCA
#include "ecdsa_p521_sca.c"

static unsigned int _sign_locked(mp_crypto_lock_t *bn, const uint8_t *priv, uint8_t *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_mask_rng_t rng;
	uint8_t digest[H], extra[H], rx[B], ry[B];
	uint8_t x0[B], x1[B], pk[MP_CRYPTO_ECDSA_P521_PUB];
	uint8_t candidate[MP_CRYPTO_ECDSA_P521_SIG];
	uint32_t d0[L], d1[L], k0[L], k1[L], e[L], r[L], s[L];
	unsigned int extralen = 0;
	unsigned int ret = 0;
	int rng_on = 0;

	if(!priv || !priv_out || !sig || (len && !msg))
		goto out;
	if(mp_crypto_mask_start(&rng) != TRUE)
		goto out;
	rng_on = 1;
	load_shares(priv, d0, d1, x0, x1, pk);
	if(be_shares_zero(&rng, x0, x1))
		goto out;
	shares_refresh(&rng, d0, d1, x0, x1);
	mp_crypto_sha512(msg, len, digest);
	hash_int(e, digest);
#ifndef MP_CRYPTO_ECDSA_P521_DETERMINISTIC
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	/* A failed draw leaves extralen at 0: pure RFC 6979, not a refused signature. */
	if(mp_crypto_rng_bytes(extra, sizeof(extra)) == TRUE)
		extralen = sizeof(extra);
#endif
#endif
	if(!rfc6979_sca(k0, k1, x0, x1, digest, extralen ? extra : NULL, extralen, &rng))
		goto out;
	mp_crypto_bn_leave(*bn);
	if(mp_crypto_weierstrass_base_shares(curve(), k0, k1, &rng, rx, ry) != YES) {
		*bn = mp_crypto_bn_enter();
		goto out;
	}
	*bn = mp_crypto_bn_enter();
	mp_crypto_bn_from_be(r, L, rx, B);
	sc_reduce(r, r);
	mp_ct_public_mem(r, sizeof(r));
	if(limb_zero(r))
		goto out;
	s_blinded(s, k0, k1, r, d0, d1, e, &rng);
	mp_ct_public_mem(s, sizeof(s));
	if(limb_zero(s))
		goto out;
	mp_crypto_bn_to_be(candidate, B, r, L);
	mp_crypto_bn_to_be(candidate + B, B, s, L);
#ifdef MP_CRYPTO_ECDSA_P521_VERIFY_SIGNED
	if(_verify_locked(bn, pk, msg, len, candidate, sizeof(candidate)) != YES)
		goto out;
#endif
	commit_shares(priv_out, d0, d1, x0, x1, pk);
	memcpy(sig, candidate, sizeof(candidate));
	ret = MP_CRYPTO_ECDSA_P521_SIG;
out:
	if(rng_on)
		mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(candidate, sizeof(candidate));
	mp_crypto_wipe(digest, sizeof(digest));
	mp_crypto_wipe(extra, sizeof(extra));
	mp_crypto_wipe(rx, sizeof(rx));
	mp_crypto_wipe(ry, sizeof(ry));
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(pk, sizeof(pk));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_bn_clean();
	return(ret);
}
#endif

/**
 * @param[in] seed at least 66 bytes
 * @param[out] priv MP_CRYPTO_ECDSA_P521_PRIV bytes
 * @param[out] pub MP_CRYPTO_ECDSA_P521_PUB bytes
 * @return TRUE, or FALSE when the seed is short, the scalar is 0, the
 * outputs overlap, or mask entropy is missing
 */
mp_ret_t mp_crypto_ecdsa_p521_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_crypto_mask_rng_t rng;
	uint32_t d0[L], d1[L];
	unsigned int n;
	mp_ret_t ret = FALSE;
	int rng_on = 0;

	if(!seed || !priv || !pub || seedlen < B ||
		_overlap(priv, MP_CRYPTO_ECDSA_P521_PRIV, pub, MP_CRYPTO_ECDSA_P521_PUB))
		return(FALSE);
	key = p521_hold(&slot, &bn);
	if(mp_crypto_mask_start(&rng) != TRUE)
		goto out;
	rng_on = 1;
	n = seedlen < 74u ? (unsigned int)Q : seedlen;
	if(n > 132u)
		n = 132u;
	mp_crypto_bn_zero(d0, L);
	mp_crypto_bn_zero(d1, L);
	if(!reduce_be(&rng, d0, d1, seed, n))
		goto out;
	ret = seal_d(&bn, &rng, d0, d1, priv, pub);
out:
	if(rng_on)
		mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_bn_clean();
	p521_drop(slot, key, bn);
	return(ret);
#else
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	uint32_t d[L];
	mp_ret_t ret = FALSE;

	if(!seed || !priv || !pub || seedlen < B ||
		_overlap(priv, MP_CRYPTO_ECDSA_P521_PRIV, pub, MP_CRYPTO_ECDSA_P521_PUB))
		return(FALSE);
	key = p521_hold(&slot, &bn);
	seed_mod(d, seed, seedlen);
	if(mp_ct_public(limb_zero(d)))
		goto out;
	mp_crypto_bn_to_be(priv, B, d, L);
	ret = _public_locked(&bn, priv, pub);
	if(ret != TRUE)
		mp_crypto_wipe(priv, B);
out:
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_bn_clean();
	p521_drop(slot, key, bn);
	return(ret);
#endif
}

/**
 * @param[out] pub MP_CRYPTO_ECDSA_P521_PUB bytes
 * @return TRUE, or FALSE when a pointer is missing or the buffers overlap. With MP_CRYPTO_SCA this
 * copies the public key stored beside the shares and does not multiply.
 */
mp_ret_t mp_crypto_ecdsa_p521_public(const void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	if(!priv || !pub || _overlap(priv, MP_CRYPTO_ECDSA_P521_PRIV, pub, MP_CRYPTO_ECDSA_P521_PUB))
		return(FALSE);
	memcpy(pub, (const uint8_t *)priv + (DS + DS + Q + Q), MP_CRYPTO_ECDSA_P521_PUB);
	return(TRUE);
#else
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_ret_t ret = FALSE;

	if(!priv || !pub || _overlap(priv, MP_CRYPTO_ECDSA_P521_PRIV, pub, MP_CRYPTO_ECDSA_P521_PUB))
		return(FALSE);
	key = p521_hold(&slot, &bn);
	ret = _public_locked(&bn, priv, pub);
	mp_crypto_bn_clean();
	p521_drop(slot, key, bn);
	return(ret);
#endif
}

/**
 * @param[out] priv MP_CRYPTO_ECDSA_P521_PRIV bytes
 * @return TRUE, or FALSE when raw is not in 1..n-1 or mask entropy is missing.
 * Failure writes nothing.
 */
mp_ret_t mp_crypto_ecdsa_p521_priv_import(const void *raw, void *priv) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_crypto_mask_rng_t rng;
	uint8_t s0[B], s1[B];
	uint32_t limb0[L], limb1[L], limb[L][2], d0[L], d1[L];
	mp_ret_t ret = FALSE;
	int i, rng_on = 0;

	if(!raw || !priv)
		return(FALSE);
	key = p521_hold(&slot, &bn);
	if(mp_crypto_mask_start(&rng) != TRUE)
		goto out;
	rng_on = 1;
	b_split(&rng, s0, s1, raw, B);
	bytes_to_limbs(limb0, limb1, s0, s1, B, L);
	for(i = 0; i < L; i++) {
		limb[i][0] = limb0[i];
		limb[i][1] = limb1[i];
	}
	/* 0 < d < n. An out-of-range scalar is not reduced. Only this bit is opened. */
	if(!k_accept(&rng, limb))
		goto out;
	if(!shares_mod_n(&rng, d0, d1, limb0, limb1, L, B << 3))
		goto out;
	ret = seal_d(&bn, &rng, d0, d1, priv, NULL);
out:
	if(rng_on)
		mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(s0, sizeof(s0));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(limb0, sizeof(limb0));
	mp_crypto_wipe(limb1, sizeof(limb1));
	mp_crypto_wipe(limb, sizeof(limb));
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_bn_clean();
	p521_drop(slot, key, bn);
	return(ret);
#else
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	uint32_t d[L];
	mp_ret_t ret = FALSE;

	if(!raw || !priv)
		return(FALSE);
	key = p521_hold(&slot, &bn);
	if(!load_priv(d, raw))
		goto out;
	memmove(priv, raw, B);
	ret = TRUE;
out:
	mp_crypto_wipe(d, sizeof(d));
	p521_drop(slot, key, bn);
	return(ret);
#endif
}

/**
 * @param[out] raw 66 bytes
 * @return TRUE, or FALSE on invalid arguments. In the protected build
 * the additive shares are recombined only into the explicit export buffer.
 */
mp_ret_t mp_crypto_ecdsa_p521_priv_export(const void *priv, void *raw) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	uint32_t d0[L], d1[L], d[L];

	if(!priv || !raw || _overlap(priv, MP_CRYPTO_ECDSA_P521_PRIV, raw, B))
		return(FALSE);
	key = p521_hold(&slot, &bn);
	memcpy(d0, (const uint8_t *)priv, DS);
	memcpy(d1, (const uint8_t *)priv + DS, DS);
	sc_add(d, d0, d1);
	mp_crypto_bn_to_be(raw, B, d, L);
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_bn_clean();
	p521_drop(slot, key, bn);
	return(TRUE);
#else
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	uint32_t d[L];
	mp_ret_t ret = FALSE;

	if(!priv || !raw || (priv != raw && _overlap(priv, MP_CRYPTO_ECDSA_P521_PRIV, raw, B)))
		return(FALSE);
	key = p521_hold(&slot, &bn);
	if(!load_priv(d, priv))
		goto out;
	if(raw != priv)
		memcpy(raw, priv, B);
	ret = TRUE;
out:
	mp_crypto_wipe(d, sizeof(d));
	p521_drop(slot, key, bn);
	return(ret);
#endif
}

/**
 * @param[in] priv MP_CRYPTO_ECDSA_P521_PRIV bytes, not overlapping sig
 * @param[out] sig 96 bytes
 * @return 96, or 0 on failure. Failure writes nothing.
 */
unsigned int mp_crypto_ecdsa_p521_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	unsigned int ret;

	if(!priv || !sig || _overlap(priv, MP_CRYPTO_ECDSA_P521_PRIV, sig, MP_CRYPTO_ECDSA_P521_SIG))
		return(0);
	key = p521_hold(&slot, &bn);
	ret = _sign_locked(&bn, priv, (uint8_t *)priv, msg, len, sig);
	p521_drop(slot, key, bn);
	return(ret);
}

/**
 * @param[in] priv MP_CRYPTO_ECDSA_P521_PRIV bytes
 * @param[out] priv_out MP_CRYPTO_ECDSA_P521_PRIV bytes, not overlapping priv or sig
 * @return 96, or 0 when the buffers overlap, the key is unusable, mask
 * entropy is missing, or the signature check fails
 */
unsigned int mp_crypto_ecdsa_p521_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	unsigned int ret;

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	if(_overlap(priv, MP_CRYPTO_ECDSA_P521_PRIV, priv_out, MP_CRYPTO_ECDSA_P521_PRIV))
		return(0);
	if(_overlap(sig, MP_CRYPTO_ECDSA_P521_SIG, priv, MP_CRYPTO_ECDSA_P521_PRIV))
		return(0);
	if(_overlap(sig, MP_CRYPTO_ECDSA_P521_SIG, priv_out, MP_CRYPTO_ECDSA_P521_PRIV))
		return(0);
	key = p521_hold(&slot, &bn);
	ret = _sign_locked(&bn, priv, priv_out, msg, len, sig);
	p521_drop(slot, key, bn);
	return(ret);
}

/**
 * @return YES when r||s verifies, else NO
 */
mp_bool_t mp_crypto_ecdsa_p521_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_bool_t ret;

	key = p521_hold(&slot, &bn);
	ret = _verify_locked(&bn, pub, msg, len, sig, siglen);
	mp_crypto_bn_clean();
	p521_drop(slot, key, bn);
	return(ret);
}

/**@}*/

#endif
