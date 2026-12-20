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

#ifdef SUPPORT_COMMON_CRYPTO_KEM_RSAKEM

#if MP_CRYPTO_RSAKEM_KDF2 && !defined(SUPPORT_COMMON_CRYPTO_HASH_SHA256)
	#error MP_CRYPTO_RSAKEM_KDF2 needs SHA-256
#endif

#ifndef SUPPORT_COMMON_CRYPTO_CT
#define SUPPORT_COMMON_CRYPTO_CT
#include <crypto/ct.h>
#undef SUPPORT_COMMON_CRYPTO_CT
#else
#include <crypto/ct.h>
#endif

#ifdef MP_CRYPTO_SCA
#ifndef SUPPORT_COMMON_CRYPTO_MASK
#define SUPPORT_COMMON_CRYPTO_MASK
#include <crypto/mask.h>
#undef SUPPORT_COMMON_CRYPTO_MASK
#else
#include <crypto/mask.h>
#endif
#endif

/**
@defgroup mpCommonRsakem RSA-KEM

@ingroup mpCommon

@brief RSA-KEM. The default KDF is SHAKE-256, not KDF2

RFC 5990 and ISO/IEC 18033-2 define RSA-KEM with KDF2 or KDF3 over a SHA-2
hash. The default here is not that. The ciphertext is still z^e mod n,
e = 65537, and z is one modulus of big-endian bytes in [1, n). The shared
secret is 32 bytes of SHAKE-256 over those same bytes. That KDF is what
existing peers verify, so it stays unless MP_CRYPTO_RSAKEM_KDF2 is set.
That option (default 0, in the RSA-KEM header) selects KDF2 with SHA-256:
Hash(Z || I2OSP(i, 4)) for i starting at 1. The secret is one hash long, so
the counter is the single word 00 00 00 01. Implicit rejection stays
SHAKE-256 of the ciphertext either way. Decapsulation is the CRT. After it,
z^e mod n is compared with the ciphertext and a mismatch takes the same
implicit-rejection path as an out-of-range ciphertext: the CRT still runs,
and the output is replaced. MP_CRYPTO_RSA_BLINDING (the RSA setting, default
on) blinds the base the same way as signing; a missing RNG then returns NO.
The CRT exponents are blinded on every decapsulation, whether or not the
base is. The private key stores d mod lambda(n); decapsulation does not
exponentiate that d. It uses dp = d mod (p-1) and dq = d mod (q-1), and each
call replaces them with dp + m1*(p-1) and dq + m2*(q-1). m1 and m2 are 64-bit
masks with the high word forced nonzero, so each is at least 2^32. The
exponentiation scans len(p)+64 bits (64 extra bits per half: about 4% at
3072, about 3% at 4096). Without MP_CRYPTO_SCA the masks come from
mp_crypto_rng_bytes. A failed draw returns NO and does not write the shared
secret, the same as a failed base-blind draw, including when base blinding
is off. MP_CRYPTO_SCA ignores the base-blinding setting and draws r, m1 and
m2 from one mask generator. mp_crypto_mask_start failing returns NO and does
not write the shared secret. Generated RSA primes are 3 (mod 4), so v2(p-1)
is 1 and the multiple of (p-1) hides every bit of dp except the lowest,
which is 1 because e is odd. Any exponent congruent to dp modulo (p-1)
shares the bits below a higher valuation. Cancelling an additive tweak
with a second exponentiation would reveal the tweak, and base blinding
does not change the exponent bits, so an old key with v2(p-1) > 1 still
exposes those bits of dp. Keys are not rewritten. The private key is only read. Key generation
is the RSA one and is not blinded. Encapsulation, which is a public
exponentiation, is unchanged apart from the KDF option, and so is the fuse
path. The exponentiation time follows the width of the exponents, not which
bits are set. MP_CRYPTO_RSA_KEM_SLOTS workspaces sit below. A caller waits when every one is held. Encapsulation and decapsulation take a workspace, then the bignum scratch. Key generation holds a workspace and calls RSA, which takes its own workspace and then the bignum scratch.

@{
*/

