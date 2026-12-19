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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_SM2

#include <crypto/bn.h>
#include <crypto/ct.h>
#include <crypto/lock.h>
#include <crypto/sm3.h>
#include "../../ecc/weierstrass/weierstrass.h"
#ifdef MP_CRYPTO_SCA
	#include <crypto/mask.h>
#endif
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	#include <crypto/rng.h>
#endif

/**
@defgroup mpCommonSm2 SM2

@ingroup mpCommon

@brief SM2 signature on sm2p256v1 (GB/T 32918.2 / GM/T 0003.2)

Points and the public-key check come from the Weierstrass module. The
curve has a = -3, so the engine's a pointer stays NULL. The ordinary
private key is 32 bytes. The signature is r||s, 64 bytes. ZA is
SM3(ENTL || ID || a || b || xG || yG || xA || yA) and e is SM3(ZA || M).
NULL id is the 16-byte default "1234567812345678". The nonce is drawn
from the RNG when that module is present. A missing module or a failed
draw writes nothing. There is no HMAC-SM3 path. With MP_CRYPTO_SCA the
private key is two additive shares, two Boolean shares of its octet
string, and the public key. k is split before use and is not recombined.
R is k0*G + k1*G. The inversion opens (1+d)*b. The signature is written
only after it verifies. No mask entropy writes nothing.

@{
*/

#define L 8
#define B 32
#define _ID_MAX 8191u
#define _K_MAX 64u
#define _K_TRIES 8

static const uint8_t _id_default[16] = {
	'1', '2', '3', '4', '5', '6', '7', '8', '1', '2', '3', '4', '5', '6', '7', '8',
};

/* sm2p256v1. Little-endian limbs, same layout as P-256. a = p-3, left NULL. */
static const uint32_t _sm2_p[L] = {
	0xffffffff, 0xffffffff, 0x00000000, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xfffffffe,
};
static const uint32_t _sm2_n[L] = {
	0x39d54123, 0x53bbf409, 0x21c6052b, 0x7203df6b, 0xffffffff, 0xffffffff, 0xffffffff, 0xfffffffe,
};
static const uint32_t _sm2_b[L] = {
	0x4d940e93, 0xddbcbd41, 0x15ab8f92, 0xf39789f5, 0xcf6509a7, 0x4d5a9e4b, 0x9d9f5e34, 0x28e9fa9e,
};
static const uint32_t _sm2_gx[L] = {
	0x334c74c7, 0x715a4589, 0xf2660be1, 0x8fe30bbf, 0x6a39c994, 0x5f990446, 0x1f198119, 0x32c4ae2c,
};
static const uint32_t _sm2_gy[L] = {
	0x2139f0a0, 0x02df32e5, 0xc62a4740, 0xd0a9877c, 0x6b692153, 0x59bdcee3, 0xf4f6779c, 0xbc3736a2,
};
static const mp_crypto_weierstrass_curve_t _sm2_curve = {
	_sm2_p, _sm2_n, _sm2_b, _sm2_gx, _sm2_gy, 8, 256, 32, NULL,
};

struct _sm2_ws {
	unsigned int live;
};
static struct _sm2_ws _sm2_ws[MP_CRYPTO_SM2_SLOTS];
MP_CRYPTO_POOL(_sm2_pool, MP_CRYPTO_SM2_SLOTS);

#ifdef MP_CRYPTO_SM2_ACCOUNT
static unsigned int _sm2_held_now;
static unsigned int _sm2_held_max;

