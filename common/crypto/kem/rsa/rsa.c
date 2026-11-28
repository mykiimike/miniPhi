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
bits are set. The scratch is shared, so one operation runs at a time.

@{
*/

#define _WP MP_CRYPTO_RSA_WPRIME
#define _WM MP_CRYPTO_RSA_WMOD
#define _E 65537u

static uint32_t _p[_WP], _q[_WP], _dp[_WP], _dq[_WP], _qinv[_WP];
static uint32_t _m1[_WP], _m2[_WP], _h[_WP], _tt[_WP];
static uint32_t _n[_WM], _wide[_WM], _acc[_WM], _one[_WM];
static uint32_t _prod[_WM * 2], _blind[_WM];
static uint8_t _raw[MP_CRYPTO_RSA_MODULUS];
static uint8_t _noise[MP_CRYPTO_RSA_MODULUS];
static uint8_t _ss[32], _rej[32];
static int _rng_fail;
#ifdef MP_CRYPTO_SCA
static mp_crypto_mask_rng_t _sca_rng;
static int _sca_live;
#endif

#ifdef MP_CRYPTO_SCA
static int _sca_begin(void) {
	if(mp_crypto_mask_start(&_sca_rng) != TRUE)
		return(0);
	_sca_live = 1;
	return(1);
}

static void _sca_end(void) {
	if(_sca_live)
		mp_crypto_mask_stop(&_sca_rng);
	_sca_live = 0;
}

#endif

static void _wipe(void) {
	mp_crypto_wipe(_p, sizeof(_p));
	mp_crypto_wipe(_q, sizeof(_q));
	mp_crypto_wipe(_dp, sizeof(_dp));
	mp_crypto_wipe(_dq, sizeof(_dq));
	mp_crypto_wipe(_qinv, sizeof(_qinv));
	mp_crypto_wipe(_m1, sizeof(_m1));
	mp_crypto_wipe(_m2, sizeof(_m2));
	mp_crypto_wipe(_h, sizeof(_h));
	mp_crypto_wipe(_tt, sizeof(_tt));
	mp_crypto_wipe(_n, sizeof(_n));
	mp_crypto_wipe(_wide, sizeof(_wide));
	mp_crypto_wipe(_acc, sizeof(_acc));
	mp_crypto_wipe(_one, sizeof(_one));
	mp_crypto_wipe(_prod, sizeof(_prod));
	mp_crypto_wipe(_blind, sizeof(_blind));
	mp_crypto_wipe(_raw, sizeof(_raw));
	mp_crypto_wipe(_noise, sizeof(_noise));
	mp_crypto_wipe(_ss, sizeof(_ss));
	mp_crypto_wipe(_rej, sizeof(_rej));
#ifdef MP_CRYPTO_SCA
	_sca_end();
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
static int _mask64(uint32_t mask[2]) {
#ifdef MP_CRYPTO_SCA
	if(!_sca_live)
		return(0);
	mask[0] = mp_crypto_mask_word(&_sca_rng);
	mask[1] = mp_crypto_mask_word(&_sca_rng);
#else
	uint8_t b[8];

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
static int _private_exp(void) {
	uint32_t m1s[2];
	uint32_t m2s[2];
	int ok = 1;

	if(!_mask64(m1s) || !_mask64(m2s)) {
		mp_crypto_wipe(m1s, sizeof(m1s));
		mp_crypto_wipe(m2s, sizeof(m2s));
		return(-1);
	}
	if(mp_crypto_bn_modexp_blind(_m1, _m1, _dp, _p, _WP, m1s[0], m1s[1]) != TRUE)
		ok = 0;
	if(mp_crypto_bn_modexp_blind(_m2, _m2, _dq, _q, _WP, m2s[0], m2s[1]) != TRUE)
		ok = 0;
	mp_crypto_wipe(m1s, sizeof(m1s));
	mp_crypto_wipe(m2s, sizeof(m2s));
	return(ok);
}

/* Under MP_CRYPTO_SCA, r comes from the generator started for this decapsulation. */
static int _blind_bytes(uint8_t *dst, unsigned int len) {
#ifdef MP_CRYPTO_SCA
	if(!_sca_live)
		return(0);
	mp_crypto_mask_fill(&_sca_rng, dst, len);
	return(1);
#else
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

/* m <- m * r^e mod n, r saved in _blind. */
static int _apply_blind(uint32_t *m) {
	uint32_t e = _E;
	uint32_t zero = 0;

	if(!_blind_bytes(_noise, MP_CRYPTO_RSA_MODULUS))
		return(0);
	mp_crypto_bn_from_be(_blind, _WM, _noise, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_mod(_blind, _blind, _WM, _n, _WM);
	mp_crypto_bn_mod(_m1, _blind, _WM, _p, _WP);
	mp_crypto_bn_mod(_m2, _blind, _WM, _q, _WP);
	zero |= (uint32_t)mp_crypto_bn_is_zero_ct(_blind, _WM);
	zero |= (uint32_t)mp_crypto_bn_is_zero_ct(_m1, _WP);
	zero |= (uint32_t)mp_crypto_bn_is_zero_ct(_m2, _WP);
	_force_one(_blind, zero);
	if(mp_crypto_bn_modexp(_wide, _blind, &e, 1, _n, _WM) != TRUE)
		return(0);
	mp_crypto_bn_mul(_prod, m, _wide, _WM);
	mp_crypto_bn_mod(m, _prod, _WM * 2, _n, _WM);
	return(1);
}

static int _unblind(uint32_t *s) {
	if(mp_crypto_bn_modinv(_acc, _blind, _n, _WM) != TRUE)
		return(0);
	mp_crypto_bn_mul(_prod, s, _acc, _WM);
	mp_crypto_bn_mod(s, _prod, _WM * 2, _n, _WM);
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
 * outside [0, n), or z^e mod n is not orig. Sets _rng_fail when blinding
 * is on and the draw fails; z is then zeros.
 */
static uint32_t _crt(uint8_t *z, const uint8_t *priv, const uint8_t *base, const uint8_t *orig) {
	const uint8_t *key = priv;
	uint32_t carry, bad = 0;
	uint32_t e;
	int i;

	_rng_fail = 0;
#ifdef MP_CRYPTO_SCA
	if(!_sca_begin()) {
		_rng_fail = 1;
		mp_crypto_bn_zero(_wide, _WM);
		mp_crypto_bn_to_be(z, MP_CRYPTO_RSA_MODULUS, _wide, _WM);
		return(1);
	}
#endif
	mp_crypto_bn_from_be(_acc, _WM, base, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_from_be(_n, _WM, key, MP_CRYPTO_RSA_MODULUS);
	_load_prime(_p, key + MP_CRYPTO_RSA_OFF_P);
	_load_prime(_q, key + MP_CRYPTO_RSA_OFF_Q);
	_load_prime(_dp, key + MP_CRYPTO_RSA_OFF_DP);
	_load_prime(_dq, key + MP_CRYPTO_RSA_OFF_DQ);
	_load_prime(_qinv, key + MP_CRYPTO_RSA_OFF_QINV);
	if(_blind_on() && !_apply_blind(_acc)) {
		_rng_fail = 1;
		mp_crypto_bn_zero(_wide, _WM);
		mp_crypto_bn_to_be(z, MP_CRYPTO_RSA_MODULUS, _wide, _WM);
		return(1);
	}
	mp_crypto_bn_mod(_m1, _acc, _WM, _p, _WP);
	mp_crypto_bn_mod(_m2, _acc, _WM, _q, _WP);
	{
		int pe = _private_exp();

		/* No mask: same as a failed base blind. Do not fall through to a rejection secret. */
		if(pe < 0) {
			_rng_fail = 1;
			mp_crypto_bn_zero(_wide, _WM);
			mp_crypto_bn_to_be(z, MP_CRYPTO_RSA_MODULUS, _wide, _WM);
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
	mp_crypto_bn_mod(_tt, _m2, _WP, _p, _WP);
	mp_crypto_bn_sub_mod(_h, _m1, _tt, _p, _WP);
	mp_crypto_bn_mul(_wide, _h, _qinv, _WP);
	mp_crypto_bn_mod(_h, _wide, _WM, _p, _WP);
	mp_crypto_bn_mul(_wide, _h, _q, _WP);
	carry = mp_crypto_bn_add(_wide, _wide, _m2, _WP);
	for(i = _WP; i < _WM; i++)
		carry = _word_add(&_wide[i], _wide[i], carry);
	bad |= carry | mp_crypto_bn_ge_ct(_wide, _n, _WM);
	if(_blind_on() && !_unblind(_wide))
		bad |= 1u;
	e = _E;
	if(mp_crypto_bn_modexp(_acc, _wide, &e, 1, _n, _WM) != TRUE)
		bad |= 1u;
	else {
		mp_crypto_bn_from_be(_one, _WM, orig, MP_CRYPTO_RSA_MODULUS);
		bad |= mp_ct_memneq(_acc, _one, _WM * (unsigned)sizeof(uint32_t));
	}
	mp_crypto_bn_zero(_one, _WM);
	_one[0] = 1;
	mp_crypto_bn_cmov(_wide, _one, _WM, mp_ct_neq(bad, 0));
	mp_crypto_bn_to_be(z, MP_CRYPTO_RSA_MODULUS, _wide, _WM);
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
	mp_ret_t ret;

	if(privsize < MP_CRYPTO_RSAKEM_PRIV || pubsize < MP_CRYPTO_RSAKEM_PUB)
		return(FALSE);
	key = mp_crypto_lock();
	ret = _rsakem_keypair_locked(seed, seedlen, priv, pub);
	mp_crypto_unlock(key);
	return(ret);
}

static unsigned int _rsakem_encaps_locked(const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
	const uint8_t *key = pub;
	uint32_t e, bad;

	if(!pub || !coins || !ss || !ct || coinslen != MP_CRYPTO_RSA_MODULUS)
		return(0);
	mp_crypto_bn_from_be(_n, _WM, key, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_from_be(_acc, _WM, coins, MP_CRYPTO_RSA_MODULUS);
	bad = (uint32_t)mp_crypto_bn_is_zero_ct(_acc, _WM) | mp_crypto_bn_ge_ct(_acc, _n, _WM);
	mp_crypto_bn_zero(_one, _WM);
	_one[0] = 2;
	mp_crypto_bn_cmov(_acc, _one, _WM, bad);
	e = _E;
	bad |= (uint32_t)(mp_crypto_bn_modexp(_wide, _acc, &e, 1, _n, _WM) != TRUE);
	bad = mp_ct_neq(bad, 0);
	mp_crypto_bn_to_be(ct, MP_CRYPTO_RSA_MODULUS, _wide, _WM);
	_kdf(ss, coins);
	mp_crypto_wipe(_raw, sizeof(_raw));
	mp_ct_cmov(ct, _raw, MP_CRYPTO_RSA_MODULUS, bad);
	mp_crypto_wipe(_rej, sizeof(_rej));
	mp_ct_cmov(ss, _rej, 32, bad);
	_wipe();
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
	mp_crypto_lock_t key;
	unsigned int ret;

	if(publen != MP_CRYPTO_RSAKEM_PUB || sssize < MP_CRYPTO_RSAKEM_SS || ctsize < MP_CRYPTO_RSAKEM_CT)
		return(0);
	key = mp_crypto_lock();
	ret = _rsakem_encaps_locked(pub, coins, coinslen, ss, ct);
	mp_crypto_unlock(key);
	return(ret);
}

static mp_bool_t _rsakem_decaps_locked(const void *priv, const void *ct, unsigned int ctlen, uint8_t *ss) {
	const uint8_t *c = ct;
	uint32_t bad;

	if(!priv || !ct || !ss || ctlen != MP_CRYPTO_RSA_MODULUS)
		return(NO);
	mp_crypto_bn_from_be(_n, _WM, priv, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_from_be(_acc, _WM, c, MP_CRYPTO_RSA_MODULUS);
	bad = (uint32_t)mp_crypto_bn_is_zero_ct(_acc, _WM) | mp_crypto_bn_ge_ct(_acc, _n, _WM);
	mp_crypto_bn_zero(_one, _WM);
	_one[0] = 2;
	mp_crypto_bn_cmov(_acc, _one, _WM, bad);
	mp_crypto_bn_to_be(_raw, MP_CRYPTO_RSA_MODULUS, _acc, _WM);
	bad |= _crt(_raw, priv, _raw, c);
	if(_rng_fail) {
		_wipe();
		return(NO);
	}
	bad = mp_ct_neq(bad, 0);
	_kdf(_ss, _raw);
	mp_crypto_shake256(_rej, 32, c, MP_CRYPTO_RSA_MODULUS);
	mp_ct_cmov(_ss, _rej, 32, bad);
	memcpy(ss, _ss, 32);
	_wipe();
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
	mp_crypto_lock_t key;
	mp_bool_t ret;

	if(privlen != MP_CRYPTO_RSAKEM_PRIV || sssize < MP_CRYPTO_RSAKEM_SS)
		return(NO);
	key = mp_crypto_lock();
	ret = _rsakem_decaps_locked(priv, ct, ctlen, ss);
	mp_crypto_unlock(key);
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
	if(ok != YES && said == NO) {
		mp_printk("RSA-KEM: the accelerator refused the fuse");
		said = YES;
	}
	return(ok);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(said == NO) {
		mp_printk("RSA-KEM: this build has no fuse");
		said = YES;
	}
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
	mp_bool_t ret;

	if(sssize < MP_CRYPTO_RSAKEM_SS)
		return(NO);
	key = mp_crypto_lock();
	ret = _rsakem_decaps_fuse_locked(fuse, wrapped, wrappedlen, ct, ctlen, ss);
	mp_crypto_unlock(key);
	return(ret);
}


/**@}*/

#endif