#define _WP MP_CRYPTO_RSA_WPRIME
#define _WM MP_CRYPTO_RSA_WMOD
#define _E 65537u

/* One encapsulation or decapsulation. The slot index is public.
 * Key generation does not use this scratch: it holds a slot, then calls
 * mp_crypto_rsa_keypair, which takes an RSA workspace and then the bignum
 * scratch. Order is this pool, the RSA pool, BN. Encapsulation and
 * decapsulation take this pool and then BN, and do not call RSA. */
struct _rsakem_ws {
	uint32_t p[_WP], q[_WP], dp[_WP], dq[_WP], qinv[_WP];
	uint32_t m1[_WP], m2[_WP], h[_WP], tt[_WP];
	uint32_t n[_WM], wide[_WM], acc[_WM], one[_WM];
	uint32_t prod[_WM * 2], blind[_WM];
	uint8_t raw[MP_CRYPTO_RSA_MODULUS];
	uint8_t noise[MP_CRYPTO_RSA_MODULUS];
	uint8_t ss[32], rej[32];
	int rng_fail;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t sca_rng;
	int sca_live;
#endif
};

static struct _rsakem_ws _rsakem_ws[MP_CRYPTO_RSA_KEM_SLOTS];
MP_CRYPTO_POOL(_rsakem_pool, MP_CRYPTO_RSA_KEM_SLOTS);

#ifdef MP_CRYPTO_RSA_TEST
static unsigned int _rsakem_holders;
static unsigned int _rsakem_max_holders;
#endif