static void _sm2_account_up(void) {
	unsigned int n, m;

	n = __atomic_add_fetch(&_sm2_held_now, 1u, __ATOMIC_RELAXED);
	m = __atomic_load_n(&_sm2_held_max, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&_sm2_held_max, &m, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

static void _sm2_account_down(void) {
	__atomic_sub_fetch(&_sm2_held_now, 1u, __ATOMIC_RELAXED);
}
#endif

static mp_crypto_lock_t sm2_hold(unsigned int *slot, mp_crypto_lock_t *bn) {
	mp_crypto_lock_t key;

	key = mp_crypto_pool_take(&_sm2_pool, slot);
	*bn = mp_crypto_bn_enter();
	if(_sm2_pool_slots[*slot].depth == 1)
		_sm2_ws[*slot].live = 1;
#ifdef MP_CRYPTO_SM2_ACCOUNT
	if(_sm2_pool_slots[*slot].depth == 1)
		_sm2_account_up();
#endif
	return(key);
}

static void sm2_drop(unsigned int slot, mp_crypto_lock_t key, mp_crypto_lock_t bn) {
#ifdef MP_CRYPTO_SM2_ACCOUNT
	if(_sm2_pool_slots[slot].depth == 1)
		_sm2_account_down();
#endif
	if(_sm2_pool_slots[slot].depth == 1)
		_sm2_ws[slot].live = 0;
	mp_crypto_bn_clean();
	mp_crypto_bn_leave(bn);
	mp_crypto_pool_give(&_sm2_pool, slot, key);
}

static const mp_crypto_weierstrass_curve_t *curve(void) {
	return(&_sm2_curve);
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

/* One subtract. A 256-bit integer is below 2n: n > 2^255. */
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

static void sc_sub(uint32_t *r, const uint32_t *a, const uint32_t *b) {
	mp_crypto_bn_sub_mod(r, a, b, curve()->n, L);
}

static void hash_int(uint32_t e[L], const uint8_t digest[B]) {
	mp_crypto_bn_from_be(e, L, digest, B);
	sc_reduce(e, e);
}

#ifndef MP_CRYPTO_SCA
/* 1 when d is 0, d >= n, or d = n-1. SM2 needs 1+d invertible, so d < n-1. */
static uint32_t scalar_bad(const uint32_t d[L]) {
	uint32_t one[L], sum[L], z;

	mp_crypto_bn_zero(one, L);
	one[0] = 1;
	sc_add(sum, d, one);
	z = limb_zero(d) | (limb_below(d, curve()->n) ^ 1u) | limb_zero(sum);
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(sum, sizeof(sum));
	return(z);
}
#endif

static int _overlap(const void *a, size_t na, const void *b, size_t nb) {
	uintptr_t pa = (uintptr_t)a;
	uintptr_t pb = (uintptr_t)b;

	if(!na || !nb || !a || !b)
		return(0);
	return(pa <= pb ? pb - pa < na : pa - pb < nb);
}

static int _id_ok(const void *id, unsigned int idlen) {
	if(!id)
		return(1);
	return(idlen <= _ID_MAX);
}

/* ZA = SM3(ENTL || ID || a || b || xG || yG || xA || yA). a = p - 3. */
static int _za(uint8_t out[B], const void *id, unsigned int idlen, const uint8_t *pub) {
	mp_crypto_sm3_t ctx;
	uint8_t entl[2], be[B];
	uint32_t el[L], three[L];
	const uint8_t *use = id;
	unsigned int n = idlen;
	unsigned int bits;
	int ok = 0;

	if(!use) {
		use = _id_default;
		n = sizeof(_id_default);
	}
	if(n > _ID_MAX || !pub)
		return(0);
	bits = n << 3;
	entl[0] = (uint8_t)(bits >> 8);
	entl[1] = (uint8_t)bits;
	if(mp_crypto_sm3_init(&ctx) != TRUE)
		return(0);
	if(mp_crypto_sm3_update(&ctx, entl, 2) != TRUE)
		goto out;
	if(n && mp_crypto_sm3_update(&ctx, use, n) != TRUE)
		goto out;
	mp_crypto_bn_zero(three, L);
	three[0] = 3;
	mp_crypto_bn_sub(el, curve()->p, three, L);
	mp_crypto_bn_to_be(be, B, el, L);
	if(mp_crypto_sm3_update(&ctx, be, B) != TRUE)
		goto out;
	mp_crypto_bn_to_be(be, B, curve()->b, L);
	if(mp_crypto_sm3_update(&ctx, be, B) != TRUE)
		goto out;
	mp_crypto_bn_to_be(be, B, curve()->gx, L);
	if(mp_crypto_sm3_update(&ctx, be, B) != TRUE)
		goto out;
	mp_crypto_bn_to_be(be, B, curve()->gy, L);
	if(mp_crypto_sm3_update(&ctx, be, B) != TRUE)
		goto out;
	if(mp_crypto_sm3_update(&ctx, pub, B) != TRUE)
		goto out;
	if(mp_crypto_sm3_update(&ctx, pub + B, B) != TRUE)
		goto out;
	if(mp_crypto_sm3_final(&ctx, out) != TRUE)
		goto out;
	ok = 1;
out:
	if(!ok)
		mp_crypto_wipe(&ctx, sizeof(ctx));
	mp_crypto_wipe(el, sizeof(el));
	mp_crypto_wipe(three, sizeof(three));
	mp_crypto_wipe(be, sizeof(be));
	return(ok);
}

static int _hash_e(uint8_t *za_out, uint8_t e[B], const void *id, unsigned int idlen, const uint8_t *pub, const void *msg, unsigned int len) {
	mp_crypto_sm3_t ctx;
	uint8_t za[B];
	int ok = 0;

	if(!_za(za, id, idlen, pub))
		goto out;
	if(mp_crypto_sm3_init(&ctx) != TRUE)
		goto out;
	if(mp_crypto_sm3_update(&ctx, za, B) != TRUE)
		goto dead;
	if(len && mp_crypto_sm3_update(&ctx, msg, len) != TRUE)
		goto dead;
	if(mp_crypto_sm3_final(&ctx, e) != TRUE)
		goto dead;
	if(za_out)
		memcpy(za_out, za, B);
	mp_ct_public_mem(e, B);
	ok = 1;
	goto out;
dead:
	mp_crypto_wipe(&ctx, sizeof(ctx));
out:
	mp_crypto_wipe(za, sizeof(za));
	return(ok);
}

static mp_bool_t _verify_locked(mp_crypto_lock_t *bn, const void *pub, const void *id, unsigned int idlen, const void *msg, unsigned int len, const uint8_t *e_fixed, const void *sig, unsigned int siglen) {
	const uint8_t *pk = pub;
	const uint8_t *in = sig;
	const mp_crypto_weierstrass_curve_t *c = curve();
	uint8_t digest[B], sb[B], tb[B], xb[B], yb[B];
	uint32_t e[L], r[L], s[L], t[L], v[L], x1[L];
	uint32_t bad;
	int ok = 0;

	if(!pub || !sig || siglen != MP_CRYPTO_SM2_SIG || (len && !msg && !e_fixed) || !_id_ok(id, idlen))
		return(NO);
	mp_crypto_bn_from_be(r, L, in, B);
	mp_crypto_bn_from_be(s, L, in + B, B);
	bad = limb_zero(r) | (limb_below(r, c->n) ^ 1u);
	bad |= limb_zero(s) | (limb_below(s, c->n) ^ 1u);
	sc_add(t, r, s);
	bad |= limb_zero(t);
	mp_crypto_bn_leave(*bn);
	if(mp_ct_public(bad) || mp_crypto_weierstrass_affine_ok(c, pk, pk + B) != YES) {
		*bn = mp_crypto_bn_enter();
		goto out;
	}
	*bn = mp_crypto_bn_enter();
	if(e_fixed)
		memcpy(digest, e_fixed, B);
	else if(!_hash_e(NULL, digest, id, idlen, pk, msg, len))
		goto out;
	hash_int(e, digest);
	mp_crypto_bn_to_be(sb, B, s, L);
	mp_crypto_bn_to_be(tb, B, t, L);
	mp_crypto_bn_leave(*bn);
	if(mp_crypto_weierstrass_lincomb(c, sb, B, tb, B, pk, pk + B, xb, yb) != YES) {
		*bn = mp_crypto_bn_enter();
		goto out;
	}
	*bn = mp_crypto_bn_enter();
	mp_crypto_bn_from_be(x1, L, xb, B);
	sc_reduce(x1, x1);
	sc_add(v, e, x1);
	{
		uint32_t diff = 0;
		int i;

		for(i = 0; i < L; i++)
			diff |= v[i] ^ r[i];
		ok = mp_ct_public(mp_ct_is_zero(diff)) ? 1 : 0;
	}
out:
	mp_crypto_wipe(digest, sizeof(digest));
	mp_crypto_wipe(sb, sizeof(sb));
	mp_crypto_wipe(tb, sizeof(tb));
	mp_crypto_wipe(xb, sizeof(xb));
	mp_crypto_wipe(yb, sizeof(yb));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(v, sizeof(v));
	mp_crypto_wipe(x1, sizeof(x1));
	return(ok ? YES : NO);
}

#ifndef MP_CRYPTO_SCA
static int load_priv(uint32_t d[L], const uint8_t priv[B]) {
	mp_crypto_bn_from_be(d, L, priv, B);
	if(mp_ct_public(scalar_bad(d)))
		return(0);
	return(1);
}

static int k_mod(uint32_t k[L], const uint8_t *be, unsigned int klen) {
	uint32_t wide[L * 2];

	if(!be || !klen || klen > _K_MAX)
		return(0);
	if(klen <= B) {
		mp_crypto_bn_from_be(k, L, be, klen);
		sc_reduce(k, k);
		return(1);
	}
	mp_crypto_bn_zero(wide, L + L);
	mp_crypto_bn_from_be(wide, L + L, be, klen);
	mp_crypto_bn_mod(k, wide, L + L, curve()->n, L);
	mp_crypto_wipe(wide, sizeof(wide));
	return(1);
}

static int k_draw(uint32_t k[L]) {
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	uint8_t raw[B];
	int ok;

	if(mp_crypto_rng_bytes(raw, B) != TRUE) {
		mp_crypto_wipe(raw, sizeof(raw));
		return(0);
	}
	ok = k_mod(k, raw, B);
	mp_crypto_wipe(raw, sizeof(raw));
	return(ok);
#else
	(void)k;
	return(0);
#endif
}

static int mul_g(mp_crypto_lock_t *bn, const uint32_t k[L], uint8_t rx[B], uint8_t ry[B]) {
	uint8_t be[B], gx[B], gy[B];
	int ok;

	mp_crypto_bn_to_be(be, B, k, L);
	mp_crypto_bn_leave(*bn);
	mp_crypto_weierstrass_base(curve(), gx, gy);
	ok = mp_crypto_weierstrass_mul_public(curve(), be, B, gx, gy, rx, ry) == YES;
	*bn = mp_crypto_bn_enter();
	mp_crypto_wipe(be, sizeof(be));
	mp_crypto_wipe(gx, sizeof(gx));
	mp_crypto_wipe(gy, sizeof(gy));
	return(ok);
}

static void seed_mod(uint32_t d[L], const uint8_t *seed, unsigned int seedlen) {
	unsigned int take;
	uint32_t wide[L * 2];

	mp_crypto_bn_zero(d, L);
	if(seedlen < 40) {
		mp_crypto_bn_from_be(d, L, seed, B);
		sc_reduce(d, d);
		return;
	}
	take = seedlen > _K_MAX ? _K_MAX : seedlen;
	mp_crypto_bn_zero(wide, L + L);
	mp_crypto_bn_from_be(wide, L + L, seed, take);
	mp_crypto_bn_mod(d, wide, L + L, curve()->n, L);
	mp_crypto_wipe(wide, sizeof(wide));
}

static unsigned int _sign_locked(mp_crypto_lock_t *bn, const uint8_t *priv, uint8_t *priv_out, const void *id, unsigned int idlen, const void *msg, unsigned int len, const uint8_t *e_fixed, const uint8_t *k_fixed, unsigned int klen, uint8_t *sig) {
	uint8_t digest[B], rx[B], ry[B], pub[MP_CRYPTO_SM2_PUB];
	uint8_t candidate[MP_CRYPTO_SM2_SIG];
	uint32_t d[L], k[L], e[L], r[L], s[L], rd[L], num[L], inv[L], one[L], rk[L];
	int fixed = k_fixed != NULL;
	int got = 0;
	int guard;
	unsigned int ret = 0;

	if(!priv || !priv_out || !sig || (len && !msg && !e_fixed) || !_id_ok(id, idlen))
		goto out;
	if(fixed && (!klen || klen > _K_MAX))
		goto out;
	if(!load_priv(d, priv))
		goto out;
	if(!mul_g(bn, d, pub, pub + B))
		goto out;
	mp_ct_public_mem(pub, sizeof(pub));
	if(e_fixed) {
		memcpy(digest, e_fixed, B);
		mp_ct_public_mem(digest, B);
	}
	else if(!_hash_e(NULL, digest, id, idlen, pub, msg, len))
		goto out;
	hash_int(e, digest);
	if(fixed && !k_mod(k, k_fixed, klen))
		goto out;
	for(guard = 0; guard < (fixed ? 1 : _K_TRIES); guard++) {
		if(!fixed && !k_draw(k))
			goto out;
		if(mp_ct_public(limb_zero(k))) {
			if(fixed)
				goto out;
			continue;
		}
		if(!mul_g(bn, k, rx, ry)) {
			if(fixed)
				goto out;
			continue;
		}
		mp_crypto_bn_from_be(r, L, rx, B);
		sc_reduce(r, r);
		sc_add(r, r, e);
		mp_crypto_bn_zero(one, L);
		one[0] = 1;
		sc_add(one, d, one);
		if(mp_crypto_bn_modinv(inv, one, curve()->n, L) != TRUE)
			mp_crypto_bn_zero(inv, L);
		sc_mul(rd, r, d);
		sc_sub(num, k, rd);
		sc_mul(s, inv, num);
		sc_add(rk, r, k);
		mp_ct_public_mem(r, sizeof(r));
		mp_ct_public_mem(s, sizeof(s));
		if(mp_ct_public(limb_zero(r) | limb_zero(s) | limb_zero(rk))) {
			if(fixed)
				goto out;
			continue;
		}
		mp_crypto_bn_to_be(candidate, B, r, L);
		mp_crypto_bn_to_be(candidate + B, B, s, L);
		got = 1;
		break;
	}
	if(!got)
		goto out;
	if(e_fixed) {
		if(_verify_locked(bn, pub, NULL, 0, NULL, 0, digest, candidate, sizeof(candidate)) != YES)
			goto out;
	}
	else if(_verify_locked(bn, pub, id, idlen, msg, len, NULL, candidate, sizeof(candidate)) != YES)
		goto out;
	if(priv_out != priv)
		memcpy(priv_out, priv, MP_CRYPTO_SM2_PRIV);
	memcpy(sig, candidate, sizeof(candidate));
	ret = MP_CRYPTO_SM2_SIG;
out:
	mp_crypto_wipe(candidate, sizeof(candidate));
	mp_crypto_wipe(digest, sizeof(digest));
	mp_crypto_wipe(rx, sizeof(rx));
	mp_crypto_wipe(ry, sizeof(ry));
	mp_crypto_wipe(pub, sizeof(pub));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(k, sizeof(k));
	mp_crypto_wipe(e, sizeof(e));
	mp_crypto_wipe(r, sizeof(r));
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(rd, sizeof(rd));
	mp_crypto_wipe(num, sizeof(num));
	mp_crypto_wipe(inv, sizeof(inv));
	mp_crypto_wipe(one, sizeof(one));
	mp_crypto_wipe(rk, sizeof(rk));
	mp_crypto_bn_clean();
	return(ret);
}
#endif

#ifdef MP_CRYPTO_SCA
#include "sm2_sca.c"

static int k_draw_shares(mp_crypto_mask_rng_t *rng, uint32_t k0[L], uint32_t k1[L]) {
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	uint8_t raw[B];
	int ok;

	if(mp_crypto_rng_bytes(raw, B) != TRUE) {
		mp_crypto_wipe(raw, sizeof(raw));
		return(0);
	}
	ok = reduce_be(rng, k0, k1, raw, B);
	mp_crypto_wipe(raw, sizeof(raw));
	return(ok);
#else
	(void)rng;
	(void)k0;
	(void)k1;
	return(0);
#endif
}

static unsigned int _sign_locked(mp_crypto_lock_t *bn, const uint8_t *priv, uint8_t *priv_out, const void *id, unsigned int idlen, const void *msg, unsigned int len, const uint8_t *e_fixed, const uint8_t *k_fixed, unsigned int klen, uint8_t *sig) {
	mp_crypto_mask_rng_t rng;
	uint8_t digest[B], rx[B], ry[B];
	uint8_t x0[B], x1[B], pk[MP_CRYPTO_SM2_PUB];
	uint8_t candidate[MP_CRYPTO_SM2_SIG];
	uint32_t d0[L], d1[L], k0[L], k1[L], e[L], r[L], s[L];
	int fixed = k_fixed != NULL;
	int got = 0;
	int guard;
	int rng_on = 0;
	unsigned int ret = 0;

	if(!priv || !priv_out || !sig || (len && !msg && !e_fixed) || !_id_ok(id, idlen))
		goto out;
	if(fixed && (!klen || klen > _K_MAX))
		goto out;
	if(mp_crypto_mask_start(&rng) != TRUE)
		goto out;
	rng_on = 1;
	load_shares(priv, d0, d1, x0, x1, pk);
	mp_ct_public_mem(pk, sizeof(pk));
	if(be_shares_zero(&rng, x0, x1) || mp_ct_public(shares_nm1(d0, d1)))
		goto out;
	shares_refresh(&rng, d0, d1, x0, x1);
	if(e_fixed) {
		memcpy(digest, e_fixed, B);
		mp_ct_public_mem(digest, B);
	}
	else if(!_hash_e(NULL, digest, id, idlen, pk, msg, len))
		goto out;
	hash_int(e, digest);
	if(fixed && !reduce_be(&rng, k0, k1, k_fixed, klen))
		goto out;
	for(guard = 0; guard < (fixed ? 1 : _K_TRIES); guard++) {
		int point;

		if(!fixed && !k_draw_shares(&rng, k0, k1))
			goto out;
		mp_crypto_bn_leave(*bn);
		point = mp_crypto_weierstrass_base_shares(curve(), k0, k1, &rng, rx, ry) == YES;
		*bn = mp_crypto_bn_enter();
		if(!point) {
			if(fixed)
				goto out;
			continue;
		}
		mp_crypto_bn_from_be(r, L, rx, B);
		sc_reduce(r, r);
		sc_add(r, r, e);
		mp_ct_public_mem(r, sizeof(r));
		if(mp_ct_public(limb_zero(r))) {
			if(fixed)
				goto out;
			continue;
		}
		s_blinded(s, k0, k1, r, d0, d1, &rng);
		mp_ct_public_mem(s, sizeof(s));
		if(mp_ct_public(limb_zero(s))) {
			if(fixed)
				goto out;
			continue;
		}
		mp_crypto_bn_to_be(candidate, B, r, L);
		mp_crypto_bn_to_be(candidate + B, B, s, L);
		got = 1;
		break;
	}
	if(!got)
		goto out;
	if(e_fixed) {
		if(_verify_locked(bn, pk, NULL, 0, NULL, 0, digest, candidate, sizeof(candidate)) != YES)
			goto out;
	}
	else if(_verify_locked(bn, pk, id, idlen, msg, len, NULL, candidate, sizeof(candidate)) != YES)
		goto out;
	commit_shares(priv_out, d0, d1, x0, x1, pk);
	memcpy(sig, candidate, sizeof(candidate));
	ret = MP_CRYPTO_SM2_SIG;
out:
	if(rng_on)
		mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(candidate, sizeof(candidate));
	mp_crypto_wipe(digest, sizeof(digest));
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

static unsigned int _sign_go(const void *priv, void *priv_out, const void *id, unsigned int idlen, const void *msg, unsigned int len, const uint8_t *e_fixed, const void *k, unsigned int klen, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	unsigned int ret;

	key = sm2_hold(&slot, &bn);
	ret = _sign_locked(&bn, priv, priv_out, id, idlen, msg, len, e_fixed, k, klen, sig);
	sm2_drop(slot, key, bn);
	return(ret);
}

/**
 * @param[in] seed at least 32 bytes
 * @param[out] priv MP_CRYPTO_SM2_PRIV bytes
 * @param[out] pub MP_CRYPTO_SM2_PUB bytes
 * @return TRUE, or FALSE when the seed is short, the scalar is not in
 * 1..n-2, the outputs overlap, or mask entropy is missing
 */
mp_ret_t mp_crypto_sm2_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_crypto_mask_rng_t rng;
	uint32_t d0[L], d1[L];
	unsigned int n;
	mp_ret_t ret = FALSE;
	int rng_on = 0;

	if(!seed || !priv || !pub || seedlen < B ||
		_overlap(priv, MP_CRYPTO_SM2_PRIV, pub, MP_CRYPTO_SM2_PUB))
		return(FALSE);
	key = sm2_hold(&slot, &bn);
	if(mp_crypto_mask_start(&rng) != TRUE)
		goto out;
	rng_on = 1;
	n = seedlen < 40u ? B : seedlen;
	if(n > _K_MAX)
		n = _K_MAX;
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
	sm2_drop(slot, key, bn);
	return(ret);
#else
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	uint32_t d[L];
	mp_ret_t ret = FALSE;

	if(!seed || !priv || !pub || seedlen < B ||
		_overlap(priv, MP_CRYPTO_SM2_PRIV, pub, MP_CRYPTO_SM2_PUB))
		return(FALSE);
	key = sm2_hold(&slot, &bn);
	seed_mod(d, seed, seedlen);
	if(mp_ct_public(scalar_bad(d)))
		goto out;
	mp_crypto_bn_to_be(priv, B, d, L);
	if(!mul_g(&bn, d, pub, (uint8_t *)pub + B)) {
		mp_crypto_wipe(priv, B);
		goto out;
	}
	mp_ct_public_mem(pub, MP_CRYPTO_SM2_PUB);
	ret = TRUE;
out:
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_bn_clean();
	sm2_drop(slot, key, bn);
	return(ret);
#endif
}

/**
 * @param[in] priv MP_CRYPTO_SM2_PRIV bytes, not overlapping sig
 * @param[out] sig 64 bytes
 * @return 64, or 0 on failure. Failure writes nothing.
 */
unsigned int mp_crypto_sm2_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	if(!priv || !sig || _overlap(priv, MP_CRYPTO_SM2_PRIV, sig, MP_CRYPTO_SM2_SIG))
		return(0);
	return(_sign_go(priv, (void *)priv, NULL, 0, msg, len, NULL, NULL, 0, sig));
}

/**
 * @param[in] priv MP_CRYPTO_SM2_PRIV bytes
 * @param[out] priv_out MP_CRYPTO_SM2_PRIV bytes, not overlapping priv or sig
 * @return 64, or 0 when the buffers overlap, the key is unusable, the RNG
 * or mask entropy is missing, or the signature check fails
 */
unsigned int mp_crypto_sm2_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	if(_overlap(priv, MP_CRYPTO_SM2_PRIV, priv_out, MP_CRYPTO_SM2_PRIV))
		return(0);
	if(_overlap(sig, MP_CRYPTO_SM2_SIG, priv, MP_CRYPTO_SM2_PRIV))
		return(0);
	if(_overlap(sig, MP_CRYPTO_SM2_SIG, priv_out, MP_CRYPTO_SM2_PRIV))
		return(0);
	return(_sign_go(priv, priv_out, NULL, 0, msg, len, NULL, NULL, 0, sig));
}

/**
 * @param[in] id NULL for the default identity
 * @return 64, or 0 on failure. Failure writes nothing.
 */
unsigned int mp_crypto_sm2_sign_id(const void *priv, const void *id, unsigned int idlen, const void *msg, unsigned int len, uint8_t *sig) {
	if(!priv || !sig || _overlap(priv, MP_CRYPTO_SM2_PRIV, sig, MP_CRYPTO_SM2_SIG))
		return(0);
	return(_sign_go(priv, (void *)priv, id, idlen, msg, len, NULL, NULL, 0, sig));
}

/**
 * @param[in] k big-endian nonce, 1..64 bytes, reduced mod n
 * @return 64, or 0 on failure. Failure writes nothing.
 */
unsigned int mp_crypto_sm2_sign_k(const void *priv, const void *id, unsigned int idlen, const void *msg, unsigned int len, const void *k, unsigned int klen, uint8_t *sig) {
	if(!priv || !sig || !k || _overlap(priv, MP_CRYPTO_SM2_PRIV, sig, MP_CRYPTO_SM2_SIG))
		return(0);
	return(_sign_go(priv, (void *)priv, id, idlen, msg, len, NULL, k, klen, sig));
}

/**
 * @return YES when r||s verifies under the default identity, else NO
 */
mp_bool_t mp_crypto_sm2_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	return(mp_crypto_sm2_verify_id(pub, NULL, 0, msg, len, sig, siglen));
}

