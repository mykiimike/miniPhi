/* Shared ECDSA body for RFC 5639 Brainpool curves. Included by
 * ecdsa_brainpoolp256r1.c, ecdsa_brainpoolp384r1.c and
 * ecdsa_brainpoolp512r1.c after L, B, the hash, the curve getter and
 * the public names are defined. Same signing path as ECDSA P-384:
 * RFC 6979, Weierstrass points, optional MP_CRYPTO_SCA shares. */

#ifndef L
#error Brainpool ECDSA body needs L, B and the curve parameters
#endif

#define BP_SEED_WIDE (B + 8)
#define BP_SEED_MAX (B + B)

struct _bp_ws {
	unsigned int live;
};
static struct _bp_ws _bp_ws[BP_SLOTS];
MP_CRYPTO_POOL(_bp_pool, BP_SLOTS);

#ifdef BP_ACCOUNT
static unsigned int _bp_held_now;
static unsigned int _bp_held_max;

static void _bp_account_up(void) {
	unsigned int n, m;

	n = __atomic_add_fetch(&_bp_held_now, 1u, __ATOMIC_RELAXED);
	m = __atomic_load_n(&_bp_held_max, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&_bp_held_max, &m, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

static void _bp_account_down(void) {
	__atomic_sub_fetch(&_bp_held_now, 1u, __ATOMIC_RELAXED);
}
#endif

static mp_crypto_lock_t bp_hold(unsigned int *slot, mp_crypto_lock_t *bn) {
	mp_crypto_lock_t key;

	key = mp_crypto_pool_take(&_bp_pool, slot);
	*bn = mp_crypto_bn_enter();
	if(_bp_pool_slots[*slot].depth == 1)
		_bp_ws[*slot].live = 1;
#ifdef BP_ACCOUNT
	if(_bp_pool_slots[*slot].depth == 1)
		_bp_account_up();
#endif
	return(key);
}

static void bp_drop(unsigned int slot, mp_crypto_lock_t key, mp_crypto_lock_t bn) {
#ifdef BP_ACCOUNT
	if(_bp_pool_slots[slot].depth == 1)
		_bp_account_down();
#endif
	if(_bp_pool_slots[slot].depth == 1)
		_bp_ws[slot].live = 0;
	mp_crypto_bn_clean();
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_bp_pool, slot, key);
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

/* One subtract. A field-sized integer is below 2n for this order. */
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

static void hash_int(uint32_t e[L], const uint8_t digest[B]) {
	mp_crypto_bn_from_be(e, L, digest, B);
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

/* Eight rounds always run. The first k in 1..n-1 is the one RFC 6979 returns. */
static void rfc6979(uint32_t k[L], const uint8_t priv[B], const uint8_t digest[B], const uint8_t *extra, unsigned int extralen) {
	uint8_t v[B], K[B], h1[B];
	uint8_t block[B + 1 + B + B + B];
	uint32_t t[L];
	uint32_t taken = 0;
	unsigned int blen;
	int guard;
	int bad = 0;

	if(extralen > B)
		extralen = B;
	mp_crypto_bn_from_be(t, L, digest, B);
	sc_reduce(t, t);
	mp_crypto_bn_to_be(h1, B, t, L);
	memset(v, 0x01, B);
	memset(K, 0x00, B);
	memcpy(block, v, B);
	block[B] = 0x00;
	memcpy(block + B + 1, priv, B);
	memcpy(block + B + 1 + B, h1, B);
	blen = B + 1 + B + B;
	if(extra && extralen) {
		memcpy(block + blen, extra, extralen);
		blen += extralen;
	}
	bad |= mp_crypto_hmac(BP_HMAC, K, B, block, blen, K) != B;
	bad |= mp_crypto_hmac(BP_HMAC, K, B, v, B, v) != B;
	memcpy(block, v, B);
	block[B] = 0x01;
	bad |= mp_crypto_hmac(BP_HMAC, K, B, block, blen, K) != B;
	bad |= mp_crypto_hmac(BP_HMAC, K, B, v, B, v) != B;
	mp_crypto_bn_zero(k, L);
	for(guard = 0; guard < 8; guard++) {
		uint32_t cand[L], tmp[L];
		uint32_t br, ok;

		bad |= mp_crypto_hmac(BP_HMAC, K, B, v, B, v) != B;
		mp_crypto_bn_from_be(cand, L, v, B);
		br = mp_crypto_bn_sub(tmp, cand, curve()->n, L);
		ok = (limb_zero(cand) ^ 1u) & br;
		limb_cmov(k, cand, ok & (taken ^ 1u));
		taken |= ok;
		memcpy(block, v, B);
		block[B] = 0x00;
		bad |= mp_crypto_hmac(BP_HMAC, K, B, block, B + 1, K) != B;
		bad |= mp_crypto_hmac(BP_HMAC, K, B, v, B, v) != B;
		mp_crypto_wipe(cand, sizeof(cand));
		mp_crypto_wipe(tmp, sizeof(tmp));
	}
	if(bad || !mp_ct_public(taken))
		mp_crypto_bn_zero(k, L);
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(K, sizeof(K));
	mp_crypto_wipe(h1, sizeof(h1));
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

	mp_crypto_bn_zero(d, L);
	if(seedlen < BP_SEED_WIDE) {
		mp_crypto_bn_from_be(d, L, seed, B);
		sc_reduce(d, d);
		return;
	}
	take = seedlen > BP_SEED_MAX ? BP_SEED_MAX : seedlen;
	mp_crypto_bn_zero(wide, L + L);
	mp_crypto_bn_from_be(wide, L + L, seed, take);
	mp_crypto_bn_mod(d, wide, L + L, curve()->n, L);
	mp_crypto_wipe(wide, sizeof(wide));
}
#endif

static mp_bool_t _verify_locked(mp_crypto_lock_t *bn, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	const uint8_t *pk = pub;
	const uint8_t *in = sig;
	const mp_crypto_weierstrass_curve_t *c = curve();
	uint8_t digest[B];
	uint8_t u1b[B], u2b[B], xb[B], yb[B];
	uint32_t e[L], r[L], s[L], w[L], u1[L], u2[L], v[L];
	uint32_t bad;
	int ok = 0;

	if(!pub || !sig || siglen != BP_SIG || (len && !msg))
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
	BP_HASH(msg, len, digest);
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
	uint8_t digest[B], kbe[B], extra[B], rx[B], ry[B], pub[BP_PUB];
	uint8_t candidate[BP_SIG];
	uint32_t d[L], k[L], e[L], r[L], s[L], kinv[L], acc[L];
	unsigned int extralen = 0;
	unsigned int ret = 0;

	if(!priv || !priv_out || !sig || (len && !msg))
		goto out;
	if(!load_priv(d, priv))
		goto out;
	BP_HASH(msg, len, digest);
	hash_int(e, digest);
#ifndef BP_DETERMINISTIC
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
#ifdef BP_VERIFY_SIGNED
	if(_public_locked(bn, priv, pub) != TRUE || _verify_locked(bn, pub, msg, len, candidate, sizeof(candidate)) != YES)
		goto out;
#endif
	if(priv_out != priv)
		memcpy(priv_out, priv, BP_PRIV);
	memcpy(sig, candidate, sizeof(candidate));
	ret = BP_SIG;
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
#include "ecdsa_brainpool_sca.c"

static unsigned int _sign_locked(mp_crypto_lock_t *bn, const uint8_t *priv, uint8_t *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_mask_rng_t rng;
	uint8_t digest[B], extra[B], rx[B], ry[B];
	uint8_t x0[B], x1[B], pk[BP_PUB];
	uint8_t candidate[BP_SIG];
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
	BP_HASH(msg, len, digest);
	hash_int(e, digest);
#ifndef BP_DETERMINISTIC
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
#ifdef BP_VERIFY_SIGNED
	if(_verify_locked(bn, pk, msg, len, candidate, sizeof(candidate)) != YES)
		goto out;
#endif
	commit_shares(priv_out, d0, d1, x0, x1, pk);
	memcpy(sig, candidate, sizeof(candidate));
	ret = BP_SIG;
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

mp_ret_t BP_KEYPAIR(const void *seed, unsigned int seedlen, void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_crypto_mask_rng_t rng;
	uint32_t d0[L], d1[L];
	unsigned int n;
	mp_ret_t ret = FALSE;
	int rng_on = 0;

	if(!seed || !priv || !pub || seedlen < B ||
		_overlap(priv, BP_PRIV, pub, BP_PUB))
		return(FALSE);
	key = bp_hold(&slot, &bn);
	if(mp_crypto_mask_start(&rng) != TRUE)
		goto out;
	rng_on = 1;
	n = seedlen < BP_SEED_WIDE ? B : seedlen;
	if(n > BP_SEED_MAX)
		n = BP_SEED_MAX;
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
	bp_drop(slot, key, bn);
	return(ret);
#else
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	uint32_t d[L];
	mp_ret_t ret = FALSE;

	if(!seed || !priv || !pub || seedlen < B ||
		_overlap(priv, BP_PRIV, pub, BP_PUB))
		return(FALSE);
	key = bp_hold(&slot, &bn);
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
	bp_drop(slot, key, bn);
	return(ret);
#endif
}

mp_ret_t BP_PUBLIC(const void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	if(!priv || !pub || _overlap(priv, BP_PRIV, pub, BP_PUB))
		return(FALSE);
	memcpy(pub, (const uint8_t *)priv + (B + B + B + B), BP_PUB);
	return(TRUE);
#else
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_ret_t ret = FALSE;

	if(!priv || !pub || _overlap(priv, BP_PRIV, pub, BP_PUB))
		return(FALSE);
	key = bp_hold(&slot, &bn);
	ret = _public_locked(&bn, priv, pub);
	mp_crypto_bn_clean();
	bp_drop(slot, key, bn);
	return(ret);
#endif
}

mp_ret_t BP_IMPORT(const void *raw, void *priv) {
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
	key = bp_hold(&slot, &bn);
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
	bp_drop(slot, key, bn);
	return(ret);
#else
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	uint32_t d[L];
	mp_ret_t ret = FALSE;

	if(!raw || !priv)
		return(FALSE);
	key = bp_hold(&slot, &bn);
	if(!load_priv(d, raw))
		goto out;
	memmove(priv, raw, B);
	ret = TRUE;
out:
	mp_crypto_wipe(d, sizeof(d));
	bp_drop(slot, key, bn);
	return(ret);
#endif
}

mp_ret_t BP_EXPORT(const void *priv, void *raw) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	uint32_t d0[L], d1[L], d[L];

	if(!priv || !raw || _overlap(priv, BP_PRIV, raw, B))
		return(FALSE);
	key = bp_hold(&slot, &bn);
	memcpy(d0, (const uint8_t *)priv, B);
	memcpy(d1, (const uint8_t *)priv + B, B);
	sc_add(d, d0, d1);
	mp_crypto_bn_to_be(raw, B, d, L);
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_bn_clean();
	bp_drop(slot, key, bn);
	return(TRUE);
#else
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	uint32_t d[L];
	mp_ret_t ret = FALSE;

	if(!priv || !raw || (priv != raw && _overlap(priv, BP_PRIV, raw, B)))
		return(FALSE);
	key = bp_hold(&slot, &bn);
	if(!load_priv(d, priv))
		goto out;
	if(raw != priv)
		memcpy(raw, priv, B);
	ret = TRUE;
out:
	mp_crypto_wipe(d, sizeof(d));
	bp_drop(slot, key, bn);
	return(ret);
#endif
}

unsigned int BP_SIGN(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	unsigned int ret;

	if(!priv || !sig || _overlap(priv, BP_PRIV, sig, BP_SIG))
		return(0);
	key = bp_hold(&slot, &bn);
	ret = _sign_locked(&bn, priv, (uint8_t *)priv, msg, len, sig);
	bp_drop(slot, key, bn);
	return(ret);
}

unsigned int BP_SIGN_TO(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	unsigned int ret;

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	if(_overlap(priv, BP_PRIV, priv_out, BP_PRIV))
		return(0);
	if(_overlap(sig, BP_SIG, priv, BP_PRIV))
		return(0);
	if(_overlap(sig, BP_SIG, priv_out, BP_PRIV))
		return(0);
	key = bp_hold(&slot, &bn);
	ret = _sign_locked(&bn, priv, priv_out, msg, len, sig);
	bp_drop(slot, key, bn);
	return(ret);
}

mp_bool_t BP_VERIFY(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_bool_t ret;

	key = bp_hold(&slot, &bn);
	ret = _verify_locked(&bn, pub, msg, len, sig, siglen);
	mp_crypto_bn_clean();
	bp_drop(slot, key, bn);
	return(ret);
}
