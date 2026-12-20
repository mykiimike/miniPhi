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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_RSA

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
@defgroup mpCommonRsa RSA

@ingroup mpCommon

@brief PKCS#1 v1.5 SHA-256, signed with the CRT

The exponent is 65537. MP_CRYPTO_RSA_BITS is the modulus. A private key is n, e, d, p, q, d mod (p-1),
d mod (q-1) and q^{-1} mod p. Signing is two exponentiations, one per prime.
After the CRT, s^e mod n is compared with the encoded message and a mismatch
wipes the signature. That check is mandatory: one faulty CRT half is enough
to factor n. When MP_CRYPTO_RSA_BLINDING is set (the default), the base is
blinded with a random r coprime to n, m' = m * r^e mod n and s = s' * r^{-1} mod n.
The inverse is mp_crypto_bn_modinv. Clearing the setting signs the message
representative directly. The CRT exponents are blinded on every private call,
whether or not the base is. The key's d field is d mod lambda(n) and is not
the exponent of the private operation; dp and dq are d mod (p-1) and
d mod (q-1). Each call exponentiates dp + m1*(p-1) and dq + m2*(q-1). m1 and
m2 are 64-bit masks with the high word forced nonzero, so each is at least
2^32. mp_crypto_bn_modexp_blind scans len(p)+64 bits, leading zeros included,
so the added cost is 64 bits on each half (64/1536 at a 3072-bit modulus,
64/2048 at 4096) and does not follow the mask. Without MP_CRYPTO_SCA the masks
come from mp_crypto_rng_bytes. A failed draw refuses the signature and wipes
the output, the same as a failed base-blind draw, including when base blinding
is off. MP_CRYPTO_SCA ignores the base-blinding setting and draws r, m1 and m2
from one mask generator. mp_crypto_mask_start failing refuses the signature.
Generated primes satisfy p = q = 3 (mod 4), so the 2-adic valuation of p-1
and of q-1 is 1. Exponent blinding with a multiple of (p-1) then hides every
bit of dp except the lowest, and that bit is 1 because e is odd.
Any exponent congruent to dp modulo (p-1) shares the bits below v2(p-1).
Adding a random multiple of (p-1) cannot change them. A second exponentiation
that cancels an additive tweak s would show s to the same bit observation,
and subtracting s would restore those bits of dp. Multiplicative base
blinding randomizes the base, not the exponent bits. An existing key whose
p-1 is divisible by 4 therefore still exposes the bits of dp below that
valuation. Keys are not rewritten. Key generation is one-time and is not
blinded. The exponentiation already multiplies for every bit of the
exponent. Key generation follows the FIPS 186-5 A.1.3 checks (top two bits,
|p-q|, d, gcd with e) and Table B.1 for the Miller-Rabin count, and also
keeps both primes in the 3 (mod 4) class. gcd(e, p-1) = 1 is (p-1) mod 65537
!= 0, a fixed fold, because e is prime. Trial division and Miller-Rabin still
return early on a composite; that timing belongs to a discarded candidate.
An accepted candidate is 3 (mod 4), so v2(p-1) is 1, the extra Miller-Rabin
square does not run, and each witness satisfies x ≡ ±1. lambda(n) is
mp_crypto_bn_gcd of p-1 and q-1, a fixed step count for the prime width.
d = e^{-1} mod lambda(n) divides by the public e. q^{-1} mod p is Fermat,
fixed width. Random bytes come from mp_crypto_rng_bytes;
if that module is absent or the draw fails, key generation and every private
operation return failure. MP_CRYPTO_RSA_SLOTS workspaces sit below; a caller
waits when every one is held on other cores. The bignum scratch is taken after
the workspace.