/**
 * @param[in] id NULL for the default identity
 * @return YES when r||s verifies, else NO
 */
mp_bool_t mp_crypto_sm2_verify_id(const void *pub, const void *id, unsigned int idlen, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_bool_t ret;

	key = sm2_hold(&slot, &bn);
	ret = _verify_locked(&bn, pub, id, idlen, msg, len, NULL, sig, siglen);
	mp_crypto_bn_clean();
	sm2_drop(slot, key, bn);
	return(ret);
}

#ifdef MP_CRYPTO_SM2_TEST
static int sm2_test_hash(const uint8_t *pub, const void *id, unsigned int idlen, const void *msg, unsigned int len, uint8_t za[B], uint8_t e[B]) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	int ok;

	key = sm2_hold(&slot, &bn);
	ok = _hash_e(za, e, id, idlen, pub, msg, len);
	sm2_drop(slot, key, bn);
	return(ok);
}

static unsigned int sm2_test_sign_e(const void *priv, const uint8_t e[B], const void *k, unsigned int klen, uint8_t *sig) {
	return(_sign_go(priv, (void *)priv, NULL, 0, NULL, 0, e, k, klen, sig));
}

static mp_bool_t sm2_test_verify_e(const void *pub, const uint8_t e[B], const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_bool_t ret;

	key = sm2_hold(&slot, &bn);
	ret = _verify_locked(&bn, pub, NULL, 0, NULL, 0, e, sig, siglen);
	mp_crypto_bn_clean();
	sm2_drop(slot, key, bn);
	return(ret);
}
#endif

/**@}*/

#endif