static mp_crypto_lock_t _rsakem_take(unsigned int *slot) {
	mp_crypto_lock_t key;

	key = mp_crypto_pool_take(&_rsakem_pool, slot);
#ifdef MP_CRYPTO_RSA_TEST
	{
		unsigned int h = __atomic_add_fetch(&_rsakem_holders, 1u, __ATOMIC_RELAXED);
		unsigned int m = __atomic_load_n(&_rsakem_max_holders, __ATOMIC_RELAXED);

		while(h > m && !__atomic_compare_exchange_n(&_rsakem_max_holders, &m, h, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
			;
	}
#endif
	return(key);
}

static void _rsakem_give(unsigned int slot, mp_crypto_lock_t key) {
#ifdef MP_CRYPTO_RSA_TEST
	__atomic_sub_fetch(&_rsakem_holders, 1u, __ATOMIC_RELAXED);
#endif
	mp_crypto_pool_give(&_rsakem_pool, slot, key);
}

#ifdef MP_CRYPTO_SCA
static int _sca_begin(struct _rsakem_ws *ws) {
	if(mp_crypto_mask_start(&ws->sca_rng) != TRUE)
		return(0);
	ws->sca_live = 1;
	return(1);
}

static void _sca_end(struct _rsakem_ws *ws) {
	if(ws->sca_live)
		mp_crypto_mask_stop(&ws->sca_rng);
	ws->sca_live = 0;
}

#endif

static void _wipe(struct _rsakem_ws *ws) {
	mp_crypto_wipe(ws->p, sizeof(ws->p));
	mp_crypto_wipe(ws->q, sizeof(ws->q));
	mp_crypto_wipe(ws->dp, sizeof(ws->dp));
	mp_crypto_wipe(ws->dq, sizeof(ws->dq));
	mp_crypto_wipe(ws->qinv, sizeof(ws->qinv));
	mp_crypto_wipe(ws->m1, sizeof(ws->m1));
	mp_crypto_wipe(ws->m2, sizeof(ws->m2));
	mp_crypto_wipe(ws->h, sizeof(ws->h));
	mp_crypto_wipe(ws->tt, sizeof(ws->tt));
	mp_crypto_wipe(ws->n, sizeof(ws->n));
	mp_crypto_wipe(ws->wide, sizeof(ws->wide));
	mp_crypto_wipe(ws->acc, sizeof(ws->acc));
	mp_crypto_wipe(ws->one, sizeof(ws->one));
	mp_crypto_wipe(ws->prod, sizeof(ws->prod));
	mp_crypto_wipe(ws->blind, sizeof(ws->blind));
	mp_crypto_wipe(ws->raw, sizeof(ws->raw));
	mp_crypto_wipe(ws->noise, sizeof(ws->noise));
	mp_crypto_wipe(ws->ss, sizeof(ws->ss));
	mp_crypto_wipe(ws->rej, sizeof(ws->rej));
#ifdef MP_CRYPTO_SCA
	_sca_end(ws);
#endif
	mp_crypto_bn_clean();
}

static void _load_prime(uint32_t *a, const uint8_t *be) {
	mp_crypto_bn_from_be(a, _WP, be, MP_CRYPTO_RSA_PRIME);
}

static uint32_t _word_add(uint32_t *r, uint32_t a, uint32_t b) {
	uint32_t slo = (a & 0xFFFFu) + (b & 0xFFFFu);
	uint32_t shi = (a >> 16) + (b >> 16) + (slo >> 16);

	*r = (slo & 0xFFFFu) | ((shi & 0xFFFFu) << 16);
	return(shi >> 16);
}

static int _blind_on(void) {
#ifdef MP_CRYPTO_SCA
	/* Mandatory. MP_CRYPTO_RSA_BLINDING does not turn it off. */
	return(1);
#else
#ifdef MP_CRYPTO_RSA_BLINDING
	return(1);
#else
	return(0);
#endif
#endif
}

#ifndef MP_CRYPTO_SCA
static int _bytes(uint8_t *dst, unsigned int len) {
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	return(mp_crypto_rng_bytes(dst, len) == TRUE);
#else
	(void)dst;
	(void)len;
	return(0);
#endif
}
#endif

/* High word forced nonzero, so the mask is at least 2^32 and at most 64 bits.
 * 0 when the draw fails. */
static int _mask64(struct _rsakem_ws *ws, uint32_t mask[2]) {
#ifdef MP_CRYPTO_SCA
	if(!ws->sca_live)
		return(0);
	mask[0] = mp_crypto_mask_word(&ws->sca_rng);
	mask[1] = mp_crypto_mask_word(&ws->sca_rng);
#else
	uint8_t b[8];

	(void)ws;
	if(!_bytes(b, sizeof(b)))
		return(0);
	mask[0] = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
	mask[1] = (uint32_t)b[4] | ((uint32_t)b[5] << 8) | ((uint32_t)b[6] << 16) | ((uint32_t)b[7] << 24);
	mp_crypto_wipe(b, sizeof(b));
#endif
	mask[1] |= mp_ct_is_zero(mask[1]);
	return(1);
}

/* 1 when both halves finished, 0 when an exponentiation refused, -1 when no
 * mask was drawn. A missing mask fails closed, same as a missing base blind:
 * the caller must not write a rejection secret for that. */
static int _private_exp(struct _rsakem_ws *ws) {
	uint32_t m1s[2];
	uint32_t m2s[2];
	int ok = 1;

	if(!_mask64(ws, m1s) || !_mask64(ws, m2s)) {
		mp_crypto_wipe(m1s, sizeof(m1s));
		mp_crypto_wipe(m2s, sizeof(m2s));
		return(-1);
	}
	if(mp_crypto_bn_modexp_blind(ws->m1, ws->m1, ws->dp, ws->p, _WP, m1s[0], m1s[1]) != TRUE)
		ok = 0;
	if(mp_crypto_bn_modexp_blind(ws->m2, ws->m2, ws->dq, ws->q, _WP, m2s[0], m2s[1]) != TRUE)
		ok = 0;
	mp_crypto_wipe(m1s, sizeof(m1s));
	mp_crypto_wipe(m2s, sizeof(m2s));
	return(ok);
}

/* Under MP_CRYPTO_SCA, r comes from the generator started for this decapsulation. */
static int _blind_bytes(struct _rsakem_ws *ws, uint8_t *dst, unsigned int len) {
#ifdef MP_CRYPTO_SCA
	if(!ws->sca_live)
		return(0);
	mp_crypto_mask_fill(&ws->sca_rng, dst, len);
	return(1);
#else
	(void)ws;
	return(_bytes(dst, len));
#endif
}

/* r = 1 when the draw is 0 or shares a factor with n. The draw is secret. */
static void _force_one(uint32_t *a, uint32_t bad) {
	uint32_t m = mp_ct_mask(mp_ct_neq(bad, 0));
	int i;

	a[0] = (a[0] & ~m) | (1u & m);
	for(i = 1; i < _WM; i++)
		a[i] &= ~m;
}

/* m <- m * r^e mod n, r saved in ws->blind. */
static int _apply_blind(struct _rsakem_ws *ws, uint32_t *m) {
	uint32_t e = _E;
	uint32_t zero = 0;

	if(!_blind_bytes(ws, ws->noise, MP_CRYPTO_RSA_MODULUS))
		return(0);
	mp_crypto_bn_from_be(ws->blind, _WM, ws->noise, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_mod(ws->blind, ws->blind, _WM, ws->n, _WM);
	mp_crypto_bn_mod(ws->m1, ws->blind, _WM, ws->p, _WP);
	mp_crypto_bn_mod(ws->m2, ws->blind, _WM, ws->q, _WP);
	zero |= (uint32_t)mp_crypto_bn_is_zero_ct(ws->blind, _WM);
	zero |= (uint32_t)mp_crypto_bn_is_zero_ct(ws->m1, _WP);
	zero |= (uint32_t)mp_crypto_bn_is_zero_ct(ws->m2, _WP);
	_force_one(ws->blind, zero);
	if(mp_crypto_bn_modexp(ws->wide, ws->blind, &e, 1, ws->n, _WM) != TRUE)
		return(0);
	mp_crypto_bn_mul(ws->prod, m, ws->wide, _WM);
	mp_crypto_bn_mod(m, ws->prod, _WM * 2, ws->n, _WM);
	return(1);
}

static int _unblind(struct _rsakem_ws *ws, uint32_t *s) {
	if(mp_crypto_bn_modinv(ws->acc, ws->blind, ws->n, _WM) != TRUE)
		return(0);
	mp_crypto_bn_mul(ws->prod, s, ws->acc, _WM);
	mp_crypto_bn_mod(s, ws->prod, _WM * 2, ws->n, _WM);
	return(1);
}

static void _kdf(uint8_t ss[32], const uint8_t *z) {
#if MP_CRYPTO_RSAKEM_KDF2
	/* One SHA-256 block: the secret is 32 bytes and hLen is 32, so counter i = 1. */
	mp_crypto_sha256_t ctx;
	uint8_t ctr[4];

	ctr[0] = 0;
	ctr[1] = 0;
	ctr[2] = 0;
	ctr[3] = 1;
	mp_crypto_sha256_init(&ctx);
	mp_crypto_sha256_update(&ctx, z, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_sha256_update(&ctx, ctr, 4);
	mp_crypto_sha256_final(&ctx, ss);
	mp_crypto_wipe(&ctx, sizeof(ctx));
	mp_crypto_wipe(ctr, sizeof(ctr));
#else
	mp_crypto_shake256(ss, 32, z, MP_CRYPTO_RSA_MODULUS);
#endif
}

/**
 * z = c^d mod n through the CRT. Always writes one modulus.
 * Returns a nonzero value when a prime is even, the representative falls
 * outside [0, n), or z^e mod n is not orig. Sets ws->rng_fail when blinding
 * is on and the draw fails; z is then zeros.
 */
static uint32_t _crt(struct _rsakem_ws *ws, uint8_t *z, const uint8_t *priv, const uint8_t *base, const uint8_t *orig) {
	const uint8_t *key = priv;
	uint32_t carry, bad = 0;
	uint32_t e;
	int i;

	ws->rng_fail = 0;
#ifdef MP_CRYPTO_SCA
	if(!_sca_begin(ws)) {
		ws->rng_fail = 1;
		mp_crypto_bn_zero(ws->wide, _WM);
		mp_crypto_bn_to_be(z, MP_CRYPTO_RSA_MODULUS, ws->wide, _WM);
		return(1);
	}
#endif
	mp_crypto_bn_from_be(ws->acc, _WM, base, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_from_be(ws->n, _WM, key, MP_CRYPTO_RSA_MODULUS);
	_load_prime(ws->p, key + MP_CRYPTO_RSA_OFF_P);
	_load_prime(ws->q, key + MP_CRYPTO_RSA_OFF_Q);
	_load_prime(ws->dp, key + MP_CRYPTO_RSA_OFF_DP);
	_load_prime(ws->dq, key + MP_CRYPTO_RSA_OFF_DQ);
	_load_prime(ws->qinv, key + MP_CRYPTO_RSA_OFF_QINV);
	if(_blind_on() && !_apply_blind(ws, ws->acc)) {
		ws->rng_fail = 1;
		mp_crypto_bn_zero(ws->wide, _WM);
		mp_crypto_bn_to_be(z, MP_CRYPTO_RSA_MODULUS, ws->wide, _WM);
		return(1);
	}
	mp_crypto_bn_mod(ws->m1, ws->acc, _WM, ws->p, _WP);
	mp_crypto_bn_mod(ws->m2, ws->acc, _WM, ws->q, _WP);
	{
		int pe = _private_exp(ws);

		/* No mask: same as a failed base blind. Do not fall through to a rejection secret. */
		if(pe < 0) {
			ws->rng_fail = 1;
			mp_crypto_bn_zero(ws->wide, _WM);
			mp_crypto_bn_to_be(z, MP_CRYPTO_RSA_MODULUS, ws->wide, _WM);
			return(1);
		}
		bad |= (uint32_t)(pe != 1);
	}
	/* Garner: h = qinv * (m1 - m2) mod p, then z = m2 + h*q.
	 * Base blinding has replaced the ciphertext with c*r^e, so each residue
	 * is the private one times a fresh r. The subtraction and the multiply
	 * by qinv are not a fixed function of the key and of the ciphertext
	 * alone. Exponent blinding does not change the residues. The z^e == c
	 * check below still runs on the unblinded integer. */
	mp_crypto_bn_mod(ws->tt, ws->m2, _WP, ws->p, _WP);
	mp_crypto_bn_sub_mod(ws->h, ws->m1, ws->tt, ws->p, _WP);
	mp_crypto_bn_mul(ws->wide, ws->h, ws->qinv, _WP);
	mp_crypto_bn_mod(ws->h, ws->wide, _WM, ws->p, _WP);
	mp_crypto_bn_mul(ws->wide, ws->h, ws->q, _WP);
	carry = mp_crypto_bn_add(ws->wide, ws->wide, ws->m2, _WP);
	for(i = _WP; i < _WM; i++)
		carry = _word_add(&ws->wide[i], ws->wide[i], carry);
	bad |= carry | mp_crypto_bn_ge_ct(ws->wide, ws->n, _WM);
	if(_blind_on() && !_unblind(ws, ws->wide))
		bad |= 1u;
	e = _E;
	if(mp_crypto_bn_modexp(ws->acc, ws->wide, &e, 1, ws->n, _WM) != TRUE)
		bad |= 1u;
	else {
		mp_crypto_bn_from_be(ws->one, _WM, orig, MP_CRYPTO_RSA_MODULUS);
		bad |= mp_ct_memneq(ws->acc, ws->one, _WM * (unsigned)sizeof(uint32_t));
	}
	mp_crypto_bn_zero(ws->one, _WM);
	ws->one[0] = 1;
	mp_crypto_bn_cmov(ws->wide, ws->one, _WM, mp_ct_neq(bad, 0));
	mp_crypto_bn_to_be(z, MP_CRYPTO_RSA_MODULUS, ws->wide, _WM);
	return(mp_ct_neq(bad, 0));
}

static mp_ret_t _rsakem_keypair_locked(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	return(mp_crypto_rsa_keypair(seed, seedlen, priv, pub));
}


/**
 * @brief Build an RSA key pair
 * @param[in] seed At least 32 bytes
 * @param[in] seedlen Length of seed
 * @param[out] priv The RSA private layout
 * @param[in] privsize Bytes available at priv, at least MP_CRYPTO_RSAKEM_PRIV
 * @param[out] pub The RSA public layout
 * @param[in] pubsize Bytes available at pub, at least MP_CRYPTO_RSAKEM_PUB
 * @return FALSE when the seed is short or no prime shows up
 */
mp_ret_t mp_crypto_rsakem_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_ret_t ret;

	if(privsize < MP_CRYPTO_RSAKEM_PRIV || pubsize < MP_CRYPTO_RSAKEM_PUB)
		return(FALSE);
	/* The workspace stays unused. RSA key generation takes its pool next,
	 * then the bignum scratch. Do not enter BN here: that would invert the order. */
	key = _rsakem_take(&slot);
	ret = _rsakem_keypair_locked(seed, seedlen, priv, pub);
	_rsakem_give(slot, key);
	return(ret);
}

static unsigned int _rsakem_encaps_locked(struct _rsakem_ws *ws, const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
	const uint8_t *key = pub;
	uint32_t e, bad;

	if(!pub || !coins || !ss || !ct || coinslen != MP_CRYPTO_RSA_MODULUS)
		return(0);
	mp_crypto_bn_from_be(ws->n, _WM, key, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_from_be(ws->acc, _WM, coins, MP_CRYPTO_RSA_MODULUS);
	bad = (uint32_t)mp_crypto_bn_is_zero_ct(ws->acc, _WM) | mp_crypto_bn_ge_ct(ws->acc, ws->n, _WM);
	mp_crypto_bn_zero(ws->one, _WM);
	ws->one[0] = 2;
	mp_crypto_bn_cmov(ws->acc, ws->one, _WM, bad);
	e = _E;
	bad |= (uint32_t)(mp_crypto_bn_modexp(ws->wide, ws->acc, &e, 1, ws->n, _WM) != TRUE);
	bad = mp_ct_neq(bad, 0);
	mp_crypto_bn_to_be(ct, MP_CRYPTO_RSA_MODULUS, ws->wide, _WM);
	_kdf(ss, coins);
	mp_crypto_wipe(ws->raw, sizeof(ws->raw));
	mp_ct_cmov(ct, ws->raw, MP_CRYPTO_RSA_MODULUS, bad);
	mp_crypto_wipe(ws->rej, sizeof(ws->rej));
	mp_ct_cmov(ss, ws->rej, 32, bad);
	_wipe(ws);
	return(MP_CRYPTO_RSA_MODULUS & (0u - (1u ^ bad)));
}



/**
 * @brief Encapsulate
 * @param[in] pub n || e
 * @param[in] publen Length of pub, exactly MP_CRYPTO_RSAKEM_PUB
 * @param[in] coins z, one modulus of big-endian bytes, in [1, n)
 * @param[in] coinslen Length of coins
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_RSAKEM_SS
 * @param[out] ct z^e mod n
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_RSAKEM_CT
 * @return The modulus length, or 0 when z is out of range
 */
unsigned int mp_crypto_rsakem_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	unsigned int ret;

	if(publen != MP_CRYPTO_RSAKEM_PUB || sssize < MP_CRYPTO_RSAKEM_SS || ctsize < MP_CRYPTO_RSAKEM_CT)
		return(0);
	key = _rsakem_take(&slot);
	bn = mp_crypto_bn_enter();
	ret = _rsakem_encaps_locked(&_rsakem_ws[slot], pub, coins, coinslen, ss, ct);
	mp_crypto_bn_leave(bn);
	_rsakem_give(slot, key);
	return(ret);
}

static mp_bool_t _rsakem_decaps_locked(struct _rsakem_ws *ws, const void *priv, const void *ct, unsigned int ctlen, uint8_t *ss) {
	const uint8_t *c = ct;
	uint32_t bad;

	if(!priv || !ct || !ss || ctlen != MP_CRYPTO_RSA_MODULUS)
		return(NO);
	mp_crypto_bn_from_be(ws->n, _WM, priv, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_from_be(ws->acc, _WM, c, MP_CRYPTO_RSA_MODULUS);
	bad = (uint32_t)mp_crypto_bn_is_zero_ct(ws->acc, _WM) | mp_crypto_bn_ge_ct(ws->acc, ws->n, _WM);
	mp_crypto_bn_zero(ws->one, _WM);
	ws->one[0] = 2;
	mp_crypto_bn_cmov(ws->acc, ws->one, _WM, bad);
	mp_crypto_bn_to_be(ws->raw, MP_CRYPTO_RSA_MODULUS, ws->acc, _WM);
	bad |= _crt(ws, ws->raw, priv, ws->raw, c);
	if(ws->rng_fail) {
		_wipe(ws);
		return(NO);
	}
	bad = mp_ct_neq(bad, 0);
	_kdf(ws->ss, ws->raw);
	mp_crypto_shake256(ws->rej, 32, c, MP_CRYPTO_RSA_MODULUS);
	mp_ct_cmov(ws->ss, ws->rej, 32, bad);
	memcpy(ss, ws->ss, 32);
	_wipe(ws);
	return(YES);
}



/**
 * @brief Decapsulate
 * @param[in] priv The RSA private layout, read only
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_RSAKEM_PRIV
 * @param[in] ct One modulus
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_RSAKEM_SS
 * @return YES when ctlen is one modulus
 */
mp_bool_t mp_crypto_rsakem_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_bool_t ret;

	if(privlen != MP_CRYPTO_RSAKEM_PRIV || sssize < MP_CRYPTO_RSAKEM_SS)
		return(NO);
	key = _rsakem_take(&slot);
	bn = mp_crypto_bn_enter();
	ret = _rsakem_decaps_locked(&_rsakem_ws[slot], priv, ct, ctlen, ss);
	mp_crypto_bn_leave(bn);
	_rsakem_give(slot, key);
	return(ret);
}

static mp_bool_t _rsakem_decaps_fuse_locked(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss) {
	static mp_bool_t said;

	if(!ss || (ctlen && !ct))
		return(NO);
#ifdef MP_ARCH_RSAKEM
	mp_bool_t ok;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_RSAKEM) != YES)
		return(NO);
#endif
	ok = mp_arch_rsakem_decaps_fuse(fuse, wrapped, wrappedlen, ct, ctlen, ss);
	if(ok != YES && __atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO)
		mp_printk("RSA-KEM: the accelerator refused the fuse");
	return(ok);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO)
		mp_printk("RSA-KEM: this build has no fuse");
	return(NO);
#endif
}



/**
 * @brief Decapsulate with a fuse slot
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_RSAKEM
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_RSAKEM_SS
 * @return NO when this series has no RSA-KEM accelerator
 */
mp_bool_t mp_crypto_rsakem_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	mp_bool_t ret;

	if(sssize < MP_CRYPTO_RSAKEM_SS)
		return(NO);
	/* No scratch and no bignum. The pool still keeps this off the legacy lock. */
	key = _rsakem_take(&slot);
	ret = _rsakem_decaps_fuse_locked(fuse, wrapped, wrappedlen, ct, ctlen, ss);
	_rsakem_give(slot, key);
	return(ret);
}


/**@}*/

#endif