@{
*/

#define _WP MP_CRYPTO_RSA_WPRIME
#define _WM MP_CRYPTO_RSA_WMOD
#define _E 65537u

/** PKCS#1 DigestInfo for SHA-256, nineteen bytes, the hash follows */
static const uint8_t _di[19] = {
	0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01,
	0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20
};

/** odd primes below 1024, for the trial division before Miller-Rabin */
static const uint16_t _small[] = {
	3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59,
	61, 67, 71, 73, 79, 83, 89, 97, 101, 103, 107, 109, 113, 127, 131, 137,
	139, 149, 151, 157, 163, 167, 173, 179, 181, 191, 193, 197, 199, 211, 223, 227,
	229, 233, 239, 241, 251, 257, 263, 269, 271, 277, 281, 283, 293, 307, 311, 313,
	317, 331, 337, 347, 349, 353, 359, 367, 373, 379, 383, 389, 397, 401, 409, 419,
	421, 431, 433, 439, 443, 449, 457, 461, 463, 467, 479, 487, 491, 499, 503, 509,
	521, 523, 541, 547, 557, 563, 569, 571, 577, 587, 593, 599, 601, 607, 613, 617,
	619, 631, 641, 643, 647, 653, 659, 661, 673, 677, 683, 691, 701, 709, 719, 727,
	733, 739, 743, 751, 757, 761, 769, 773, 787, 797, 809, 811, 821, 823, 827, 829,
	839, 853, 857, 859, 863, 877, 881, 883, 887, 907, 911, 919, 929, 937, 941, 947,
	953, 967, 971, 977, 983, 991, 997, 1009, 1013, 1019, 1021
};

/* One operation. The slot index is public; these bytes are that operation's secrets.
 * Taken before the bignum scratch. MP_CRYPTO_RSA_SLOTS copies, so two cores do not share one. */
struct _rsa_ws {
	uint32_t p[_WP], q[_WP], dp[_WP], dq[_WP], qinv[_WP];
	uint32_t m1[_WP], m2[_WP], h[_WP], t[_WP];
	uint32_t n[_WM], d[_WM], wide[_WM], acc[_WM];
	uint32_t ext[_WM + 1];
	uint32_t prod[_WM * 2];
	uint32_t blind[_WM];
	uint8_t raw[MP_CRYPTO_RSA_MODULUS];
	uint8_t noise[MP_CRYPTO_RSA_MODULUS];
	int draw_ok;
	/* Key generation's DRBG, for the prime-test fill callback. */
	mp_crypto_hmac_drbg_t *drbg;
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t sca_rng;
	int sca_live;
#endif
};

static struct _rsa_ws _rsa_ws[MP_CRYPTO_RSA_SLOTS];
MP_CRYPTO_POOL(_rsa_pool, MP_CRYPTO_RSA_SLOTS);

#ifdef MP_CRYPTO_RSA_TEST
static unsigned int _rsa_holders;
static unsigned int _rsa_max_holders;
#endif

static mp_crypto_lock_t _rsa_take(unsigned int *slot) {
	mp_crypto_lock_t key;

	key = mp_crypto_pool_take(&_rsa_pool, slot);
#ifdef MP_CRYPTO_RSA_TEST
	{
		unsigned int h = __atomic_add_fetch(&_rsa_holders, 1u, __ATOMIC_RELAXED);
		unsigned int m = __atomic_load_n(&_rsa_max_holders, __ATOMIC_RELAXED);

		while(h > m && !__atomic_compare_exchange_n(&_rsa_max_holders, &m, h, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
			;
	}
#endif
	return(key);
}

static void _rsa_give(unsigned int slot, mp_crypto_lock_t key) {
#ifdef MP_CRYPTO_RSA_TEST
	__atomic_sub_fetch(&_rsa_holders, 1u, __ATOMIC_RELAXED);
#endif
	mp_crypto_pool_give(&_rsa_pool, slot, key);
}

#ifdef MP_CRYPTO_RSA_TEST
static int _test_blind = -1;
static int _test_fault;
static int (*_test_rnd)(uint8_t *, unsigned int);

void mp_crypto_rsa_test_blinding(int on) {
	_test_blind = on;
}

void mp_crypto_rsa_test_fault(int half) {
	_test_fault = half;
}

void mp_crypto_rsa_test_random(int (*fn)(uint8_t *, unsigned int)) {
	_test_rnd = fn;
}
#endif

#ifdef MP_CRYPTO_SCA
static int _sca_begin(struct _rsa_ws *ws) {
	if(mp_crypto_mask_start(&ws->sca_rng) != TRUE)
		return(0);
	ws->sca_live = 1;
	return(1);
}

static void _sca_end(struct _rsa_ws *ws) {
	if(ws->sca_live)
		mp_crypto_mask_stop(&ws->sca_rng);
	ws->sca_live = 0;
}

#endif

static void _wipe(struct _rsa_ws *ws) {
	mp_crypto_wipe(ws->p, sizeof(ws->p));
	mp_crypto_wipe(ws->q, sizeof(ws->q));
	mp_crypto_wipe(ws->dp, sizeof(ws->dp));
	mp_crypto_wipe(ws->dq, sizeof(ws->dq));
	mp_crypto_wipe(ws->qinv, sizeof(ws->qinv));
	mp_crypto_wipe(ws->m1, sizeof(ws->m1));
	mp_crypto_wipe(ws->m2, sizeof(ws->m2));
	mp_crypto_wipe(ws->h, sizeof(ws->h));
	mp_crypto_wipe(ws->t, sizeof(ws->t));
	mp_crypto_wipe(ws->n, sizeof(ws->n));
	mp_crypto_wipe(ws->d, sizeof(ws->d));
	mp_crypto_wipe(ws->wide, sizeof(ws->wide));
	mp_crypto_wipe(ws->acc, sizeof(ws->acc));
	mp_crypto_wipe(ws->ext, sizeof(ws->ext));
	mp_crypto_wipe(ws->prod, sizeof(ws->prod));
	mp_crypto_wipe(ws->blind, sizeof(ws->blind));
	mp_crypto_wipe(ws->raw, sizeof(ws->raw));
	mp_crypto_wipe(ws->noise, sizeof(ws->noise));
#ifdef MP_CRYPTO_SCA
	_sca_end(ws);
#endif
	mp_crypto_bn_clean();
}

/** EM = 00 01 FF..FF 00 DigestInfo H(msg), 256 bytes */
static void _encode(struct _rsa_ws *ws, const void *msg, unsigned int len) {
	unsigned int ps = MP_CRYPTO_RSA_MODULUS - 3 - sizeof(_di) - MP_CRYPTO_SHA256_SIZE;

	mp_crypto_sha256(msg, len, ws->raw + MP_CRYPTO_RSA_MODULUS - MP_CRYPTO_SHA256_SIZE);
	memset(ws->raw, 0xff, ps + 2);
	ws->raw[0] = 0x00;
	ws->raw[1] = 0x01;
	ws->raw[2 + ps] = 0x00;
	memcpy(ws->raw + 3 + ps, _di, sizeof(_di));
}

static int _same(const uint8_t *a, const uint8_t *b, unsigned int n) {
	unsigned int i;
	uint8_t d = 0;

	for(i = 0; i < n; i++)
		d |= a[i] ^ b[i];
	return(d == 0);
}

static int _words_eq(const uint32_t *a, const uint32_t *b, int n) {
	uint32_t d = 0;
	int i;

	for(i = 0; i < n; i++)
		d |= a[i] ^ b[i];
	return(d == 0);
}

static uint32_t _word_lt(uint32_t a, uint32_t b) {
	uint32_t dlo = ((a & 0xFFFFu) | 0x10000u) - (b & 0xFFFFu);
	uint32_t br = 1u ^ ((dlo >> 16) & 1u);
	uint32_t dhi = ((a >> 16) | 0x10000u) - (b >> 16) - br;

	return(1u ^ ((dhi >> 16) & 1u));
}

static uint32_t _word_add(uint32_t *r, uint32_t a, uint32_t b) {
	uint32_t slo = (a & 0xFFFFu) + (b & 0xFFFFu);
	uint32_t shi = (a >> 16) + (b >> 16) + (slo >> 16);

	*r = (slo & 0xFFFFu) | ((shi & 0xFFFFu) << 16);
	return(shi >> 16);
}

/* 2^16 ≡ -1 (mod 65537), so a word folds to its low half minus its high half. */
static uint32_t _mod_e(uint32_t x) {
	uint32_t lo = x & 0xFFFFu;
	uint32_t hi = x >> 16;
	uint32_t r = lo + (_E - hi);
	uint32_t ge = _word_lt(r, _E) ^ 1u;

	return(r - (_E & (0u - ge)));
}

static uint32_t _mul_mod_e(uint32_t a, uint32_t b) {
	uint64_t p = mp_ct_mul(a, b);
	uint32_t r = _mod_e((uint32_t)p) + (uint32_t)(p >> 32);
	uint32_t ge = _word_lt(r, _E) ^ 1u;

	return(r - (_E & (0u - ge)));
}

/* e - 2 = 65535, every bit set, so each step is a square and a multiply */
static uint32_t _pow_mod_e(uint32_t base) {
	uint32_t t = 1;
	int i;

	for(i = 0; i < 16; i++) {
		t = _mul_mod_e(t, t);
		t = _mul_mod_e(t, base);
	}
	return(t);
}

/* d = (1 + k*phi) / e with k*phi ≡ -1 (mod e), so d*e ≡ 1 (mod phi) */
/* d = (1 + k*phi) / e, k = -phi^{-1} mod e. e is the public 65537.
 * The division is n*32 steps. A phi that shares a factor with e is rejected
 * after that work; the boolean is the candidate decision. d is unchanged then. */
static int _d_from_phi(struct _rsa_ws *ws, uint32_t *d, const uint32_t *phi, int n) {
	uint32_t r = mp_crypto_bn_mod_u32(phi, n, _E);
	uint32_t t;
	uint32_t k;
	uint32_t carry;
	uint32_t bad;
	uint32_t rem;
	uint32_t ok;
	int i;

	bad = mp_ct_is_zero(r);
	t = _pow_mod_e(r);
	bad |= mp_ct_is_zero(t);
	k = _E - t;
	carry = 0;
	for(i = 0; i < n; i++) {
		uint64_t p = mp_ct_mul(phi[i], k);
		uint32_t lo;
		uint32_t cy = _word_add(&lo, (uint32_t)p, carry);

		ws->ext[i] = lo;
		carry = (uint32_t)(p >> 32) + cy;
	}
	ws->ext[n] = carry;
	carry = 1;
	for(i = 0; i <= n; i++) {
		uint32_t lo;
		uint32_t cy = _word_add(&lo, ws->ext[i], carry);

		ws->ext[i] = lo;
		carry = cy;
	}
	bad |= mp_ct_neq(carry, 0);
	rem = mp_crypto_bn_div_u32(ws->ext, ws->ext, n + 1, _E);
	bad |= mp_ct_neq(rem, 0);
	bad |= mp_ct_neq(ws->ext[n], 0);
	ok = mp_ct_is_zero(bad);
	for(i = 0; i < n; i++)
		d[i] = mp_ct_select(mp_ct_mask(ok), ws->ext[i], d[i]);
	if(!mp_ct_public(ok))
		return(0);
	return(1);
}

static void _load_prime(uint32_t *a, const uint8_t *be) {
	mp_crypto_bn_from_be(a, _WP, be, MP_CRYPTO_RSA_PRIME);
}

static int _blind_on(void) {
#ifdef MP_CRYPTO_SCA
	/* Mandatory. The setting and the test hook do not turn it off. */
	return(1);
#else
#ifdef MP_CRYPTO_RSA_TEST
	if(_test_blind >= 0)
		return(_test_blind);
#endif
#ifdef MP_CRYPTO_RSA_BLINDING
	return(1);
#else
	return(0);
#endif
#endif
}

static int _bytes(uint8_t *dst, unsigned int len) {
#ifdef MP_CRYPTO_RSA_TEST
	if(_test_rnd)
		return(_test_rnd(dst, len));
#endif
#ifdef SUPPORT_COMMON_CRYPTO_RNG
	return(mp_crypto_rng_bytes(dst, len) == TRUE);
#else
	(void)dst;
	(void)len;
	return(0);
#endif
}

/* High word forced nonzero, so the mask is at least 2^32 and at most 64 bits.
 * The or is on the fresh mask, not on the key. 0 when the draw fails. */
static int _mask64(struct _rsa_ws *ws, uint32_t mask[2]) {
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
 * mask was drawn. Both halves run once the masks exist. The exponents are
 * dp and dq from the key, not d. A missing mask fails closed, same as a
 * missing base blind. */
static int _private_exp(struct _rsa_ws *ws) {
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

/* Under MP_CRYPTO_SCA the one generator started for this signature supplies r.
 * Otherwise r comes from mp_crypto_rng_bytes, or from the test hook. */
static int _blind_bytes(struct _rsa_ws *ws, uint8_t *dst, unsigned int len) {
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

/* m <- m * r^e mod n, r saved in ws->blind. r is drawn once; a factor of n refuses. */
static int _apply_blind(struct _rsa_ws *ws, uint32_t *m) {
	uint32_t e = _E;
	uint32_t zero;

	if(!_blind_bytes(ws, ws->noise, MP_CRYPTO_RSA_MODULUS))
		return(0);
	mp_crypto_bn_from_be(ws->blind, _WM, ws->noise, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_mod(ws->blind, ws->blind, _WM, ws->n, _WM);
	mp_crypto_bn_mod(ws->m1, ws->blind, _WM, ws->p, _WP);
	mp_crypto_bn_mod(ws->m2, ws->blind, _WM, ws->q, _WP);
	zero = (uint32_t)mp_crypto_bn_is_zero_ct(ws->blind, _WM);
	zero |= (uint32_t)mp_crypto_bn_is_zero_ct(ws->m1, _WP);
	zero |= (uint32_t)mp_crypto_bn_is_zero_ct(ws->m2, _WP);
	/* r = 1 when it is 0 or shares a factor with n. The draw is secret, so this is a mask. */
	{
		int i;
		uint32_t m = mp_ct_mask(mp_ct_neq(zero, 0));

		ws->blind[0] = (ws->blind[0] & ~m) | (1u & m);
		for(i = 1; i < _WM; i++)
			ws->blind[i] &= ~m;
	}
	if(mp_crypto_bn_modexp(ws->d, ws->blind, &e, 1, ws->n, _WM) != TRUE)
		return(0);
	mp_crypto_bn_mul(ws->prod, m, ws->d, _WM);
	mp_crypto_bn_mod(m, ws->prod, _WM * 2, ws->n, _WM);
	return(1);
}

static int _unblind(struct _rsa_ws *ws, uint32_t *s) {
	if(mp_crypto_bn_modinv(ws->d, ws->blind, ws->n, _WM) != TRUE)
		return(0);
	mp_crypto_bn_mul(ws->prod, s, ws->d, _WM);
	mp_crypto_bn_mod(s, ws->prod, _WM * 2, ws->n, _WM);
	return(1);
}

/* 1 when s^e mod n is the encoded message still sitting in ws->raw. */
static int _sig_ok(struct _rsa_ws *ws, const uint32_t *s) {
	uint32_t e = _E;

	if(mp_crypto_bn_modexp(ws->d, s, &e, 1, ws->n, _WM) != TRUE)
		return(0);
	mp_crypto_bn_from_be(ws->acc, _WM, ws->raw, MP_CRYPTO_RSA_MODULUS);
	return(mp_ct_memneq(ws->d, ws->acc, _WM * sizeof(uint32_t)) == 0);
}

static unsigned int _rsa_sign_locked(struct _rsa_ws *ws, const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	const uint8_t *key = priv;
	uint32_t carry;
	int i;

	if(!priv || !sig || (!msg && len)) {
		if(sig)
			mp_crypto_wipe(sig, MP_CRYPTO_RSA_SIG);
		return(0);
	}
#ifdef MP_CRYPTO_SCA
	if(!_sca_begin(ws))
		goto fail;
#endif
	_encode(ws, msg, len);
	mp_crypto_bn_from_be(ws->acc, _WM, ws->raw, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_from_be(ws->n, _WM, key, MP_CRYPTO_RSA_MODULUS);
	_load_prime(ws->p, key + MP_CRYPTO_RSA_OFF_P);
	_load_prime(ws->q, key + MP_CRYPTO_RSA_OFF_Q);
	_load_prime(ws->dp, key + MP_CRYPTO_RSA_OFF_DP);
	_load_prime(ws->dq, key + MP_CRYPTO_RSA_OFF_DQ);
	_load_prime(ws->qinv, key + MP_CRYPTO_RSA_OFF_QINV);
	if(_blind_on() && !_apply_blind(ws, ws->acc))
		goto fail;

	mp_crypto_bn_mod(ws->m1, ws->acc, _WM, ws->p, _WP);
	mp_crypto_bn_mod(ws->m2, ws->acc, _WM, ws->q, _WP);
	if(_private_exp(ws) != 1)
		goto fail;
#ifdef MP_CRYPTO_RSA_TEST
	if(_test_fault == 1)
		ws->m1[0] ^= 1u;
	else if(_test_fault == 2)
		ws->m2[0] ^= 1u;
#endif

	/* Garner: h = qinv * (m1 - m2) mod p, then s = m2 + h*q.
	 * With base blinding the base is m*r^e, so each residue is the private
	 * residue times a fresh r. m1 - m2 and the multiply by qinv are then not
	 * a fixed function of the key and of the message alone. Exponent blinding
	 * does not change these residues (dp' ≡ dp mod p-1). The s^e == EM check
	 * below still runs on the unblinded signature. */
	mp_crypto_bn_mod(ws->t, ws->m2, _WP, ws->p, _WP);
	mp_crypto_bn_sub_mod(ws->h, ws->m1, ws->t, ws->p, _WP);
	mp_crypto_bn_mul(ws->wide, ws->h, ws->qinv, _WP);
	mp_crypto_bn_mod(ws->h, ws->wide, _WM, ws->p, _WP);
	mp_crypto_bn_mul(ws->wide, ws->h, ws->q, _WP);
	carry = mp_crypto_bn_add(ws->wide, ws->wide, ws->m2, _WP);
	/* fixed range: the carry runs over every high word so the work does not
	 * depend on whether a carry was produced. s = m2 + h*q is below n for a
	 * valid key, so carry settles to 0; the sanity check below still catches a bad key. */
	for(i = _WP; i < _WM; i++)
		carry = _word_add(&ws->wide[i], ws->wide[i], carry);
	/* s < n, and s^e == EM, are the refusal. Both are visible to the caller. */
	if(mp_ct_public(carry | mp_crypto_bn_ge_ct(ws->wide, ws->n, _WM)))
		goto fail;
	if(_blind_on() && !_unblind(ws, ws->wide))
		goto fail;
	if(!mp_ct_public((uint32_t)_sig_ok(ws, ws->wide)))
		goto fail;
	mp_crypto_bn_to_be(sig, MP_CRYPTO_RSA_SIG, ws->wide, _WM);
	mp_ct_public_mem(sig, MP_CRYPTO_RSA_SIG);
	_wipe(ws);
	return(MP_CRYPTO_RSA_SIG);
fail:
	mp_crypto_wipe(sig, MP_CRYPTO_RSA_SIG);
	_wipe(ws);
	return(0);
}


unsigned int mp_crypto_rsa_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	unsigned int ret;

	key = _rsa_take(&slot);
	bn = mp_crypto_bn_enter();
	ret = _rsa_sign_locked(&_rsa_ws[slot], priv, msg, len, sig);
	mp_crypto_bn_leave(bn);
	_rsa_give(slot, key);
	return(ret);
}

static mp_bool_t _rsa_verify_locked(struct _rsa_ws *ws, const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	const uint8_t *key = pub;
	uint32_t e;
	mp_bool_t ok = NO;

	if(!pub || !sig || siglen != MP_CRYPTO_RSA_SIG || (!msg && len))
		return(NO);
	_encode(ws, msg, len);
	mp_crypto_bn_from_be(ws->n, _WM, key, MP_CRYPTO_RSA_MODULUS);
	mp_crypto_bn_from_be(&e, 1, key + MP_CRYPTO_RSA_MODULUS, MP_CRYPTO_RSA_E);
	mp_crypto_bn_from_be(ws->acc, _WM, sig, MP_CRYPTO_RSA_SIG);
	if(mp_crypto_bn_is_zero(ws->acc, _WM) || mp_crypto_bn_cmp(ws->acc, ws->n, _WM) >= 0)
		goto out;
	if(mp_crypto_bn_modexp(ws->wide, ws->acc, &e, 1, ws->n, _WM) != TRUE)
		goto out;
	{
		uint8_t got[MP_CRYPTO_RSA_MODULUS];

		/* ws->raw still holds the expected EM from _encode */
		mp_crypto_bn_to_be(got, MP_CRYPTO_RSA_MODULUS, ws->wide, _WM);
		ok = _same(got, ws->raw, MP_CRYPTO_RSA_MODULUS) ? YES : NO;
		mp_crypto_wipe(got, sizeof(got));
	}
out:
	_wipe(ws);
	return(ok);
}



mp_bool_t mp_crypto_rsa_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_bool_t ret;

	key = _rsa_take(&slot);
	bn = mp_crypto_bn_enter();
	ret = _rsa_verify_locked(&_rsa_ws[slot], pub, msg, len, sig, siglen);
	mp_crypto_bn_leave(bn);
	_rsa_give(slot, key);
	return(ret);
}


/* DRBG output mixed with mp_crypto_rng_bytes (or the test hook). */
/* The DRBG bytes land in dst. The RNG pad must be a different buffer: the
 * prime draw asks for ws->noise, and xoring a buffer with itself is zero. */
static int _key_bytes(struct _rsa_ws *ws, mp_crypto_hmac_drbg_t *drbg, uint8_t *dst, unsigned int len) {
	uint8_t *pad = (dst == ws->noise) ? ws->raw : ws->noise;
	unsigned int i;

	if(len > MP_CRYPTO_RSA_MODULUS)
		return(0);
	if(mp_crypto_hmac_drbg_generate(drbg, dst, len, NULL, 0) != TRUE)
		return(0);
	if(!_bytes(pad, len))
		return(0);
	for(i = 0; i < len; i++)
		dst[i] ^= pad[i];
	return(1);
}

static void _fill(void *user, uint8_t *dst, unsigned int len) {
	struct _rsa_ws *ws = user;

	if(!_key_bytes(ws, ws->drbg, dst, len)) {
		ws->draw_ok = 0;
		mp_crypto_wipe(dst, len);
	}
}

/* (a - 1) mod 65537. One fold per word, then a sum of two residues.
 * 2^16 ≡ -1 (mod 65537), which is what _mod_e uses. */
static uint32_t _pm1_mod_e(const uint32_t *a) {
	uint32_t r = 0;
	uint32_t br = 1;
	int i;

	for(i = 0; i < _WP; i++) {
		uint32_t w = a[i] - br;

		br = mp_ct_lt(a[i], br);
		r = _mod_e(r + _mod_e(w));
	}
	return(r);
}

/* gcd(e, a-1) = 1. e is prime, so this is (a-1) mod e != 0. */
static int _gcd_e(const uint32_t *a) {
	return((int)mp_ct_neq(_pm1_mod_e(a), 0));
}

/** YES when no prime below 1024 divides a, and 65537 does not divide a-1.
 * A factor returns at once: that candidate is discarded. An accepted prime
 * walks every small prime, then the fixed fold. */
static int _trial(const uint32_t *a) {
	unsigned int i;

	if((a[0] & 1u) == 0)
		return(0);
	for(i = 0; i < sizeof(_small) / sizeof(_small[0]); i++) {
		if(mp_crypto_bn_mod_u32(a, _WP, _small[i]) == 0)
			return(0);
	}
	return(_gcd_e(a));
}

/* FIPS 186-5 Table B.1, smaller error column: 5 rounds at 1024-bit primes
 * (2^{-112}), 4 at 1536 (2^{-128}) and at 2048 (2^{-144}). A length between
 * rows keeps the shorter row's count. */
static int _mr_rounds(void) {
	if(MP_CRYPTO_RSA_BITS / 2 <= 1024)
		return(5);
	return(4);
}

/* |p-q| > 2^(plen-100). plen = _WP*32. Every word is read. Uses ws->t and ws->h. */
static int _apart(struct _rsa_ws *ws, const uint32_t *p, const uint32_t *q) {
	int k, word, i;
	uint32_t bit, br, above, below, gt;

	br = mp_crypto_bn_sub(ws->t, p, q, _WP);
	mp_crypto_bn_sub(ws->h, q, p, _WP);
	mp_crypto_bn_cmov(ws->t, ws->h, _WP, br);
	k = _WP * 32 - 100;
	word = k >> 5;
	bit = 1u << (k & 31);
	above = 0;
	for(i = _WP - 1; i > word; i--)
		above |= ws->t[i];
	below = 0;
	for(i = 0; i < word; i++)
		below |= ws->t[i];
	gt = mp_ct_neq(above, 0);
	gt |= mp_ct_lt(bit, ws->t[word]);
	gt |= mp_ct_eq(ws->t[word], bit) & mp_ct_neq(below, 0);
	return((int)gt);
}

static int _top_two(const uint32_t *a) {
	return((int)(mp_ct_eq(a[_WP - 1] & 0xC0000000u, 0xC0000000u) & (a[0] & 1u)));
}

static int _pair_ok(struct _rsa_ws *ws, const uint32_t *p, const uint32_t *q) {
	if(!_top_two(p) || !_top_two(q))
		return(0);
	if(!_gcd_e(p) || !_gcd_e(q))
		return(0);
	return(_apart(ws, p, q));
}

#ifdef MP_CRYPTO_RSA_TEST
int mp_crypto_rsa_test_pair(const uint32_t *p, const uint32_t *q) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	int ret;

	key = _rsa_take(&slot);
	bn = mp_crypto_bn_enter();
	ret = _pair_ok(&_rsa_ws[slot], p, q);
	mp_crypto_bn_leave(bn);
	_rsa_give(slot, key);
	return(ret);
}
#endif

/* q = floor(num/den), n words. Remainder is dropped. ws->prod holds the
 * running remainder and the divisor, ws->ext the subtract. Key generation only.
 * A zero divisor still walks every bit; that rejection is the return value. */
static int _div_n(struct _rsa_ws *ws, uint32_t *q, const uint32_t *num, const uint32_t *den, int n) {
	uint32_t *rem = ws->prod;
	uint32_t *dx = ws->prod + (n + 1);
	int bits = n * 32;
	int i;
	uint32_t bad;

	if(n <= 0 || n >= _WM)
		return(0);
	bad = (uint32_t)mp_crypto_bn_is_zero_ct(den, n);
	mp_crypto_bn_zero(rem, n + 1);
	mp_crypto_bn_zero(dx, n + 1);
	mp_crypto_bn_copy(dx, den, n);
	mp_crypto_bn_zero(q, n);
	for(i = bits - 1; i >= 0; i--) {
		uint32_t bit = (num[i >> 5] >> (i & 31)) & 1u;
		uint32_t ge;

		mp_crypto_bn_shl1(rem, rem, n + 1);
		rem[0] |= bit;
		ge = mp_crypto_bn_ge_ct(rem, dx, n + 1);
		mp_crypto_bn_sub(ws->ext, rem, dx, n + 1);
		mp_crypto_bn_cmov(rem, ws->ext, n + 1, ge);
		q[i >> 5] |= ge << (i & 31);
	}
	if(mp_ct_public(bad))
		return(0);
	return(1);
}

/* d > 2^(nlen/2), strict. The representative is the inverse modulo lambda(n).
 * Every word is read. */
static int _d_big(const uint32_t *d) {
	uint32_t above = 0;
	uint32_t below = 0;
	uint32_t w, gt, any_hi;
	int i;

	for(i = _WP + 1; i < _WM; i++)
		above |= d[i];
	for(i = 0; i < _WP; i++)
		below |= d[i];
	w = d[_WP];
	gt = mp_ct_lt(1u, w);
	any_hi = mp_ct_neq(above, 0) | mp_ct_neq(w, 0);
	return((int)(any_hi & (mp_ct_neq(above, 0) | gt | (mp_ct_eq(w, 1u) & mp_ct_neq(below, 0)))));
}

static int _prime(struct _rsa_ws *ws, uint32_t *out) {
	uint32_t step;
	int draw;
	int rounds = _mr_rounds();

	mp_crypto_bn_zero(ws->t, _WP);
	ws->t[0] = 4;
	for(draw = 0; draw < 16; draw++) {
		if(!_key_bytes(ws, ws->drbg, ws->noise, MP_CRYPTO_RSA_PRIME))
			return(0);
		mp_crypto_bn_from_be(out, _WP, ws->noise, MP_CRYPTO_RSA_PRIME);
		/* Top two bits so n = p*q has exactly nlen bits (A.1.3 step 4.4).
		 * Low two bits forced so p = 3 (mod 4) and v2(p-1) = 1. The step of
		 * 4 stays in that class. Existing keys are not passed through here. */
		out[_WP - 1] |= 0xC0000000u;
		out[0] |= 3u;
		for(step = 0; step < 4096; step++) {
			ws->draw_ok = 1;
			if(_trial(out) && mp_crypto_bn_prime(out, _WP, rounds, _fill, ws) == YES) {
				if(!ws->draw_ok)
					return(0);
				return(1);
			}
			if(!ws->draw_ok)
				return(0);
			if(mp_crypto_bn_add(out, out, ws->t, _WP))
				break;
		}
	}
	return(0);
}

/* d = e^{-1} mod lcm(p-1, q-1). p-1 and q-1 stay in ws->m1 and ws->m2. */
static int _private_d(struct _rsa_ws *ws) {
	mp_crypto_bn_zero(ws->h, _WP);
	ws->h[0] = 1;
	mp_crypto_bn_sub(ws->m1, ws->p, ws->h, _WP);
	mp_crypto_bn_sub(ws->m2, ws->q, ws->h, _WP);
	mp_crypto_bn_copy(ws->acc, ws->m1, _WP);
	mp_crypto_bn_copy(ws->d, ws->m2, _WP);
	mp_crypto_bn_gcd(ws->t, ws->acc, ws->d, _WP);
	if(!_div_n(ws, ws->acc, ws->m1, ws->t, _WP))
		return(0);
	mp_crypto_bn_mul(ws->wide, ws->acc, ws->m2, _WP);
	if(!_d_from_phi(ws, ws->d, ws->wide, _WM))
		return(0);
	/* d > 2^(nlen/2) accepts the pair. A short d is another candidate. */
	return(mp_ct_public((uint32_t)_d_big(ws->d)) ? 1 : 0);
}

static mp_ret_t _rsa_keypair_locked(struct _rsa_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_hmac_drbg_t drbg;
	uint8_t *key = priv;

	if(!seed || seedlen < 32 || !priv || !pub)
		return(FALSE);
	if(mp_crypto_hmac_drbg_init(&drbg, "SHA256", seed, seedlen, "RSA", 3, NULL, 0) != TRUE)
		return(FALSE);
	ws->drbg = &drbg;
	{
		int attempt, qt, built;

		built = 0;
		for(attempt = 0; attempt < 4 && !built; attempt++) {
			if(!_prime(ws, ws->p))
				goto fail;
			for(qt = 0; qt < 8; qt++) {
				if(!_prime(ws, ws->q))
					goto fail;
				if(_words_eq(ws->p, ws->q, _WP) || !_pair_ok(ws, ws->p, ws->q))
					continue;
				if(!_private_d(ws))
					continue;
				built = 1;
				break;
			}
		}
		if(!built)
			goto fail;
	}
	mp_crypto_bn_mod(ws->dp, ws->d, _WM, ws->m1, _WP);
	mp_crypto_bn_mod(ws->dq, ws->d, _WM, ws->m2, _WP);
	/* q^(p-2) ≡ q^{-1} (mod p) */
	mp_crypto_bn_zero(ws->h, _WP);
	ws->h[0] = 2;
	if(mp_crypto_bn_sub(ws->t, ws->p, ws->h, _WP))
		goto fail;
	if(mp_crypto_bn_modexp(ws->qinv, ws->q, ws->t, _WP, ws->p, _WP) != TRUE)
		goto fail;
	mp_crypto_bn_mul(ws->n, ws->p, ws->q, _WP);

	mp_crypto_bn_to_be(key, MP_CRYPTO_RSA_MODULUS, ws->n, _WM);
	key[MP_CRYPTO_RSA_OFF_E] = 0x00;
	key[MP_CRYPTO_RSA_OFF_E + 1] = 0x01;
	key[MP_CRYPTO_RSA_OFF_E + 2] = 0x00;
	key[MP_CRYPTO_RSA_OFF_E + 3] = 0x01;
	mp_crypto_bn_to_be(key + MP_CRYPTO_RSA_OFF_D, MP_CRYPTO_RSA_MODULUS, ws->d, _WM);
	mp_crypto_bn_to_be(key + MP_CRYPTO_RSA_OFF_P, MP_CRYPTO_RSA_PRIME, ws->p, _WP);
	mp_crypto_bn_to_be(key + MP_CRYPTO_RSA_OFF_Q, MP_CRYPTO_RSA_PRIME, ws->q, _WP);
	mp_crypto_bn_to_be(key + MP_CRYPTO_RSA_OFF_DP, MP_CRYPTO_RSA_PRIME, ws->dp, _WP);
	mp_crypto_bn_to_be(key + MP_CRYPTO_RSA_OFF_DQ, MP_CRYPTO_RSA_PRIME, ws->dq, _WP);
	mp_crypto_bn_to_be(key + MP_CRYPTO_RSA_OFF_QINV, MP_CRYPTO_RSA_PRIME, ws->qinv, _WP);
	memcpy(pub, key, MP_CRYPTO_RSA_PUB);
	mp_crypto_hmac_drbg_free(&drbg);
	_wipe(ws);
	return(TRUE);
fail:
	mp_crypto_hmac_drbg_free(&drbg);
	_wipe(ws);
	return(FALSE);
}


mp_ret_t mp_crypto_rsa_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	mp_ret_t ret;

	key = _rsa_take(&slot);
	bn = mp_crypto_bn_enter();
	ret = _rsa_keypair_locked(&_rsa_ws[slot], seed, seedlen, priv, pub);
	mp_crypto_bn_leave(bn);
	_rsa_give(slot, key);
	return(ret);
}

static unsigned int _rsa_sign_fuse_locked(struct _rsa_ws *ws, const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	static mp_bool_t said;

	if(!sig || (!msg && len) || !wrapped || wrappedlen != MP_CRYPTO_RSA_FUSE_WRAPPED)
		return(0);
	if(MP_CRYPTO_RSA_MODULUS != 384) {
		if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO)
			mp_printk("RSA: a fuse signature is 3072 bits");
		return(0);
	}
#ifdef MP_ARCH_FUSE
	{
		unsigned int n;

		if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_DS) != YES)
			return(0);
		_encode(ws, msg, len);
		n = mp_arch_rsa_sign_fuse(fuse->slot, wrapped, ws->raw, sig);
		if(!n && __atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO)
			mp_printk("RSA: the accelerator refused the fuse");
		_wipe(ws);
		return(n);
	}
#else
	(void)fuse;
	(void)ws;
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO)
		mp_printk("RSA: this build has no fuse");
	return(0);
#endif
}



/**
 * @brief Sign with a wrapped private key
 *
 * PKCS#1 v1.5 SHA-256, same encoding as mp_crypto_rsa_sign(). The private key
 * is the wrapped blob and the fuse slot unwraps it inside the peripheral.
 *
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_DS
 * @param[in] wrapped MP_CRYPTO_RSA_FUSE_WRAPPED bytes, IV then Y, M, r and the box
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig MP_CRYPTO_RSA_SIG bytes
 * @return MP_CRYPTO_RSA_SIG, or 0 when the slot or the block refuses
 */
unsigned int mp_crypto_rsa_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key, bn;
	unsigned int slot;
	unsigned int ret;

	key = _rsa_take(&slot);
	bn = mp_crypto_bn_enter();
	ret = _rsa_sign_fuse_locked(&_rsa_ws[slot], fuse, wrapped, wrappedlen, msg, len, sig);
	mp_crypto_bn_leave(bn);
	_rsa_give(slot, key);
	return(ret);
}


/**@}*/

#endif
