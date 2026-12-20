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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_MLDSA

#include "mldsa.h"
#include <string.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonMldsa ML-DSA

@ingroup mpCommon

@brief Module-lattice signatures, FIPS 204, ML-DSA-44 / 65 / 87

The security level is a build setting (MP_CRYPTO_MLDSA_LEVEL = 2, 3 or 5) that
selects ML-DSA-44, ML-DSA-65 or ML-DSA-87. The modulus q = 8380417, the
ring is Z_q[x]/(x^256+1) and the NTT root is zeta = 1753. Keys and
signatures are fixed-length byte strings (see mldsa.h for the sizes).

Signing reduces with Montgomery multiplication and branch-free Power2Round,
Decompose and norm checks, so those steps do not branch on a secret
coefficient. The rejection decision is public. ExpandA, the zeta table and
SampleInBall follow public data and may take variable time. Whether the
compiled code keeps that shape depends on the target. mp_crypto_mldsa_sign()
is hedged: rnd comes from the RNG when that module is linked and
MP_CRYPTO_MLDSA_DETERMINISTIC is off, and is 0 otherwise.
mp_crypto_mldsa_sign_rnd() takes the 32-byte rnd. MP_CRYPTO_MLDSA_SLOTS
workspaces run at once on different cores; a caller waits for a free one.
The page only verifies a stored signature. With MP_CRYPTO_SCA the stored
key and both key generation and signing run on two shares (see
_mldsa_sign_sca and _mldsa_keypair_sca). s1, s2, t0, y and w stay
arithmetic shares modulo q. A missing mask entropy returns 0 or FALSE
without writing. HighBits(w) stays shared through the hash that builds c~.
c~ is opened after that hash. An accepted iteration puts it in the
signature; a rejected iteration reveals only the hash. A successful
signature writes the refreshed shares back once.

@{
*/

/* ---- field arithmetic over Z_q ---------------------------------------- *
 * -q^{-1} mod 2^32. _redc(x) = x * 2^{-32} mod q, in [0, 2q) for x < q*2^32.
 * _R2 = 2^64 mod q brings that back to x mod q. */

#define _Q      8380417
#define _QINV   58728449u          /* q^{-1} mod 2^32 */
#define _QINVN  (0u - _QINV)       /* -q^{-1} mod 2^32, for unsigned REDC */
#define _R2     2365951

static uint32_t _redc(uint64_t a) {
	uint32_t m = (uint32_t)mp_ct_mul((uint32_t)a, _QINVN);
	uint64_t t = mp_ct_mul(m, (uint32_t)_Q);

	return((uint32_t)((a + t) >> 32));
}

/* x < q^2. */
static uint32_t _modq(uint64_t x) {
	uint32_t r = _redc(x);
	uint32_t s = _redc(mp_ct_mul(r, _R2));

	s -= mp_ct_mask(mp_ct_ge(s, _Q)) & (uint32_t)_Q;
	s -= mp_ct_mask(mp_ct_ge(s, _Q)) & (uint32_t)_Q;
	return(s);
}

static uint32_t _mulmod(uint32_t a, uint32_t b) {
	return(_modq(mp_ct_mul(a, b)));
}

/* x in [-2q, 2q). */
static uint32_t _modq_i(int32_t x) {
	uint32_t neg = (uint32_t)x >> 31;

	x += (int32_t)(mp_ct_mask(neg) & (uint32_t)_Q);
	neg = (uint32_t)x >> 31;
	x += (int32_t)(mp_ct_mask(neg) & (uint32_t)_Q);
	x -= (int32_t)(mp_ct_mask(mp_ct_ge((uint32_t)x, _Q)) & (uint32_t)_Q);
	return((uint32_t)x);
}

static uint32_t _addmod(uint32_t a, uint32_t b) {
	uint32_t r = a + b;

	return(r - (mp_ct_mask(mp_ct_ge(r, _Q)) & (uint32_t)_Q));
}

static uint32_t _submod(uint32_t a, uint32_t b) {
	return(_addmod(a, _Q - b));
}

static uint32_t _powmod(uint32_t base, uint32_t exp) {
	uint32_t r = 1, b = base;

	while(exp) {
		if(exp & 1)
			r = _mulmod(r, b);
		b = _mulmod(b, b);
		exp >>= 1;
	}
	return(r);
}

/* a in (-q, 2q) -> (-q/2, q/2]. */
static int32_t _cmod(int32_t a) {
	uint32_t neg = (uint32_t)a >> 31;

	a += (int32_t)(mp_ct_mask(neg) & (uint32_t)_Q);
	a -= (int32_t)(mp_ct_mask(mp_ct_ge((uint32_t)a, _Q)) & (uint32_t)_Q);
	a -= (int32_t)(mp_ct_mask(mp_ct_ge((uint32_t)a, _Q / 2 + 1)) & (uint32_t)_Q);
	return(a);
}

/* ---- rounding helpers (FIPS 204 §7.4) --------------------------------- *
 * r is a standard representative in [0, q). */

/* 2*gamma2 divides q-1: level 2 -> 190464, level 3/5 -> 523776. */
#define _G2   (2 * MP_CRYPTO_MLDSA_GAMMA2)
/* m = (q-1)/(2*gamma2): the number of high-bit buckets. level 2 -> 44, else 16. */
#define _HM   ((_Q - 1) / _G2)

static void _power2round(uint32_t r, uint32_t *r1, int32_t *r0) {
	int32_t a = (int32_t)r;
	int32_t a1 = (a + (1 << (MP_CRYPTO_MLDSA_D - 1)) - 1) >> MP_CRYPTO_MLDSA_D;

	*r1 = (uint32_t)a1;
	*r0 = a - (a1 << MP_CRYPTO_MLDSA_D);
}

static void _decompose(uint32_t r, uint32_t *r1, int32_t *r0) {
	int32_t a = (int32_t)r;
	int32_t a1 = (a + 127) >> 7;
	int32_t a0;
	int32_t over;

#if MP_CRYPTO_MLDSA_GAMMA2 == (MP_CRYPTO_MLDSA_Q - 1) / 88
	a1 = (int32_t)((mp_ct_mul((uint32_t)a1, 11275u) + ((uint64_t)1 << 23)) >> 24);
	a1 = (int32_t)((uint32_t)a1 & ~mp_ct_mask(mp_ct_ge((uint32_t)a1, 44)));
#elif MP_CRYPTO_MLDSA_GAMMA2 == (MP_CRYPTO_MLDSA_Q - 1) / 32
	a1 = (int32_t)((mp_ct_mul((uint32_t)a1, 1025u) + ((uint64_t)1 << 21)) >> 22);
	a1 &= 15;
#else
#error "gamma2"
#endif
	a0 = a - (int32_t)mp_ct_mul((uint32_t)a1, (uint32_t)_G2);
	over = (int32_t)((_Q - 1) / 2) - a0;
	a0 -= (int32_t)(mp_ct_mask((uint32_t)over >> 31) & (uint32_t)_Q);
	*r1 = (uint32_t)a1;
	*r0 = a0;
}

#ifdef MP_CRYPTO_SCA
__attribute__((unused))
#endif
static uint32_t _highbits(uint32_t r) {
	uint32_t h; int32_t l;
	_decompose(r, &h, &l);
	return h;
}

#ifdef MP_CRYPTO_SCA
__attribute__((unused))
#endif
static int32_t _lowbits(uint32_t r) {
	uint32_t h; int32_t l;
	_decompose(r, &h, &l);
	return l;
}

/* MakeHint(u, r): 1 iff adding u to r changes the high bits. Constant time. */
#ifdef MP_CRYPTO_SCA
__attribute__((unused))
#endif
static uint32_t _makehint(int32_t u, uint32_t r) {
	uint32_t h1 = _highbits(r);
	uint32_t h2 = _highbits(_modq_i((int32_t)((int64_t)r + u)));
	int32_t d = (int32_t)h1 - (int32_t)h2;
	uint32_t ad = (uint32_t)((d ^ (d >> 31)) - (d >> 31));   /* |d| */
	return ((ad | (0u - ad)) >> 31) & 1;
}

/* UseHint(h, r): reconstruct the signer's high bits from r and the hint. */
static uint32_t _usehint(uint32_t h, uint32_t r) {
	uint32_t h1; int32_t r0;
	_decompose(r, &h1, &r0);
	uint32_t w;
	if(h) {
		if(r0 > 0) w = (h1 + 1) % _HM;
		else       w = (h1 + _HM - 1) % _HM;
	} else {
		w = h1;
	}
	return w;
}

/* ---- NTT (FIPS 204 §7.5) ---------------------------------------------- *
 * zeta = 1753 is a 512th root of unity. zetas[i] = zeta^BitRev8(i) mod q,
 * computed once at first use (public values, no secret). The forward and
 * inverse butterflies are fixed loops over the full state, so they are
 * constant time. 256^-1 mod q = 8347681 (FIPS 204, Alg 42). */

static uint32_t _bitrev8(uint32_t b) {
	b = ((b & 0xF0) >> 4) | ((b & 0x0F) << 4);
	b = ((b & 0xCC) >> 2) | ((b & 0x33) << 2);
	b = ((b & 0xAA) >> 1) | ((b & 0x55) << 1);
	return b & 0xFF;
}

static uint32_t _zetas[256];
static int _zetas_ready = 0;

/* Public table. A pool of one so two cores do not fill it together. */
MP_CRYPTO_POOL(_mldsa_init, 1);

static void _zetas_init(void) {
	unsigned int slot;
	mp_crypto_lock_t key;
	uint32_t i;

	if(__atomic_load_n(&_zetas_ready, __ATOMIC_ACQUIRE))
		return;
	key = mp_crypto_pool_take(&_mldsa_init, &slot);
	if(!__atomic_load_n(&_zetas_ready, __ATOMIC_RELAXED)) {
		_zetas[0] = 1;
		for(i = 1; i < 256; i++)
			_zetas[i] = _powmod(MP_CRYPTO_MLDSA_ZETA, _bitrev8(i));
		__atomic_store_n(&_zetas_ready, 1, __ATOMIC_RELEASE);
	}
	mp_crypto_pool_give(&_mldsa_init, slot, key);
}

static void _ntt(uint32_t *a) {
	_zetas_init();
	unsigned int k = 0, len = 128;
	while(len >= 1) {
		unsigned int start = 0;
		while(start < MP_CRYPTO_MLDSA_N) {
			k++;
			uint32_t z = _zetas[k];
			for(unsigned int j = start; j < start + len; j++) {
				uint32_t t = _mulmod(z, a[j + len]);
				a[j + len] = _submod(a[j], t);
				a[j] = _addmod(a[j], t);
			}
			start += 2 * len;
		}
		len >>= 1;
	}
}

static void _intt(uint32_t *a) {
	_zetas_init();
	unsigned int k = 256, len = 1;
	while(len < MP_CRYPTO_MLDSA_N) {
		unsigned int start = 0;
		while(start < MP_CRYPTO_MLDSA_N) {
			k--;
			uint32_t z = _Q - _zetas[k];
			for(unsigned int j = start; j < start + len; j++) {
				uint32_t t = a[j];
				a[j] = _addmod(t, a[j + len]);
				a[j + len] = _mulmod(z, _submod(t, a[j + len]));
			}
			start += 2 * len;
		}
		len <<= 1;
	}
	uint32_t f = 8347681;   /* 256^-1 mod q */
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_N; i++)
		a[i] = _mulmod(a[i], f);
}

/* pointwise product of two NTT representations. */
static void _pmul(uint32_t *out, const uint32_t *a, const uint32_t *b) {
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_N; i++)
		out[i] = _mulmod(a[i], b[i]);
}

/* out = a + b (pointwise, NTT domain). */
static void _padd(uint32_t *out, const uint32_t *a, const uint32_t *b) {
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_N; i++)
		out[i] = _addmod(a[i], b[i]);
}

/* ---- bit packing (FIPS 204 Alg 16–21) --------------------------------- */

static unsigned int _bitlen(uint32_t x) {
	unsigned int b = 0;
	while(x) { b++; x >>= 1; }
	return b;
}

/* pack 256 coeffs (each in [0,b]) at bitlen(b) bits, little-endian bits. */
static void _simplebitpack(uint8_t *out, const int32_t *w, uint32_t b) {
	unsigned int bits = _bitlen(b);
	unsigned int nbytes = 32 * bits;
	memset(out, 0, nbytes);
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_N; i++) {
		uint32_t v = (uint32_t)w[i];
		for(unsigned int k = 0; k < bits; k++) {
			unsigned int p = i * bits + k;
			if((v >> k) & 1) out[p >> 3] |= (uint8_t)(1u << (p & 7));
		}
	}
}

/* pack 256 coeffs (each in [-a,b]) at bitlen(a+b) bits, storing coeff+a. */
static void _bitpack(uint8_t *out, const int32_t *w, uint32_t a, uint32_t b) {
	unsigned int bits = _bitlen(a + b);
	unsigned int nbytes = 32 * bits;
	memset(out, 0, nbytes);
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_N; i++) {
		uint32_t v = (uint32_t)(w[i] + (int32_t)a);
		for(unsigned int k = 0; k < bits; k++) {
			unsigned int p = i * bits + k;
			if((v >> k) & 1) out[p >> 3] |= (uint8_t)(1u << (p & 7));
		}
	}
}

static void _simplebitunpack(int32_t *w, const uint8_t *buf, uint32_t b) {
	unsigned int bits = _bitlen(b);
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_N; i++) {
		uint32_t v = 0;
		for(unsigned int k = 0; k < bits; k++) {
			unsigned int p = i * bits + k;
			v |= (uint32_t)((buf[p >> 3] >> (p & 7)) & 1) << k;
		}
		w[i] = (int32_t)v;
	}
}

static void _bitunpack(int32_t *w, const uint8_t *buf, uint32_t a, uint32_t b) {
	unsigned int bits = _bitlen(a + b);
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_N; i++) {
		uint32_t v = 0;
		for(unsigned int k = 0; k < bits; k++) {
			unsigned int p = i * bits + k;
			v |= (uint32_t)((buf[p >> 3] >> (p & 7)) & 1) << k;
		}
		w[i] = (int32_t)v - (int32_t)a;
	}
}

/* hint pack: k polynomials of 256 binary coeffs, at most omega ones total. */
static void _hintbitpack(uint8_t *out, const int32_t (*h)[MP_CRYPTO_MLDSA_N]) {
	memset(out, 0, MP_CRYPTO_MLDSA_OMEGA + MP_CRYPTO_MLDSA_K);
	unsigned int idx = 0;
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		for(unsigned int j = 0; j < MP_CRYPTO_MLDSA_N && idx < MP_CRYPTO_MLDSA_OMEGA; j++) {
			if(h[i][j] != 0) { out[idx] = (uint8_t)j; idx++; }
		}
		out[MP_CRYPTO_MLDSA_OMEGA + i] = (uint8_t)idx;
	}
}

/* hint unpack: returns 1 on success, 0 on malformed input. */
static int _hintbitunpack(int32_t (*h)[MP_CRYPTO_MLDSA_N], const uint8_t *buf) {
	memset(h, 0, MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N * sizeof(int32_t));
	unsigned int idx = 0;
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		if(buf[MP_CRYPTO_MLDSA_OMEGA + i] < idx || buf[MP_CRYPTO_MLDSA_OMEGA + i] > MP_CRYPTO_MLDSA_OMEGA)
			return 0;
		unsigned int first = idx;
		while(idx < buf[MP_CRYPTO_MLDSA_OMEGA + i]) {
			if(idx > first && buf[idx - 1] >= buf[idx]) return 0;
			h[i][buf[idx]] = 1;
			idx++;
		}
	}
	for(; idx < MP_CRYPTO_MLDSA_OMEGA; idx++)
		if(buf[idx] != 0) return 0;
	return 1;
}

/* ---- sampling (FIPS 204 §7.3) ---------------------------------------- *
 * G = SHAKE-128, H = SHAKE-256. Seeds are public (rho) or secret (rho', K),
 * but the squeeze loops only depend on lengths, so no secret branch. */

/* CoeffFromThreeBytes: z = 2^16*b2' + 2^8*b1 + b0, b2' = b2 with top bit cleared.
 * Returns z in [0,q) or -1 (reject). */
static int32_t _coeff3(uint8_t b0, uint8_t b1, uint8_t b2) {
	uint32_t z2 = b2;
	if(z2 > 127) z2 -= 128;
	uint32_t z = (z2 << 16) | ((uint32_t)b1 << 8) | b0;
	return (z < _Q) ? (int32_t)z : -1;
}

/* CoeffFromHalfByte. A result outside [-eta, eta] is the reject.
 * -1 is a legal coefficient, so it cannot be the reject signal. */
static int32_t _coeffhalf(uint8_t b) {
	if(MP_CRYPTO_MLDSA_ETA == 2) {
		/* b mod 5 for b < 15 without a divide or long multiply: the nibble is a secret coefficient */
		if(b < 15) return 2 - (int32_t)(b - 5u * (((uint32_t)b * 13u) >> 6));
		return 100;
	}
	if(MP_CRYPTO_MLDSA_ETA == 4) {
		if(b < 9) return 4 - (int32_t)b;
		return 100;
	}
	return 100;
}

/* RejNTTPoly: uniform in [0,q) via SHAKE-128 (G). seed is 34 bytes. */
static void _rejnttpoly(uint32_t *a, const uint8_t *seed) {
	mp_crypto_shake128_t ctx;
	mp_crypto_shake128_init(&ctx);
	mp_crypto_shake128_absorb(&ctx, seed, 34);
	mp_crypto_shake128_finalize(&ctx);
	unsigned int i = 0;
	while(i < MP_CRYPTO_MLDSA_N) {
		uint8_t buf[3];
		mp_crypto_shake128_squeeze(&ctx, buf, 3);
		int32_t z = _coeff3(buf[0], buf[1], buf[2]);
		if(z >= 0) a[i++] = (uint32_t)z;
	}
}

/* RejBoundedPoly: coeffs in [-eta, eta] via SHAKE-256 (H). seed is 66 bytes. */
static void _rejboundedpoly(int32_t *a, const uint8_t *seed) {
	mp_crypto_shake256_t ctx;
	mp_crypto_shake256_init(&ctx);
	mp_crypto_shake256_absorb(&ctx, seed, 66);
	mp_crypto_shake256_finalize(&ctx);
	unsigned int i = 0;
	while(i < MP_CRYPTO_MLDSA_N) {
		uint8_t b;
		mp_crypto_shake256_squeeze(&ctx, &b, 1);
		int32_t z0 = _coeffhalf(b & 0x0F);
		int32_t z1 = _coeffhalf(b >> 4);
		if(z0 <= (int32_t)MP_CRYPTO_MLDSA_ETA) a[i++] = z0;
		if(z1 <= (int32_t)MP_CRYPTO_MLDSA_ETA && i < MP_CRYPTO_MLDSA_N) a[i++] = z1;
	}
	mp_crypto_wipe(&ctx, sizeof(ctx));
}

/* ExpandA: k x l matrix of NTT polys from rho (32 bytes). */
static void _expandA(uint32_t *Ahat, const uint8_t *rho) {
	uint8_t seed[34];
	memcpy(seed, rho, 32);
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		for(unsigned int j = 0; j < MP_CRYPTO_MLDSA_L; j++) {
			/* rho || column || row */
			seed[32] = (uint8_t)j;
			seed[33] = (uint8_t)i;
			_rejnttpoly(&Ahat[(i * MP_CRYPTO_MLDSA_L + j) * MP_CRYPTO_MLDSA_N], seed);
		}
	}
}

/* ExpandS: s1 (l polys) and s2 (k polys) from rho' (64 bytes). */
static void _expandS(int32_t *s1, int32_t *s2, const uint8_t *rhop) {
	uint8_t seed[66];
	memcpy(seed, rhop, 64);
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		seed[64] = (uint8_t)(i & 0xFF);
		seed[65] = (uint8_t)(i >> 8);
		_rejboundedpoly(&s1[i * MP_CRYPTO_MLDSA_N], seed);
	}
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		unsigned int r = i + MP_CRYPTO_MLDSA_L;
		seed[64] = (uint8_t)(r & 0xFF);
		seed[65] = (uint8_t)(r >> 8);
		_rejboundedpoly(&s2[i * MP_CRYPTO_MLDSA_N], seed);
	}
	mp_crypto_wipe(seed, sizeof(seed));
}

/* ExpandMask: y (l polys) in [-(gamma1-1), gamma1].
 * seed = rho'' || uint16le(k + i). The bytes are BitPack's, gamma1 - coeff. */
#ifdef MP_CRYPTO_SCA
__attribute__((unused))
#endif
static void _expandmask(int32_t *y, const uint8_t *rhopp, unsigned int k) {
	uint8_t seed[66];
	uint8_t buf[640];
	unsigned int nbytes = 32 * _bitlen(2 * MP_CRYPTO_MLDSA_GAMMA1 - 1);
	unsigned int i, n;

	memcpy(seed, rhopp, 64);
	for(i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		unsigned int index = k + i;

		seed[64] = (uint8_t)(index & 0xFF);
		seed[65] = (uint8_t)(index >> 8);
		mp_crypto_shake256(buf, nbytes, seed, 66);
		_bitunpack(&y[i * MP_CRYPTO_MLDSA_N], buf, MP_CRYPTO_MLDSA_GAMMA1 - 1, MP_CRYPTO_MLDSA_GAMMA1);
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			y[i * MP_CRYPTO_MLDSA_N + n] = 1 - y[i * MP_CRYPTO_MLDSA_N + n];
	}
	mp_crypto_wipe(seed, sizeof(seed));
	mp_crypto_wipe(buf, sizeof(buf));
}

/* SampleInBall: poly with tau coefficients in {-1,1}, rest 0, from c~ (hash). */
static void _sampleinball(int32_t *c, const uint8_t *seed, unsigned int slen) {
	memset(c, 0, MP_CRYPTO_MLDSA_N * sizeof(int32_t));
	mp_crypto_shake256_t ctx;
	mp_crypto_shake256_init(&ctx);
	mp_crypto_shake256_absorb(&ctx, seed, slen);
	mp_crypto_shake256_finalize(&ctx);
	uint8_t s[8];
	mp_crypto_shake256_squeeze(&ctx, s, 8);
	for(unsigned int i = MP_CRYPTO_MLDSA_N - MP_CRYPTO_MLDSA_TAU; i < MP_CRYPTO_MLDSA_N; i++) {
		uint8_t b;
		do { mp_crypto_shake256_squeeze(&ctx, &b, 1); } while(b > i);
		c[i] = c[b];
		unsigned int bit = i - (MP_CRYPTO_MLDSA_N - MP_CRYPTO_MLDSA_TAU);
		int32_t sign = 1 - 2 * (int32_t)((s[bit >> 3] >> (bit & 7)) & 1);
		c[b] = sign;
	}
	mp_crypto_wipe(&ctx, sizeof(ctx));
	mp_crypto_wipe(s, sizeof(s));
}

/* ---- key / signature encoding (FIPS 204 Alg 22–28) -------------------- */

#define _T1BITS   10                                   /* bitlen(q-1) - d = 23 - 13 */
#define _T1BOUND  ((1u << _T1BITS) - 1)                 /* 1023 */
#define _T1BYTES  (32 * _T1BITS)                        /* 320 bytes/poly */
#define _ETA2B   (32 * _bitlen(2 * MP_CRYPTO_MLDSA_ETA))       /* s1/s2 poly bytes */
#define _T0A     ((1u << (MP_CRYPTO_MLDSA_D - 1)) - 1)         /* 4095 */
#define _T0B     (1u << (MP_CRYPTO_MLDSA_D - 1))               /* 4096 */
#define _T0BYTES (32 * _bitlen(_T0A + _T0B))            /* 416 bytes/poly */
#define _ZBYTES  (32 * _bitlen(2 * MP_CRYPTO_MLDSA_GAMMA1 - 1))/* z poly bytes */

static void _pkencode(uint8_t *pk, const uint8_t *rho, const int32_t (*t1)[MP_CRYPTO_MLDSA_N]) {
	memcpy(pk, rho, 32);
	uint8_t *p = pk + 32;
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		_simplebitpack(p, t1[i], _T1BOUND);
		p += _T1BYTES;
	}
}

static void _pkdecode(uint8_t *rho, int32_t (*t1)[MP_CRYPTO_MLDSA_N], const uint8_t *pk) {
	memcpy(rho, pk, 32);
	const uint8_t *p = pk + 32;
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		_simplebitunpack(t1[i], p, _T1BOUND);
		p += _T1BYTES;
	}
}

static void _skencode(uint8_t *sk, const uint8_t *rho, const uint8_t *K,
		const uint8_t *tr, const int32_t *s1, const int32_t *s2,
		const int32_t (*t0)[MP_CRYPTO_MLDSA_N]) {
	uint8_t *p = sk;
	memcpy(p, rho, 32); p += 32;
	memcpy(p, K, 32); p += 32;
	memcpy(p, tr, 64); p += 64;
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		_bitpack(p, &s1[i * MP_CRYPTO_MLDSA_N], MP_CRYPTO_MLDSA_ETA, MP_CRYPTO_MLDSA_ETA);
		p += _ETA2B;
	}
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		_bitpack(p, &s2[i * MP_CRYPTO_MLDSA_N], MP_CRYPTO_MLDSA_ETA, MP_CRYPTO_MLDSA_ETA);
		p += _ETA2B;
	}
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		_bitpack(p, t0[i], _T0A, _T0B);
		p += _T0BYTES;
	}
}

static void _skdecode(uint8_t *rho, uint8_t *K, uint8_t *tr,
		int32_t *s1, int32_t *s2, int32_t (*t0)[MP_CRYPTO_MLDSA_N], const uint8_t *sk) {
	const uint8_t *p = sk;
	memcpy(rho, p, 32); p += 32;
	memcpy(K, p, 32); p += 32;
	memcpy(tr, p, 64); p += 64;
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		_bitunpack(&s1[i * MP_CRYPTO_MLDSA_N], p, MP_CRYPTO_MLDSA_ETA, MP_CRYPTO_MLDSA_ETA);
		p += _ETA2B;
	}
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		_bitunpack(&s2[i * MP_CRYPTO_MLDSA_N], p, MP_CRYPTO_MLDSA_ETA, MP_CRYPTO_MLDSA_ETA);
		p += _ETA2B;
	}
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		_bitunpack(t0[i], p, _T0A, _T0B);
		p += _T0BYTES;
	}
}

static void _sigencode(uint8_t *sig, const uint8_t *chat,
		const int32_t *z, const int32_t (*h)[MP_CRYPTO_MLDSA_N]) {
	mp_ct_public_mem(z, sizeof(int32_t) * MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N);
	mp_ct_public_mem(h, sizeof(int32_t) * MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N);
	memcpy(sig, chat, MP_CRYPTO_MLDSA_CHASH);
	uint8_t *p = sig + MP_CRYPTO_MLDSA_CHASH;
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		int32_t tmp[MP_CRYPTO_MLDSA_N];
		unsigned int n;

		/* same gamma1 - coeff encoding as ExpandMask and the signature */
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			tmp[n] = 1 - z[i * MP_CRYPTO_MLDSA_N + n];
		_bitpack(p, tmp, MP_CRYPTO_MLDSA_GAMMA1 - 1, MP_CRYPTO_MLDSA_GAMMA1);
		p += _ZBYTES;
		mp_crypto_wipe(tmp, sizeof(tmp));
	}
	_hintbitpack(p, h);
}

static int _sigdecode(uint8_t *chat, int32_t *z, int32_t (*h)[MP_CRYPTO_MLDSA_N],
		const uint8_t *sig) {
	memcpy(chat, sig, MP_CRYPTO_MLDSA_CHASH);
	const uint8_t *p = sig + MP_CRYPTO_MLDSA_CHASH;
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		unsigned int n;
		/* BitPack stores gamma1 - z, not z + (gamma1 - 1). */
		_bitunpack(&z[i * MP_CRYPTO_MLDSA_N], p, MP_CRYPTO_MLDSA_GAMMA1 - 1, MP_CRYPTO_MLDSA_GAMMA1);
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			z[i * MP_CRYPTO_MLDSA_N + n] = 1 - z[i * MP_CRYPTO_MLDSA_N + n];
		p += _ZBYTES;
	}
	return _hintbitunpack(h, p);
}

static void _w1encode(uint8_t *out, const int32_t (*w1)[MP_CRYPTO_MLDSA_N]) {
	uint8_t *p = out;
	unsigned int wb = 32 * _bitlen(_HM - 1);
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		_simplebitpack(p, w1[i], _HM - 1);
		p += wb;
	}
}

/* ---- hash helpers (FIPS 204 §7.1: H = SHAKE-256, G = SHAKE-128) -------- */

/* (rho, rho', K) = H(xi || u8(k) || u8(l), 128) = 32 + 64 + 32 bytes. */
static void _h_seed(uint8_t *rho, uint8_t *rhop, uint8_t *K, const uint8_t *xi) {
	uint8_t seed[34];
	memcpy(seed, xi, 32);
	seed[32] = (uint8_t)MP_CRYPTO_MLDSA_K;
	seed[33] = (uint8_t)MP_CRYPTO_MLDSA_L;
	uint8_t out[128];
	mp_crypto_shake256(out, 128, seed, 34);
	memcpy(rho, out, 32);
	memcpy(rhop, out + 32, 64);
	memcpy(K, out + 96, 32);
	mp_crypto_wipe(seed, sizeof(seed));
	mp_crypto_wipe(out, sizeof(out));
}

/* mu = H(BytesToBits(tr) || M', 64); M' bytes = 0x00 || len(ctx) || ctx || M.
 * Empty context here, so M' = 0x00 || 0x00 || msg. */
static void _h_mu(uint8_t *mu, const uint8_t *tr, const uint8_t *msg, unsigned int mlen) {
	mp_crypto_shake256_t ctx;
	mp_crypto_shake256_init(&ctx);
	mp_crypto_shake256_absorb(&ctx, tr, 64);
	uint8_t pre[2] = { 0, 0 };
	mp_crypto_shake256_absorb(&ctx, pre, 2);
	mp_crypto_shake256_absorb(&ctx, msg, mlen);
	mp_crypto_shake256_finalize(&ctx);
	mp_crypto_shake256_squeeze(&ctx, mu, 64);
	mp_crypto_wipe(&ctx, sizeof(ctx));
}

/* rho'' = H(K || rnd || mu, 64). */
#ifdef MP_CRYPTO_SCA
__attribute__((unused))
#endif
static void _h_rhopp(uint8_t *rhopp, const uint8_t *K, const uint8_t *rnd, const uint8_t *mu) {
	mp_crypto_shake256_t ctx;
	mp_crypto_shake256_init(&ctx);
	mp_crypto_shake256_absorb(&ctx, K, 32);
	mp_crypto_shake256_absorb(&ctx, rnd, 32);
	mp_crypto_shake256_absorb(&ctx, mu, 64);
	mp_crypto_shake256_finalize(&ctx);
	mp_crypto_shake256_squeeze(&ctx, rhopp, 64);
	mp_crypto_wipe(&ctx, sizeof(ctx));
}

/* c~ = H(mu || w1Encode(w1), ceil(lambda/4)). FIPS 204. */
static void _h_chat(uint8_t *chat, const uint8_t *mu, const uint8_t *w1bytes, unsigned int w1len) {
	mp_crypto_shake256_t ctx;
	mp_crypto_shake256_init(&ctx);
	mp_crypto_shake256_absorb(&ctx, mu, 64);
	mp_crypto_shake256_absorb(&ctx, w1bytes, w1len);
	mp_crypto_shake256_finalize(&ctx);
	mp_crypto_shake256_squeeze(&ctx, chat, MP_CRYPTO_MLDSA_CHASH);
	mp_crypto_wipe(&ctx, sizeof(ctx));
}

/* ---- matrix-vector product in the NTT domain ------------------------- *
 * out[i] = sum_j Ahat[i][j] (circ) vhat[j], for i in [0,k), j in [0,l). */
static void _matvec_ntt(uint32_t *out, const uint32_t *Ahat, const uint32_t *vhat) {
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		uint32_t acc[MP_CRYPTO_MLDSA_N];
		_pmul(acc, &Ahat[(i * MP_CRYPTO_MLDSA_L + 0) * MP_CRYPTO_MLDSA_N], &vhat[0 * MP_CRYPTO_MLDSA_N]);
		for(unsigned int j = 1; j < MP_CRYPTO_MLDSA_L; j++) {
			uint32_t tmp[MP_CRYPTO_MLDSA_N];
			_pmul(tmp, &Ahat[(i * MP_CRYPTO_MLDSA_L + j) * MP_CRYPTO_MLDSA_N], &vhat[j * MP_CRYPTO_MLDSA_N]);
			_padd(acc, acc, tmp);
			mp_crypto_wipe(tmp, sizeof(tmp));
		}
		memcpy(&out[i * MP_CRYPTO_MLDSA_N], acc, MP_CRYPTO_MLDSA_N * sizeof(uint32_t));
		mp_crypto_wipe(acc, sizeof(acc));
	}
}


#ifdef MP_CRYPTO_SCA
#define _SCA_YBYTES (32u * 20u)
/* 32 * bitlen(_HM - 1): 6 bits at level 2 (43), 4 bits otherwise (15). */
#if MP_CRYPTO_MLDSA_GAMMA2 == (MP_CRYPTO_MLDSA_Q - 1) / 88
#define _W1POLY (32u * 6u)
#elif MP_CRYPTO_MLDSA_GAMMA2 == (MP_CRYPTO_MLDSA_Q - 1) / 32
#define _W1POLY (32u * 4u)
#else
#error "gamma2"
#endif
/* packed Boolean shares of one iteration's hint bits */
#define _SCA_HBYTES ((MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N + 7u) / 8u)
#endif

/* One operation's buffers. Nested helpers keep their own members: a caller
 * such as _mldsa_sign_sca is live across _sca_matvec. */
struct _mldsa_ws {
	struct {
		uint32_t Ahat[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		int32_t s1[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		int32_t s2[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t s1hat[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t thathat[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		int32_t t1[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		int32_t t0[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		uint32_t tmp[MP_CRYPTO_MLDSA_N];
	} kp;
#ifndef MP_CRYPTO_SCA
	struct {
		int32_t s1[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		int32_t s2[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		int32_t t0[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		uint32_t s1hat[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t s2hat[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t t0hat[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t Ahat[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		int32_t y[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t yhat[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t what[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t w[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		int32_t w1[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		int32_t z[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		int32_t h[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		int32_t c[MP_CRYPTO_MLDSA_N];
		uint32_t chat_hat[MP_CRYPTO_MLDSA_N];
		uint32_t tmp[MP_CRYPTO_MLDSA_N];
		uint32_t t0p_hat[MP_CRYPTO_MLDSA_N];
		uint32_t s2p_hat[MP_CRYPTO_MLDSA_N];
		uint8_t chat[MP_CRYPTO_MLDSA_CHASH];
		uint8_t w1b[1024];
	} sign;
#endif
	struct {
		int32_t t1[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		uint8_t chat[MP_CRYPTO_MLDSA_CHASH];
		int32_t z[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		int32_t h[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		uint32_t Ahat[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		int32_t c[MP_CRYPTO_MLDSA_N];
		uint32_t chat_hat[MP_CRYPTO_MLDSA_N];
		uint32_t t1d_hat[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t zhat[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t matvec[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t wphat[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t wp[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		int32_t w1p[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		uint8_t w1pb[1024];
	} verify;
#ifdef MP_CRYPTO_SCA
	struct {
		uint32_t tmp[MP_CRYPTO_MLDSA_N];
		uint32_t prod[MP_CRYPTO_MLDSA_N];
	} matvec;
	struct {
		mp_crypto_mask_keccak_t ctx;
	} rhopp;
	struct {
		mp_crypto_mask_keccak_t ctx;
		uint8_t buf0[_SCA_YBYTES], buf1[_SCA_YBYTES];
	} expand_y;
	struct {
		mp_crypto_mask_keccak_t ctx;
		uint8_t b0[_W1POLY], b1[_W1POLY];
		uint8_t c0[MP_CRYPTO_MLDSA_CHASH], c1[MP_CRYPTO_MLDSA_CHASH];
	} chat;
	struct {
		uint32_t a[MP_CRYPTO_MLDSA_N], b[MP_CRYPTO_MLDSA_N], r[MP_CRYPTO_MLDSA_N];
	} refresh;
	struct {
		uint32_t s1[2][MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t s2[2][MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t t0[2][MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t A[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t y[2][MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t w[2][MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t p0[MP_CRYPTO_MLDSA_N], p1[MP_CRYPTO_MLDSA_N];
		uint32_t u0[MP_CRYPTO_MLDSA_N], u1[MP_CRYPTO_MLDSA_N];
		uint32_t chat_hat[MP_CRYPTO_MLDSA_N];
		int32_t cpoly[MP_CRYPTO_MLDSA_N];
		int32_t hint[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		uint8_t hb0[_SCA_HBYTES], hb1[_SCA_HBYTES];
		int32_t zopen[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint8_t chat[MP_CRYPTO_MLDSA_CHASH];
		uint8_t rho0[64], rho1[64];
	} sign_sca;
	struct {
		mp_crypto_mask_keccak_t ctx;
	} expand_one;
	struct {
		mp_crypto_mask_keccak_t ctx;
	} h_seed;
	struct {
		uint32_t acc[MP_CRYPTO_MLDSA_N], prod[MP_CRYPTO_MLDSA_N];
	} t_from_s;
	struct {
		uint32_t A[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t s1[2][MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		uint32_t s2[2][MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		uint32_t tcol[2][MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		int32_t t1[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
		uint8_t pk[MP_CRYPTO_MLDSA_PK_SIZE];
	} kp_sca;
	struct {
		int32_t s1[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		int32_t s2[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		int32_t t0[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
	} imp;
	struct {
		int32_t s1[MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N];
		int32_t s2[MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N];
		int32_t t0[MP_CRYPTO_MLDSA_K][MP_CRYPTO_MLDSA_N];
	} exp;
	uint8_t scratch[MP_CRYPTO_MLDSA_PRIV];
	uint16_t ord[MP_CRYPTO_MLDSA_N];
#endif
};

static struct _mldsa_ws _mldsa_ws[MP_CRYPTO_MLDSA_SLOTS];
MP_CRYPTO_POOL(_mldsa_pool, MP_CRYPTO_MLDSA_SLOTS);

#ifdef MP_CRYPTO_SCA
static mp_ret_t _mldsa_keypair_sca(struct _mldsa_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub);
__attribute__((unused))
#endif
static mp_ret_t _mldsa_keypair_fips(struct _mldsa_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	uint8_t rho[32], rhop[64], K[32], tr[64];
#define Ahat (ws->kp.Ahat)
#define s1 (ws->kp.s1)
#define s2 (ws->kp.s2)
#define s1hat (ws->kp.s1hat)
#define thathat (ws->kp.thathat)
#define t1 (ws->kp.t1)
#define t0 (ws->kp.t0)
#define tmp (ws->kp.tmp)
	mp_ret_t ret = FALSE;
	unsigned int i, n;

	if(seedlen < 32)
		goto out;
	_h_seed(rho, rhop, K, seed);
	_expandA(Ahat, rho);
	_expandS(s1, s2, rhop);
	for(i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			s1hat[i * MP_CRYPTO_MLDSA_N + n] = _modq_i(s1[i * MP_CRYPTO_MLDSA_N + n]);
		_ntt(&s1hat[i * MP_CRYPTO_MLDSA_N]);
	}
	_matvec_ntt(thathat, Ahat, s1hat);
	for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		memcpy(tmp, &thathat[i * MP_CRYPTO_MLDSA_N], MP_CRYPTO_MLDSA_N * sizeof(uint32_t));
		_intt(tmp);
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
			uint32_t r = _addmod(tmp[n], _modq_i(s2[i * MP_CRYPTO_MLDSA_N + n]));
			uint32_t hi;
			int32_t lo;

			_power2round(r, &hi, &lo);
			t1[i][n] = (int32_t)hi;
			t0[i][n] = lo;
		}
	}
	_pkencode(pub, rho, t1);
	mp_crypto_shake256(tr, 64, pub, MP_CRYPTO_MLDSA_PK_SIZE);
	_skencode(priv, rho, K, tr, s1, s2, t0);
	ret = TRUE;
out:
	mp_crypto_wipe(rho, sizeof(rho));
	mp_crypto_wipe(rhop, sizeof(rhop));
	mp_crypto_wipe(K, sizeof(K));
	mp_crypto_wipe(tr, sizeof(tr));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(s2, sizeof(s2));
	mp_crypto_wipe(s1hat, sizeof(s1hat));
	mp_crypto_wipe(thathat, sizeof(thathat));
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(tmp, sizeof(tmp));
	return(ret);
#undef Ahat
#undef s1
#undef s2
#undef s1hat
#undef thathat
#undef t1
#undef t0
#undef tmp
}

static mp_ret_t _mldsa_keypair_locked(struct _mldsa_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	return(_mldsa_keypair_sca(ws, seed, seedlen, priv, pub));
#else
	return(_mldsa_keypair_fips(ws, seed, seedlen, priv, pub));
#endif
}


/* ---- ML-DSA. KeyGen_internal (FIPS 204 Alg 6) ------------------------- */
mp_ret_t mp_crypto_mldsa_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mldsa_ws *ws;
	mp_ret_t ret;

	key = mp_crypto_pool_take(&_mldsa_pool, &slot);
	ws = &_mldsa_ws[slot];
	ret = _mldsa_keypair_locked(ws, seed, seedlen, priv, pub);
	mp_crypto_pool_give(&_mldsa_pool, slot, key);
	return(ret);
}


/* infinity norm of an int32 array of cnt coefficients. Public inputs. */
static int32_t _infnorm(const int32_t *a, unsigned int cnt) {
	int32_t m = 0;
	for(unsigned int i = 0; i < cnt; i++) {
		int32_t v = a[i];
		if(v < 0) v = -v;
		if(v > m) m = v;
	}
	return m;
}

/* 1 when |v| >= bound. v is not INT_MIN. */
#ifdef MP_CRYPTO_SCA
__attribute__((unused))
#endif
static uint32_t _abs_ge(int32_t v, uint32_t bound) {
	uint32_t s = (uint32_t)v >> 31;
	uint32_t mag = ((uint32_t)v ^ (0u - s)) + s;

	return(mp_ct_barrier(mp_ct_ge(mag, bound)));
}

#ifdef MP_CRYPTO_SCA

/* Arithmetic shares mod q: x = x0 + x1 (mod q), each share in [0, q).
 * Boolean shares: x = x0 ^ x1. Linear steps (add, NTT, public multiply)
 * run on each share. A compiler must not rejoin a pair, so a share that
 * is born from a secret is stored through mp_ct_barrier.
 *
 * What is masked follows Azouaoui, Bronchain, Cassiers, Hoffmann, Kuzovkova,
 * Renes, Schneider, Schoenauer, Standaert and van Vredendaal (CHES 2023)
 * and Migliore, Gerard, Tibouchi and Fouque (ACNS 2019): s1, s2, t0, y, w,
 * c*s1, c*s2 and c*t0 are sensitive; A, mu, the challenge c and an accepted
 * signature are not. w1 = HighBits(w) stays on Boolean shares. w1Encode(w1)
 * is absorbed into a masked SHAKE-256 with mu, and c~ is opened only after
 * the squeeze. c~ is in the signature when the iteration is accepted. A
 * rejected iteration reveals c~ too: it is a hash, and the encoding of w1
 * is not opened. MakeHint compares the two HighBits on Boolean shares and
 * does not open the bit. The hint weight is summed on shares and compared
 * with omega by a masked subtraction; that bit is OR'd with the ||c t0||
 * decision, and only the combined bit is opened. Hint bits are opened only
 * when the iteration is accepted: they are in the signature. A rejected
 * iteration does not reveal them.
 * LowBits of w - c*s2 stays shared: the r0 bound opens only its decision
 * bit. z is opened only after the iteration is accepted, because the
 * signature carries it. K is a masked input of the SHAKE that derives
 * rho''; the per-signature rnd and mu are not long-term secrets.
 * The stored key already holds those shares. Key generation builds them
 * without opening s1, s2, t0 or K. rho and t1 are opened: they are the
 * public key. The eta sampler opens only its accept bit. */

/* Masked secret key. See MP_CRYPTO_MLDSA_PRIV. */
#define _SK_RHO  0u
#define _SK_K0   32u
#define _SK_K1   64u
#define _SK_TR   96u
#define _SK_POLY 160u
#define _SK_S1_0 _SK_POLY
#define _SK_S1_1 (_SK_S1_0 + MP_CRYPTO_MLDSA_SHARE24 * MP_CRYPTO_MLDSA_S1_N)
#define _SK_S2_0 (_SK_S1_1 + MP_CRYPTO_MLDSA_SHARE24 * MP_CRYPTO_MLDSA_S1_N)
#define _SK_S2_1 (_SK_S2_0 + MP_CRYPTO_MLDSA_SHARE24 * MP_CRYPTO_MLDSA_S2_N)
#define _SK_T0_0 (_SK_S2_1 + MP_CRYPTO_MLDSA_SHARE24 * MP_CRYPTO_MLDSA_S2_N)
#define _SK_T0_1 (_SK_T0_0 + MP_CRYPTO_MLDSA_SHARE24 * MP_CRYPTO_MLDSA_T0_N)

static uint32_t _sca_uniform_q(mp_crypto_mask_rng_t *rng) {
	uint32_t m = (uint32_t)_Q - 1u;
	uint32_t w;

	m |= m >> 1;
	m |= m >> 2;
	m |= m >> 4;
	m |= m >> 8;
	m |= m >> 16;
	do
		w = mp_crypto_mask_word(rng) & m;
	while(w >= (uint32_t)_Q);
	return(w);
}

static void _sca_bpub(mp_crypto_mask_rng_t *rng, uint32_t x[2], uint32_t v) {
	uint32_t r = mp_crypto_mask_word(rng);

	x[0] = mp_ct_barrier(v ^ r);
	x[1] = mp_ct_barrier(r);
}

/* Boolean value times a public constant. The constant's bits are public. */
static void _sca_bmulc(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], uint32_t c) {
	uint32_t acc[2], s[2];

	acc[0] = 0;
	acc[1] = 0;
	s[0] = x[0];
	s[1] = x[1];
	while(c) {
		if(c & 1u)
			mp_crypto_mask_add(rng, acc, acc, s);
		s[0] <<= 1;
		s[1] <<= 1;
		c >>= 1;
	}
	z[0] = acc[0];
	z[1] = acc[1];
	mp_crypto_wipe(acc, sizeof(acc));
	mp_crypto_wipe(s, sizeof(s));
}

/* Boolean shares of (x >= bound). x is a 32-bit Boolean value below 2^30. */
static void _sca_ge_bit(mp_crypto_mask_rng_t *rng, uint32_t bit[2], const uint32_t x[2], uint32_t bound) {
	uint32_t b[2], d[2];

	_sca_bpub(rng, b, bound);
	mp_crypto_mask_sub(rng, d, x, b);
	bit[0] = ((d[0] >> 31) ^ 1u) & 1u;
	bit[1] = (d[1] >> 31) & 1u;
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(d, sizeof(d));
}

static uint32_t _sca_open_bit(uint32_t bit[2]) {
	uint32_t v = (bit[0] ^ bit[1]) & 1u;

	mp_crypto_wipe(bit, sizeof(uint32_t) * 2);
	return(mp_ct_public(v));
}

/* HighBits, Boolean shares of r already in hand. Matches _decompose's r1. */
static void _sca_high_bool(mp_crypto_mask_rng_t *rng, uint32_t a1[2], const uint32_t a[2]) {
	uint32_t c[2];

	_sca_bpub(rng, c, 127u);
	mp_crypto_mask_add(rng, a1, a, c);
	a1[0] >>= 7;
	a1[1] >>= 7;
#if MP_CRYPTO_MLDSA_GAMMA2 == (MP_CRYPTO_MLDSA_Q - 1) / 88
	_sca_bmulc(rng, a1, a1, 11275u);
	_sca_bpub(rng, c, 1u << 23);
	mp_crypto_mask_add(rng, a1, a1, c);
	a1[0] >>= 24;
	a1[1] >>= 24;
	{
		uint32_t ge[2], m[2];

		_sca_ge_bit(rng, ge, a1, 44u);
		m[0] = 0u - (ge[0] ^ 1u);
		m[1] = 0u - ge[1];
		mp_crypto_mask_and(rng, a1, a1, m);
		mp_crypto_wipe(ge, sizeof(ge));
		mp_crypto_wipe(m, sizeof(m));
	}
#elif MP_CRYPTO_MLDSA_GAMMA2 == (MP_CRYPTO_MLDSA_Q - 1) / 32
	_sca_bmulc(rng, a1, a1, 1025u);
	_sca_bpub(rng, c, 1u << 21);
	mp_crypto_mask_add(rng, a1, a1, c);
	a1[0] >>= 22;
	a1[1] >>= 22;
	a1[0] &= 15u;
	a1[1] &= 15u;
#else
#error "gamma2"
#endif
	mp_crypto_wipe(c, sizeof(c));
	MP_CRYPTO_MASK_PROBE(a1[0]);
}

static void _sca_high(mp_crypto_mask_rng_t *rng, uint32_t r1[2], uint32_t a0, uint32_t a1) {
	uint32_t a[2];

	a[0] = a0;
	a[1] = a1;
	MP_CRYPTO_MASK_PROBE(a[0]);
	mp_crypto_mask_a2b_q(rng, a, (uint32_t)_Q);
	_sca_high_bool(rng, r1, a);
	mp_crypto_wipe(a, sizeof(a));
}

/* LowBits as a two's-complement bit pattern, Boolean shares. Matches _lowbits. */
static void _sca_low(mp_crypto_mask_rng_t *rng, uint32_t out[2], uint32_t a0, uint32_t a1) {
	uint32_t a[2], h[2], prod[2], half[2], over[2], subq[2];
	uint32_t neg0, neg1;

	a[0] = a0;
	a[1] = a1;
	MP_CRYPTO_MASK_PROBE(a[0]);
	mp_crypto_mask_a2b_q(rng, a, (uint32_t)_Q);
	_sca_high_bool(rng, h, a);
	_sca_bmulc(rng, prod, h, (uint32_t)_G2);
	mp_crypto_mask_sub(rng, out, a, prod);
	_sca_bpub(rng, half, (uint32_t)((_Q - 1) / 2));
	mp_crypto_mask_sub(rng, over, half, out);
	neg0 = (over[0] >> 31) & 1u;
	neg1 = (over[1] >> 31) & 1u;
	subq[0] = (0u - neg0) & (uint32_t)_Q;
	subq[1] = (0u - neg1) & (uint32_t)_Q;
	mp_crypto_mask_refresh(rng, subq);
	mp_crypto_mask_sub(rng, out, out, subq);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(prod, sizeof(prod));
	mp_crypto_wipe(half, sizeof(half));
	mp_crypto_wipe(over, sizeof(over));
	mp_crypto_wipe(subq, sizeof(subq));
}

/* |centered residue| >= bound. The residue is an arithmetic share mod q.
 * bound is below q/2, so the centered absolute value crosses the bound
 * exactly on [bound, q - bound]. Only the running decision bit is kept. */
static void _sca_mod_exceed(mp_crypto_mask_rng_t *rng, uint32_t bad[2], uint32_t a0, uint32_t a1, uint32_t bound) {
	uint32_t x[2], ge[2], gt[2], le[2], both[2];

	x[0] = a0;
	x[1] = a1;
	MP_CRYPTO_MASK_PROBE(x[0]);
	mp_crypto_mask_a2b_q(rng, x, (uint32_t)_Q);
	_sca_ge_bit(rng, ge, x, bound);
	_sca_ge_bit(rng, gt, x, (uint32_t)_Q - bound + 1u);
	le[0] = gt[0] ^ 1u;
	le[1] = gt[1];
	mp_crypto_mask_and(rng, both, ge, le);
	mp_crypto_mask_or(rng, bad, bad, both);
	mp_crypto_wipe(x, sizeof(x));
	mp_crypto_wipe(ge, sizeof(ge));
	mp_crypto_wipe(gt, sizeof(gt));
	mp_crypto_wipe(le, sizeof(le));
	mp_crypto_wipe(both, sizeof(both));
}

/* |signed Boolean value| >= bound, OR'd into bad. v is not INT_MIN. */
static void _sca_abs_exceed(mp_crypto_mask_rng_t *rng, uint32_t bad[2], const uint32_t v[2], uint32_t bound) {
	uint32_t sign[2], mag[2], ge[2];

	sign[0] = (v[0] >> 31) & 1u;
	sign[1] = (v[1] >> 31) & 1u;
	mag[0] = v[0] ^ (0u - sign[0]);
	mag[1] = v[1] ^ (0u - sign[1]);
	mp_crypto_mask_add(rng, mag, mag, sign);
	_sca_ge_bit(rng, ge, mag, bound);
	mp_crypto_mask_or(rng, bad, bad, ge);
	mp_crypto_wipe(sign, sizeof(sign));
	mp_crypto_wipe(mag, sizeof(mag));
	mp_crypto_wipe(ge, sizeof(ge));
}

/* Boolean shares of (x != y) over the HighBits width. XOR, then OR-reduction
 * through mp_crypto_mask_and. The bit stays shared. */
static void _sca_neq_bit(mp_crypto_mask_rng_t *rng, uint32_t bit[2], const uint32_t x[2], const uint32_t y[2]) {
	uint32_t d[2], t[2], both[2];
	unsigned int bits = _bitlen(_HM - 1);
	unsigned int sh;
	uint32_t m = (1u << bits) - 1u;

	d[0] = (x[0] ^ y[0]) & m;
	d[1] = (x[1] ^ y[1]) & m;
	for(sh = 1; sh < bits; sh <<= 1) {
		t[0] = d[0] >> sh;
		t[1] = d[1] >> sh;
		mp_crypto_mask_and(rng, both, d, t);
		d[0] ^= t[0] ^ both[0];
		d[1] ^= t[1] ^ both[1];
	}
	bit[0] = d[0] & 1u;
	bit[1] = d[1] & 1u;
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(both, sizeof(both));
}

/* Add a Boolean 0/1 into an arithmetic counter. b2a keeps the input mask, so
 * the bit is refreshed onto a full-word mask first: a 1-bit mask is not
 * uniform mod 2^32, and the arithmetic share would then leak the bit. */
static void _sca_count_bit(mp_crypto_mask_rng_t *rng, uint32_t sum[2], uint32_t bit[2]) {
	bit[0] &= 1u;
	bit[1] &= 1u;
	mp_crypto_mask_refresh(rng, bit);
	mp_crypto_mask_b2a(rng, bit, 32);
	sum[0] = mp_ct_barrier(sum[0] + bit[0]);
	sum[1] = mp_ct_barrier(sum[1] + bit[1]);
}

/* Centered coefficients in s0 become fresh arithmetic shares in (s0, s1).
 * The host leakage test uses it on a coefficient it chose. Signing loads
 * shares that are already stored. */
__attribute__((unused))
static void _sca_arith_from_centered(mp_crypto_mask_rng_t *rng, uint32_t *s0, uint32_t *s1, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint32_t v = _modq_i((int32_t)s0[i]);
		uint32_t r = _sca_uniform_q(rng);

		s0[i] = mp_ct_barrier(r);
		s1[i] = mp_ct_barrier(_submod(v, r));
		MP_CRYPTO_MASK_PROBE(s1[i]);
	}
}

static void _sca_ntt_shares(uint32_t *a0, uint32_t *a1, unsigned int polys) {
	unsigned int i;

	for(i = 0; i < polys; i++) {
		_ntt(a0 + i * MP_CRYPTO_MLDSA_N);
		_ntt(a1 + i * MP_CRYPTO_MLDSA_N);
	}
}

/* out = INTT(chat o in), each share. chat is the public NTT of c. */
static void _sca_mul_intt(uint32_t *out0, uint32_t *out1, const uint32_t *chat, const uint32_t *in0, const uint32_t *in1) {
	unsigned int n;

	for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
		out0[n] = _mulmod(chat[n], in0[n]);
	_intt(out0);
	for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
		out1[n] = _mulmod(chat[n], in1[n]);
	_intt(out1);
}

/* w = A * y, share by share. A is public, already in the NTT domain.
 * y is left in the coefficient domain. */
static void _sca_matvec(struct _mldsa_ws *ws, uint32_t w[2][MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N], const uint32_t *A, const uint32_t y[2][MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N]) {
#define tmp (ws->matvec.tmp)
#define prod (ws->matvec.prod)
	unsigned int s, i, j, n;

	for(s = 0; s < 2; s++) {
		for(i = 0; i < MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N; i++)
			w[s][i] = 0;
		for(j = 0; j < MP_CRYPTO_MLDSA_L; j++) {
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
				tmp[n] = y[s][j * MP_CRYPTO_MLDSA_N + n];
			_ntt(tmp);
			for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
				const uint32_t *row = A + (i * MP_CRYPTO_MLDSA_L + j) * MP_CRYPTO_MLDSA_N;

				for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
					prod[n] = _mulmod(row[n], tmp[n]);
				for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
					w[s][i * MP_CRYPTO_MLDSA_N + n] = _addmod(w[s][i * MP_CRYPTO_MLDSA_N + n], prod[n]);
			}
		}
		for(i = 0; i < MP_CRYPTO_MLDSA_K; i++)
			_intt(w[s] + i * MP_CRYPTO_MLDSA_N);
	}
	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(prod, sizeof(prod));
#undef tmp
#undef prod
}

static void _sca_perm(struct _mldsa_ws *ws, mp_crypto_mask_rng_t *rng, unsigned int n) {
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, ws->ord, n);
#else
	unsigned int i;

	(void)rng;
	for(i = 0; i < n; i++)
		ws->ord[i] = (uint16_t)i;
#endif
}

static void _sca_put24(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
}

static uint32_t _sca_get24(const uint8_t *p) {
	return((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16));
}

/* Boolean two's complement, already in (-q, q), to arithmetic shares mod q. */
static void _sca_signed_to_arith(mp_crypto_mask_rng_t *rng, uint32_t out[2], const uint32_t z[2]) {
	uint32_t sign[2], mask[2], qv[2], add[2], mod[2];

	sign[0] = (z[0] >> 31) & 1u;
	sign[1] = (z[1] >> 31) & 1u;
	mask[0] = 0u - sign[0];
	mask[1] = 0u - sign[1];
	_sca_bpub(rng, qv, (uint32_t)_Q);
	mp_crypto_mask_and(rng, add, qv, mask);
	mp_crypto_mask_add(rng, mod, z, add);
	mp_crypto_mask_b2a_q(rng, mod, (uint32_t)_Q);
	out[0] = mp_ct_barrier(mod[0]);
	out[1] = mp_ct_barrier(mod[1]);
	MP_CRYPTO_MASK_PROBE(out[0]);
	mp_crypto_wipe(sign, sizeof(sign));
	mp_crypto_wipe(mask, sizeof(mask));
	mp_crypto_wipe(qv, sizeof(qv));
	mp_crypto_wipe(add, sizeof(add));
	mp_crypto_wipe(mod, sizeof(mod));
}

/* CoeffFromHalfByte on a Boolean nibble. The coefficient stays shared.
 * Only the accept bit is opened: the sampler has to know whether to keep
 * the sample. For eta 2 a reject means the nibble was 15. For eta 4 it
 * means the nibble was in 9..15. The nibble itself is not opened. */
static uint32_t _sca_eta(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t nib[2]) {
	uint32_t ge[2];
	uint32_t limit = (MP_CRYPTO_MLDSA_ETA == 2) ? 15u : 9u;

	_sca_ge_bit(rng, ge, nib, limit);
	ge[0] ^= 1u;
	if(MP_CRYPTO_MLDSA_ETA == 2) {
		uint32_t t[2], t5[2], mod[2], two[2];

		_sca_bmulc(rng, t, nib, 13u);
		t[0] >>= 6;
		t[1] >>= 6;
		_sca_bmulc(rng, t5, t, 5u);
		mp_crypto_mask_sub(rng, mod, nib, t5);
		_sca_bpub(rng, two, 2u);
		mp_crypto_mask_sub(rng, z, two, mod);
		mp_crypto_wipe(t, sizeof(t));
		mp_crypto_wipe(t5, sizeof(t5));
		mp_crypto_wipe(mod, sizeof(mod));
		mp_crypto_wipe(two, sizeof(two));
	}
	else {
		uint32_t four[2];

		_sca_bpub(rng, four, 4u);
		mp_crypto_mask_sub(rng, z, four, nib);
		mp_crypto_wipe(four, sizeof(four));
	}
	return(_sca_open_bit(ge));
}

/* Power2Round on arithmetic shares. t1 is opened: it is a public-key coefficient. t0 stays shared. */
static void _sca_power2round(mp_crypto_mask_rng_t *rng, uint32_t *t1, uint32_t t0[2], uint32_t a0, uint32_t a1) {
	uint32_t a[2], sum[2], r1[2], shifted[2], r0[2], c[2];

	a[0] = a0;
	a[1] = a1;
	MP_CRYPTO_MASK_PROBE(a[0]);
	mp_crypto_mask_a2b_q(rng, a, (uint32_t)_Q);
	_sca_bpub(rng, c, (1u << (MP_CRYPTO_MLDSA_D - 1)) - 1u);
	mp_crypto_mask_add(rng, sum, a, c);
	r1[0] = sum[0] >> MP_CRYPTO_MLDSA_D;
	r1[1] = sum[1] >> MP_CRYPTO_MLDSA_D;
	*t1 = mp_ct_public(r1[0] ^ r1[1]);
	shifted[0] = r1[0] << MP_CRYPTO_MLDSA_D;
	shifted[1] = r1[1] << MP_CRYPTO_MLDSA_D;
	mp_crypto_mask_sub(rng, r0, a, shifted);
	_sca_signed_to_arith(rng, t0, r0);
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(sum, sizeof(sum));
	mp_crypto_wipe(r1, sizeof(r1));
	mp_crypto_wipe(shifted, sizeof(shifted));
	mp_crypto_wipe(r0, sizeof(r0));
	mp_crypto_wipe(c, sizeof(c));
}

/* rho'' = SHAKE-256(K || rnd || mu). K is already two Boolean shares.
 * rnd is the hedge (fresh, or zeros) and mu depends only on the public key
 * and the message, so both are absorbed as public. rho'' stays shared. */
static void _sca_rhopp(struct _mldsa_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t rho0[64], uint8_t rho1[64], const uint8_t k0[32], const uint8_t k1[32], const uint8_t rnd[32], const uint8_t mu[64]) {
#define ctx (ws->rhopp.ctx)

	MP_CRYPTO_MASK_PROBE((uint32_t)k0[0] | ((uint32_t)k0[1] << 8) | ((uint32_t)k0[2] << 16) | ((uint32_t)k0[3] << 24));
	mp_crypto_mask_keccak_init(&ctx, 136, 0x1Fu);
	mp_crypto_mask_keccak_absorb(&ctx, rng, k0, k1, 32);
	mp_crypto_mask_keccak_absorb(&ctx, rng, rnd, NULL, 32);
	mp_crypto_mask_keccak_absorb(&ctx, rng, mu, NULL, 64);
	mp_crypto_mask_keccak_squeeze(&ctx, rng, rho0, rho1, 64);
	mp_crypto_mask_keccak_wipe(&ctx);
#undef ctx
}

/* ExpandMask. The squeezed bits are Boolean shares of the packed integer z;
 * y = gamma1 - z, as a pair of arithmetic shares. */
static void _sca_expand_y(struct _mldsa_ws *ws, mp_crypto_mask_rng_t *rng, uint32_t y[2][MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N], const uint8_t rho0[64], const uint8_t rho1[64], unsigned int kappa) {
#define ctx (ws->expand_y.ctx)
#define buf0 (ws->expand_y.buf0)
#define buf1 (ws->expand_y.buf1)
	unsigned int bits = _bitlen(2u * (uint32_t)MP_CRYPTO_MLDSA_GAMMA1 - 1u);
	unsigned int nbytes = 32u * bits;
	unsigned int i, n, k;

	for(i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		unsigned int index = kappa + i;
		uint8_t idx[2];

		idx[0] = (uint8_t)(index & 0xFFu);
		idx[1] = (uint8_t)(index >> 8);
		mp_crypto_mask_keccak_init(&ctx, 136, 0x1Fu);
		mp_crypto_mask_keccak_absorb(&ctx, rng, rho0, rho1, 64);
		mp_crypto_mask_keccak_absorb(&ctx, rng, idx, NULL, 2);
		mp_crypto_mask_keccak_squeeze(&ctx, rng, buf0, buf1, nbytes);
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
			uint32_t z[2];

			z[0] = 0;
			z[1] = 0;
			for(k = 0; k < bits; k++) {
				unsigned int p = n * bits + k;
				uint32_t b0 = (uint32_t)((buf0[p >> 3] >> (p & 7)) & 1);
				uint32_t b1 = (uint32_t)((buf1[p >> 3] >> (p & 7)) & 1);

				z[0] |= b0 << k;
				z[1] |= b1 << k;
			}
			mp_crypto_mask_b2a_q(rng, z, (uint32_t)_Q);
			y[0][i * MP_CRYPTO_MLDSA_N + n] = mp_ct_barrier(_submod((uint32_t)MP_CRYPTO_MLDSA_GAMMA1, z[0]));
			y[1][i * MP_CRYPTO_MLDSA_N + n] = mp_ct_barrier(_submod(0, z[1]));
			MP_CRYPTO_MASK_PROBE(y[1][i * MP_CRYPTO_MLDSA_N + n]);
			mp_crypto_wipe(z, sizeof(z));
		}
		mp_crypto_mask_keccak_wipe(&ctx);
		mp_crypto_wipe(idx, sizeof(idx));
	}
	mp_crypto_wipe(buf0, sizeof(buf0));
	mp_crypto_wipe(buf1, sizeof(buf1));
#undef ctx
#undef buf0
#undef buf1
}

/* c~ = SHAKE-256(mu || w1Encode(w1)). mu is public, so its second share is
 * absent. Each polynomial is SimpleBitPack of Boolean HighBits shares: the
 * bytes stay shared through the absorb. The squeeze shares are combined
 * here. A rejected iteration reveals c~: it is a hash, and w1Encode is not
 * opened. */
static void _sca_chat(struct _mldsa_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t chat[MP_CRYPTO_MLDSA_CHASH], const uint8_t mu[64], const uint32_t w[2][MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N]) {
#define ctx (ws->chat.ctx)
#define b0 (ws->chat.b0)
#define b1 (ws->chat.b1)
#define c0 (ws->chat.c0)
#define c1 (ws->chat.c1)
	unsigned int bits = _bitlen(_HM - 1);
	unsigned int i, n, k, t;

	mp_crypto_mask_keccak_init(&ctx, 136, 0x1Fu);
	mp_crypto_mask_keccak_absorb(&ctx, rng, mu, NULL, 64);
	for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		memset(b0, 0, sizeof(b0));
		memset(b1, 0, sizeof(b1));
		_sca_perm(ws, rng, MP_CRYPTO_MLDSA_N);
		for(t = 0; t < MP_CRYPTO_MLDSA_N; t++) {
			uint32_t h[2];

			n = ws->ord[t];
			_sca_high(rng, h, w[0][i * MP_CRYPTO_MLDSA_N + n], w[1][i * MP_CRYPTO_MLDSA_N + n]);
			h[0] = mp_ct_barrier(h[0]);
			h[1] = mp_ct_barrier(h[1]);
			for(k = 0; k < bits; k++) {
				unsigned int p = n * bits + k;
				uint32_t bit0 = (h[0] >> k) & 1u;
				uint32_t bit1 = (h[1] >> k) & 1u;

				b0[p >> 3] |= (uint8_t)(bit0 << (p & 7));
				b1[p >> 3] |= (uint8_t)(bit1 << (p & 7));
			}
			mp_crypto_wipe(h, sizeof(h));
		}
		MP_CRYPTO_MASK_PROBE((uint32_t)b0[0]);
		mp_crypto_mask_keccak_absorb(&ctx, rng, b0, b1, sizeof(b0));
	}
	mp_crypto_mask_keccak_squeeze(&ctx, rng, c0, c1, MP_CRYPTO_MLDSA_CHASH);
	mp_crypto_mask_keccak_wipe(&ctx);
	for(t = 0; t < MP_CRYPTO_MLDSA_CHASH; t++)
		chat[t] = (uint8_t)(c0[t] ^ c1[t]);
	mp_crypto_wipe(b0, sizeof(b0));
	mp_crypto_wipe(b1, sizeof(b1));
	mp_crypto_wipe(c0, sizeof(c0));
	mp_crypto_wipe(c1, sizeof(c1));
#undef ctx
#undef b0
#undef b1
#undef c0
#undef c1
}

static void _sca_refresh_k(mp_crypto_mask_rng_t *rng, uint8_t *k0, uint8_t *k1) {
	uint8_t r[32];
	unsigned int i;

	mp_crypto_mask_fill(rng, r, sizeof(r));
	for(i = 0; i < 32; i++) {
		k0[i] = (uint8_t)mp_ct_barrier((uint32_t)k0[i] ^ r[i]);
		MP_CRYPTO_MASK_PROBE(k0[i]);
	}
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < 32; i++)
		k1[i] = (uint8_t)mp_ct_barrier((uint32_t)k1[i] ^ r[i]);
	mp_crypto_wipe(r, sizeof(r));
}

static void _sca_refresh_vec(struct _mldsa_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *p0, uint8_t *p1, unsigned int ncoeffs) {
#define a (ws->refresh.a)
#define b (ws->refresh.b)
#define r (ws->refresh.r)
	unsigned int base, i;

	for(base = 0; base < ncoeffs; base += MP_CRYPTO_MLDSA_N) {
		for(i = 0; i < MP_CRYPTO_MLDSA_N; i++)
			a[i] = _sca_get24(p0 + MP_CRYPTO_MLDSA_SHARE24 * (base + i));
		mp_crypto_mask_gap(NULL, 0);
		for(i = 0; i < MP_CRYPTO_MLDSA_N; i++)
			b[i] = _sca_get24(p1 + MP_CRYPTO_MLDSA_SHARE24 * (base + i));
		for(i = 0; i < MP_CRYPTO_MLDSA_N; i++) {
			r[i] = _sca_uniform_q(rng);
			a[i] = mp_ct_barrier(_addmod(a[i], r[i]));
			MP_CRYPTO_MASK_PROBE(a[i]);
		}
		mp_crypto_mask_gap(NULL, 0);
		for(i = 0; i < MP_CRYPTO_MLDSA_N; i++)
			b[i] = mp_ct_barrier(_submod(b[i], r[i]));
		for(i = 0; i < MP_CRYPTO_MLDSA_N; i++)
			_sca_put24(p0 + MP_CRYPTO_MLDSA_SHARE24 * (base + i), a[i]);
		mp_crypto_mask_gap(NULL, 0);
		for(i = 0; i < MP_CRYPTO_MLDSA_N; i++)
			_sca_put24(p1 + MP_CRYPTO_MLDSA_SHARE24 * (base + i), b[i]);
	}
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(r, sizeof(r));
#undef a
#undef b
#undef r
}

static void _sca_load_vec(uint32_t *a0, uint32_t *a1, const uint8_t *p0, const uint8_t *p1, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		a0[i] = _sca_get24(p0 + MP_CRYPTO_MLDSA_SHARE24 * i);
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < n; i++)
		a1[i] = _sca_get24(p1 + MP_CRYPTO_MLDSA_SHARE24 * i);
}

static void _sca_store_vec(uint8_t *p0, uint8_t *p1, const uint32_t *a0, const uint32_t *a1, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++)
		_sca_put24(p0 + MP_CRYPTO_MLDSA_SHARE24 * i, a0[i]);
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < n; i++)
		_sca_put24(p1 + MP_CRYPTO_MLDSA_SHARE24 * i, a1[i]);
}

/**
 * Masked Sign_internal.
 *
 * Same rnd, same signature as the unmasked path. Shares are refreshed in
 * the slot scratch and, when commit is set and the signature is produced, copied
 * there once. Fails, and does not write sig or commit, when entropy is missing.
 */
static unsigned int _mldsa_sign_sca(struct _mldsa_ws *ws, const void *priv, void *commit, const void *msg, unsigned int len, const uint8_t rnd[32], uint8_t *sig) {
	mp_crypto_mask_rng_t rng;
#define s1 (ws->sign_sca.s1)
#define s2 (ws->sign_sca.s2)
#define t0 (ws->sign_sca.t0)
#define A (ws->sign_sca.A)
#define y (ws->sign_sca.y)
#define w (ws->sign_sca.w)
#define p0 (ws->sign_sca.p0)
#define p1 (ws->sign_sca.p1)
#define u0 (ws->sign_sca.u0)
#define u1 (ws->sign_sca.u1)
#define chat_hat (ws->sign_sca.chat_hat)
#define cpoly (ws->sign_sca.cpoly)
#define hint (ws->sign_sca.hint)
#define hb0 (ws->sign_sca.hb0)
#define hb1 (ws->sign_sca.hb1)
#define zopen (ws->sign_sca.zopen)
#define chat (ws->sign_sca.chat)
#define rho0 (ws->sign_sca.rho0)
#define rho1 (ws->sign_sca.rho1)
	uint8_t rho[32], tr[64], mu[64];
	unsigned int ret = 0;
	unsigned int k, i, n;

	if(!priv || !sig || !rnd || (len && !msg))
		return(0);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(0);
	memcpy(ws->scratch, priv, MP_CRYPTO_MLDSA_PRIV);
	_sca_refresh_k(&rng, ws->scratch + _SK_K0, ws->scratch + _SK_K1);
	_sca_refresh_vec(ws, &rng, ws->scratch + _SK_S1_0, ws->scratch + _SK_S1_1, MP_CRYPTO_MLDSA_S1_N);
	_sca_refresh_vec(ws, &rng, ws->scratch + _SK_S2_0, ws->scratch + _SK_S2_1, MP_CRYPTO_MLDSA_S2_N);
	_sca_refresh_vec(ws, &rng, ws->scratch + _SK_T0_0, ws->scratch + _SK_T0_1, MP_CRYPTO_MLDSA_T0_N);
	_sca_load_vec(s1[0], s1[1], ws->scratch + _SK_S1_0, ws->scratch + _SK_S1_1, MP_CRYPTO_MLDSA_S1_N);
	_sca_load_vec(s2[0], s2[1], ws->scratch + _SK_S2_0, ws->scratch + _SK_S2_1, MP_CRYPTO_MLDSA_S2_N);
	_sca_load_vec(t0[0], t0[1], ws->scratch + _SK_T0_0, ws->scratch + _SK_T0_1, MP_CRYPTO_MLDSA_T0_N);
	memcpy(rho, ws->scratch + _SK_RHO, 32);
	memcpy(tr, ws->scratch + _SK_TR, 64);
	mp_ct_public_mem(rho, sizeof(rho));
	mp_ct_public_mem(tr, sizeof(tr));
	_sca_ntt_shares(s1[0], s1[1], MP_CRYPTO_MLDSA_L);
	_sca_ntt_shares(s2[0], s2[1], MP_CRYPTO_MLDSA_K);
	_sca_ntt_shares(t0[0], t0[1], MP_CRYPTO_MLDSA_K);
	_expandA(A, rho);
	_h_mu(mu, tr, msg, len);
	_sca_rhopp(ws, &rng, rho0, rho1, ws->scratch + _SK_K0, ws->scratch + _SK_K1, rnd, mu);

	for(k = 0; ; k += MP_CRYPTO_MLDSA_L) {
		uint32_t zbadb[2], r0badb[2];
		uint32_t zbad, r0bad;

		if(k > 2000)
			goto out;
		_sca_expand_y(ws, &rng, y, rho0, rho1, k);
		_sca_matvec(ws, w, A, y);
		_sca_chat(ws, &rng, chat, mu, w);
		_sampleinball(cpoly, chat, MP_CRYPTO_MLDSA_CHASH);
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			chat_hat[n] = _modq_i(cpoly[n]);
		_ntt(chat_hat);

		zbadb[0] = 0;
		zbadb[1] = 0;
		for(i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
			_sca_mul_intt(p0, p1, chat_hat, s1[0] + i * MP_CRYPTO_MLDSA_N, s1[1] + i * MP_CRYPTO_MLDSA_N);
			_sca_perm(ws, &rng, MP_CRYPTO_MLDSA_N);
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
				unsigned int c = ws->ord[n];
				unsigned int o = i * MP_CRYPTO_MLDSA_N + c;

				y[0][o] = mp_ct_barrier(_addmod(y[0][o], p0[c]));
				y[1][o] = mp_ct_barrier(_addmod(y[1][o], p1[c]));
				MP_CRYPTO_MASK_PROBE(y[0][o]);
				_sca_mod_exceed(&rng, zbadb, y[0][o], y[1][o], (uint32_t)(MP_CRYPTO_MLDSA_GAMMA1 - MP_CRYPTO_MLDSA_BETA));
			}
		}
		zbad = _sca_open_bit(zbadb);

		r0badb[0] = 0;
		r0badb[1] = 0;
		for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
			_sca_mul_intt(p0, p1, chat_hat, s2[0] + i * MP_CRYPTO_MLDSA_N, s2[1] + i * MP_CRYPTO_MLDSA_N);
			_sca_perm(ws, &rng, MP_CRYPTO_MLDSA_N);
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
				uint32_t r0s[2];
				unsigned int c = ws->ord[n];
				uint32_t rw0 = _submod(w[0][i * MP_CRYPTO_MLDSA_N + c], p0[c]);
				uint32_t rw1 = _submod(w[1][i * MP_CRYPTO_MLDSA_N + c], p1[c]);

				_sca_low(&rng, r0s, rw0, rw1);
				_sca_abs_exceed(&rng, r0badb, r0s, (uint32_t)(MP_CRYPTO_MLDSA_GAMMA2 - MP_CRYPTO_MLDSA_BETA));
				mp_crypto_wipe(r0s, sizeof(r0s));
			}
		}
		r0bad = _sca_open_bit(r0badb);
		if((zbad | r0bad) != 0)
			continue;

		{
			uint32_t t0badb[2], sum[2], wbad[2];
			uint32_t reject;

			t0badb[0] = 0;
			t0badb[1] = 0;
			sum[0] = 0;
			sum[1] = 0;
			memset(hb0, 0, sizeof(hb0));
			memset(hb1, 0, sizeof(hb1));
			for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
				_sca_mul_intt(u0, u1, chat_hat, t0[0] + i * MP_CRYPTO_MLDSA_N, t0[1] + i * MP_CRYPTO_MLDSA_N);
				_sca_mul_intt(p0, p1, chat_hat, s2[0] + i * MP_CRYPTO_MLDSA_N, s2[1] + i * MP_CRYPTO_MLDSA_N);
				_sca_perm(ws, &rng, MP_CRYPTO_MLDSA_N);
				for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
					uint32_t full[2], base[2], hfull[2], hbase[2], bit[2];
					unsigned int c = ws->ord[n];
					unsigned int o = i * MP_CRYPTO_MLDSA_N + c;
					unsigned int p = o >> 3;
					unsigned int s = o & 7u;

					_sca_mod_exceed(&rng, t0badb, u0[c], u1[c], (uint32_t)MP_CRYPTO_MLDSA_GAMMA2);
					base[0] = _submod(w[0][o], p0[c]);
					base[1] = _submod(w[1][o], p1[c]);
					full[0] = _addmod(base[0], u0[c]);
					full[1] = _addmod(base[1], u1[c]);
					_sca_high(&rng, hfull, full[0], full[1]);
					_sca_high(&rng, hbase, base[0], base[1]);
					_sca_neq_bit(&rng, bit, hfull, hbase);
					bit[0] = mp_ct_barrier(bit[0]);
					bit[1] = mp_ct_barrier(bit[1]);
					MP_CRYPTO_MASK_PROBE(bit[0]);
					hb0[p] = (uint8_t)(hb0[p] | (uint8_t)((bit[0] & 1u) << s));
					hb1[p] = (uint8_t)(hb1[p] | (uint8_t)((bit[1] & 1u) << s));
					_sca_count_bit(&rng, sum, bit);
					mp_crypto_wipe(full, sizeof(full));
					mp_crypto_wipe(base, sizeof(base));
					mp_crypto_wipe(hfull, sizeof(hfull));
					mp_crypto_wipe(hbase, sizeof(hbase));
					mp_crypto_wipe(bit, sizeof(bit));
				}
			}
			mp_crypto_mask_a2b(&rng, sum, 32);
			_sca_ge_bit(&rng, wbad, sum, (uint32_t)MP_CRYPTO_MLDSA_OMEGA + 1u);
			mp_crypto_mask_or(&rng, t0badb, t0badb, wbad);
			reject = _sca_open_bit(t0badb);
			mp_crypto_wipe(sum, sizeof(sum));
			mp_crypto_wipe(wbad, sizeof(wbad));
			if(reject != 0) {
				mp_crypto_wipe(hb0, sizeof(hb0));
				mp_crypto_wipe(hb1, sizeof(hb1));
				continue;
			}
			for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
				for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
					unsigned int o = i * MP_CRYPTO_MLDSA_N + n;
					uint32_t b[2];

					b[0] = (uint32_t)((hb0[o >> 3] >> (o & 7)) & 1u);
					b[1] = (uint32_t)((hb1[o >> 3] >> (o & 7)) & 1u);
					hint[i][n] = (int32_t)_sca_open_bit(b);
				}
			}
			mp_crypto_wipe(hb0, sizeof(hb0));
			mp_crypto_wipe(hb1, sizeof(hb1));
		}

		for(i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
				unsigned int o = i * MP_CRYPTO_MLDSA_N + n;
				uint32_t zm = _addmod(mp_ct_barrier(y[0][o]), mp_ct_barrier(y[1][o]));

				zopen[o] = _cmod((int32_t)zm);
			}
		}
		_sigencode(sig, chat, zopen, (const int32_t (*)[MP_CRYPTO_MLDSA_N])hint);
		ret = MP_CRYPTO_MLDSA_SIG_SIZE;
		goto out;
	}
out:
	if(ret && commit)
		memcpy(commit, ws->scratch, MP_CRYPTO_MLDSA_PRIV);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(ws->scratch, sizeof(ws->scratch));
	mp_crypto_wipe(rho, sizeof(rho));
	mp_crypto_wipe(tr, sizeof(tr));
	mp_crypto_wipe(mu, sizeof(mu));
	mp_crypto_wipe(rho0, sizeof(rho0));
	mp_crypto_wipe(rho1, sizeof(rho1));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(s2, sizeof(s2));
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(p0, sizeof(p0));
	mp_crypto_wipe(p1, sizeof(p1));
	mp_crypto_wipe(u0, sizeof(u0));
	mp_crypto_wipe(u1, sizeof(u1));
	mp_crypto_wipe(chat_hat, sizeof(chat_hat));
	mp_crypto_wipe(cpoly, sizeof(cpoly));
	mp_crypto_wipe(hint, sizeof(hint));
	mp_crypto_wipe(hb0, sizeof(hb0));
	mp_crypto_wipe(hb1, sizeof(hb1));
	mp_crypto_wipe(zopen, sizeof(zopen));
	mp_crypto_wipe(chat, sizeof(chat));
	return(ret);
#undef s1
#undef s2
#undef t0
#undef A
#undef y
#undef w
#undef p0
#undef p1
#undef u0
#undef u1
#undef chat_hat
#undef cpoly
#undef hint
#undef hb0
#undef hb1
#undef zopen
#undef chat
#undef rho0
#undef rho1
}

/* One polynomial of ExpandS. The accept bit is the only opened value. */
static void _sca_expand_one(struct _mldsa_ws *ws, mp_crypto_mask_rng_t *rng, uint32_t *c0, uint32_t *c1, const uint8_t r0[64], const uint8_t r1[64], unsigned int nonce) {
#define ctx (ws->expand_one.ctx)
	uint8_t idx[2];
	unsigned int i = 0;

	idx[0] = (uint8_t)(nonce & 0xFFu);
	idx[1] = (uint8_t)(nonce >> 8);
	mp_crypto_mask_keccak_init(&ctx, 136, 0x1Fu);
	mp_crypto_mask_keccak_absorb(&ctx, rng, r0, r1, 64);
	mp_crypto_mask_keccak_absorb(&ctx, rng, idx, NULL, 2);
	while(i < MP_CRYPTO_MLDSA_N) {
		uint8_t b0, b1;
		unsigned int half;

		mp_crypto_mask_keccak_squeeze(&ctx, rng, &b0, &b1, 1);
		for(half = 0; half < 2; half++) {
			uint32_t nib[2], z[2], ar[2];
			uint32_t accept;

			nib[0] = half ? ((uint32_t)b0 >> 4) : ((uint32_t)b0 & 15u);
			mp_crypto_mask_gap(NULL, 0);
			nib[1] = half ? ((uint32_t)b1 >> 4) : ((uint32_t)b1 & 15u);
			accept = _sca_eta(rng, z, nib);
			_sca_signed_to_arith(rng, ar, z);
			if(accept && i < MP_CRYPTO_MLDSA_N) {
				c0[i] = ar[0];
				c1[i] = ar[1];
				MP_CRYPTO_MASK_PROBE(c1[i]);
				i++;
			}
			mp_crypto_wipe(nib, sizeof(nib));
			mp_crypto_wipe(z, sizeof(z));
			mp_crypto_wipe(ar, sizeof(ar));
		}
	}
	mp_crypto_mask_keccak_wipe(&ctx);
	mp_crypto_wipe(idx, sizeof(idx));
#undef ctx
}

/* (rho, rho', K) = H(xi || k || l). rho is opened. rho' and K stay shares. */
static void _sca_h_seed(struct _mldsa_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t rho[32], uint8_t rhop0[64], uint8_t rhop1[64], uint8_t k0[32], uint8_t k1[32], const uint8_t *xi) {
#define ctx (ws->h_seed.ctx)
	uint8_t x0[32], x1[32], o0[128], o1[128], kl[2];
	unsigned int i;

	mp_crypto_mask_fill(rng, x1, sizeof(x1));
	for(i = 0; i < 32; i++)
		x0[i] = (uint8_t)(xi[i] ^ x1[i]);
	kl[0] = (uint8_t)MP_CRYPTO_MLDSA_K;
	kl[1] = (uint8_t)MP_CRYPTO_MLDSA_L;
	mp_crypto_mask_keccak_init(&ctx, 136, 0x1Fu);
	mp_crypto_mask_keccak_absorb(&ctx, rng, x0, x1, 32);
	mp_crypto_mask_keccak_absorb(&ctx, rng, kl, NULL, 2);
	mp_crypto_mask_keccak_squeeze(&ctx, rng, o0, o1, 128);
	mp_crypto_mask_keccak_wipe(&ctx);
	for(i = 0; i < 32; i++)
		rho[i] = (uint8_t)(o0[i] ^ o1[i]);
	mp_ct_public_mem(rho, 32);
	memcpy(rhop0, o0 + 32, 64);
	memcpy(rhop1, o1 + 32, 64);
	memcpy(k0, o0 + 96, 32);
	memcpy(k1, o1 + 96, 32);
	mp_crypto_wipe(x0, sizeof(x0));
	mp_crypto_wipe(x1, sizeof(x1));
	mp_crypto_wipe(o0, sizeof(o0));
	mp_crypto_wipe(o1, sizeof(o1));
	mp_crypto_wipe(kl, sizeof(kl));
#undef ctx
}

/* t = A*s1 + s2, one share then the other. s1 is NTT'd in place. */
static void _sca_t_from_s(struct _mldsa_ws *ws, uint32_t t[2][MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N], const uint32_t *A, uint32_t s1[2][MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N], const uint32_t s2[2][MP_CRYPTO_MLDSA_K * MP_CRYPTO_MLDSA_N]) {
#define acc (ws->t_from_s.acc)
#define prod (ws->t_from_s.prod)
	unsigned int s, i, j, n;

	for(s = 0; s < 2; s++) {
		for(i = 0; i < MP_CRYPTO_MLDSA_L; i++)
			_ntt(s1[s] + i * MP_CRYPTO_MLDSA_N);
		for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
				acc[n] = 0;
			for(j = 0; j < MP_CRYPTO_MLDSA_L; j++) {
				const uint32_t *row = A + (i * MP_CRYPTO_MLDSA_L + j) * MP_CRYPTO_MLDSA_N;
				const uint32_t *col = s1[s] + j * MP_CRYPTO_MLDSA_N;

				for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
					prod[n] = _mulmod(row[n], col[n]);
				for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
					acc[n] = _addmod(acc[n], prod[n]);
			}
			_intt(acc);
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
				t[s][i * MP_CRYPTO_MLDSA_N + n] = mp_ct_barrier(_addmod(acc[n], s2[s][i * MP_CRYPTO_MLDSA_N + n]));
		}
		mp_crypto_mask_gap(acc, sizeof(acc));
	}
	mp_crypto_wipe(prod, sizeof(prod));
#undef acc
#undef prod
}

static mp_ret_t _mldsa_keypair_sca(struct _mldsa_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
#define A (ws->kp_sca.A)
#define s1 (ws->kp_sca.s1)
#define s2 (ws->kp_sca.s2)
#define tcol (ws->kp_sca.tcol)
#define t1 (ws->kp_sca.t1)
#define pk (ws->kp_sca.pk)
	uint8_t rho[32], rhop0[64], rhop1[64], k0[32], k1[32], tr[64];
	mp_crypto_mask_rng_t rng;
	mp_ret_t ret = FALSE;
	unsigned int i, n;

	if(!seed || !priv || !pub || seedlen < 32)
		return(FALSE);
	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	_sca_h_seed(ws, &rng, rho, rhop0, rhop1, k0, k1, seed);
	_expandA(A, rho);
	for(i = 0; i < MP_CRYPTO_MLDSA_L; i++)
		_sca_expand_one(ws, &rng, s1[0] + i * MP_CRYPTO_MLDSA_N, s1[1] + i * MP_CRYPTO_MLDSA_N, rhop0, rhop1, i);
	for(i = 0; i < MP_CRYPTO_MLDSA_K; i++)
		_sca_expand_one(ws, &rng, s2[0] + i * MP_CRYPTO_MLDSA_N, s2[1] + i * MP_CRYPTO_MLDSA_N, rhop0, rhop1, MP_CRYPTO_MLDSA_L + i);
	memcpy(ws->scratch + _SK_RHO, rho, 32);
	memcpy(ws->scratch + _SK_K0, k0, 32);
	memcpy(ws->scratch + _SK_K1, k1, 32);
	_sca_store_vec(ws->scratch + _SK_S1_0, ws->scratch + _SK_S1_1, s1[0], s1[1], MP_CRYPTO_MLDSA_S1_N);
	_sca_store_vec(ws->scratch + _SK_S2_0, ws->scratch + _SK_S2_1, s2[0], s2[1], MP_CRYPTO_MLDSA_S2_N);
	_sca_t_from_s(ws, tcol, A, s1, s2);
	for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		_sca_perm(ws, &rng, MP_CRYPTO_MLDSA_N);
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
			unsigned int c = ws->ord[n];
			uint32_t hi, lo[2];

			_sca_power2round(&rng, &hi, lo, tcol[0][i * MP_CRYPTO_MLDSA_N + c], tcol[1][i * MP_CRYPTO_MLDSA_N + c]);
			t1[i][c] = (int32_t)hi;
			s2[0][i * MP_CRYPTO_MLDSA_N + c] = lo[0];
			s2[1][i * MP_CRYPTO_MLDSA_N + c] = lo[1];
			mp_crypto_wipe(lo, sizeof(lo));
		}
	}
	_sca_store_vec(ws->scratch + _SK_T0_0, ws->scratch + _SK_T0_1, s2[0], s2[1], MP_CRYPTO_MLDSA_T0_N);
	_pkencode(pk, rho, t1);
	mp_ct_public_mem(pk, sizeof(pk));
	mp_crypto_shake256(tr, 64, pk, MP_CRYPTO_MLDSA_PK_SIZE);
	mp_ct_public_mem(tr, sizeof(tr));
	memcpy(ws->scratch + _SK_TR, tr, 64);
	memcpy(priv, ws->scratch, MP_CRYPTO_MLDSA_PRIV);
	memcpy(pub, pk, MP_CRYPTO_MLDSA_PK_SIZE);
	ret = TRUE;
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(ws->scratch, sizeof(ws->scratch));
	mp_crypto_wipe(rho, sizeof(rho));
	mp_crypto_wipe(rhop0, sizeof(rhop0));
	mp_crypto_wipe(rhop1, sizeof(rhop1));
	mp_crypto_wipe(k0, sizeof(k0));
	mp_crypto_wipe(k1, sizeof(k1));
	mp_crypto_wipe(tr, sizeof(tr));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(s2, sizeof(s2));
	mp_crypto_wipe(tcol, sizeof(tcol));
	mp_crypto_wipe(pk, sizeof(pk));
	return(ret);
#undef A
#undef s1
#undef s2
#undef tcol
#undef t1
#undef pk
}

static void _sca_split_centered(mp_crypto_mask_rng_t *rng, uint8_t *p0, uint8_t *p1, const int32_t *c, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint32_t v = _modq_i(c[i]);
		uint32_t r = _sca_uniform_q(rng);
		uint32_t o;

		_sca_put24(p0 + MP_CRYPTO_MLDSA_SHARE24 * i, r);
		mp_crypto_mask_gap(NULL, 0);
		o = _submod(v, r);
		_sca_put24(p1 + MP_CRYPTO_MLDSA_SHARE24 * i, o);
		MP_CRYPTO_MASK_PROBE(o);
	}
}

static void _sca_join_vec(int32_t *out, const uint8_t *p0, const uint8_t *p1, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint32_t a = _sca_get24(p0 + MP_CRYPTO_MLDSA_SHARE24 * i);

		mp_crypto_mask_gap(NULL, 0);
		out[i] = _cmod((int32_t)_addmod(a, _sca_get24(p1 + MP_CRYPTO_MLDSA_SHARE24 * i)));
	}
}

static mp_ret_t _mldsa_import_locked(struct _mldsa_ws *ws, const void *fips, void *priv) {
#define s1 (ws->imp.s1)
#define s2 (ws->imp.s2)
#define t0 (ws->imp.t0)
	uint8_t rho[32], K[32], tr[64];
	mp_crypto_mask_rng_t rng;
	unsigned int i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	_skdecode(rho, K, tr, s1, s2, t0, fips);
	memcpy(ws->scratch + _SK_RHO, rho, 32);
	memcpy(ws->scratch + _SK_TR, tr, 64);
	mp_crypto_mask_fill(&rng, ws->scratch + _SK_K0, 32);
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < 32; i++)
		ws->scratch[_SK_K1 + i] = (uint8_t)(K[i] ^ ws->scratch[_SK_K0 + i]);
	_sca_split_centered(&rng, ws->scratch + _SK_S1_0, ws->scratch + _SK_S1_1, s1, MP_CRYPTO_MLDSA_S1_N);
	_sca_split_centered(&rng, ws->scratch + _SK_S2_0, ws->scratch + _SK_S2_1, s2, MP_CRYPTO_MLDSA_S2_N);
	_sca_split_centered(&rng, ws->scratch + _SK_T0_0, ws->scratch + _SK_T0_1, &t0[0][0], MP_CRYPTO_MLDSA_T0_N);
	memcpy(priv, ws->scratch, MP_CRYPTO_MLDSA_PRIV);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(ws->scratch, sizeof(ws->scratch));
	mp_crypto_wipe(rho, sizeof(rho));
	mp_crypto_wipe(K, sizeof(K));
	mp_crypto_wipe(tr, sizeof(tr));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(s2, sizeof(s2));
	mp_crypto_wipe(t0, sizeof(t0));
	return(TRUE);
#undef s1
#undef s2
#undef t0
}

static mp_ret_t _mldsa_export_locked(struct _mldsa_ws *ws, const void *priv, void *fips) {
#define s1 (ws->exp.s1)
#define s2 (ws->exp.s2)
#define t0 (ws->exp.t0)
	uint8_t rho[32], K[32], tr[64];
	const uint8_t *key = priv;
	mp_crypto_mask_rng_t rng;
	unsigned int i;

	if(mp_crypto_mask_start(&rng) != TRUE)
		return(FALSE);
	memcpy(rho, key + _SK_RHO, 32);
	memcpy(tr, key + _SK_TR, 64);
	for(i = 0; i < 32; i++)
		K[i] = (uint8_t)(key[_SK_K0 + i] ^ key[_SK_K1 + i]);
	_sca_join_vec(s1, key + _SK_S1_0, key + _SK_S1_1, MP_CRYPTO_MLDSA_S1_N);
	_sca_join_vec(s2, key + _SK_S2_0, key + _SK_S2_1, MP_CRYPTO_MLDSA_S2_N);
	_sca_join_vec(&t0[0][0], key + _SK_T0_0, key + _SK_T0_1, MP_CRYPTO_MLDSA_T0_N);
	mp_ct_public_mem(rho, sizeof(rho));
	mp_ct_public_mem(tr, sizeof(tr));
	mp_ct_public_mem(K, sizeof(K));
	mp_ct_public_mem(s1, sizeof(s1));
	mp_ct_public_mem(s2, sizeof(s2));
	mp_ct_public_mem(t0, sizeof(t0));
	_skencode(fips, rho, K, tr, s1, s2, t0);
	mp_crypto_mask_stop(&rng);
	mp_crypto_wipe(rho, sizeof(rho));
	mp_crypto_wipe(K, sizeof(K));
	mp_crypto_wipe(tr, sizeof(tr));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(s2, sizeof(s2));
	mp_crypto_wipe(t0, sizeof(t0));
	return(TRUE);
#undef s1
#undef s2
#undef t0
}

mp_ret_t mp_crypto_mldsa_priv_import(const void *fips, unsigned int fipslen, void *priv, unsigned int privsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mldsa_ws *ws;
	mp_ret_t ret;

	if(!fips || !priv || fipslen != MP_CRYPTO_MLDSA_SK_SIZE || privsize < MP_CRYPTO_MLDSA_PRIV)
		return(FALSE);
	key = mp_crypto_pool_take(&_mldsa_pool, &slot);
	ws = &_mldsa_ws[slot];
	ret = _mldsa_import_locked(ws, fips, priv);
	mp_crypto_pool_give(&_mldsa_pool, slot, key);
	return(ret);
}

mp_ret_t mp_crypto_mldsa_priv_export(const void *priv, unsigned int privlen, void *fips, unsigned int fipssize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mldsa_ws *ws;
	mp_ret_t ret;

	if(!priv || !fips || privlen != MP_CRYPTO_MLDSA_PRIV || fipssize < MP_CRYPTO_MLDSA_SK_SIZE)
		return(FALSE);
	key = mp_crypto_pool_take(&_mldsa_pool, &slot);
	ws = &_mldsa_ws[slot];
	ret = _mldsa_export_locked(ws, priv, fips);
	mp_crypto_pool_give(&_mldsa_pool, slot, key);
	return(ret);
}

#endif /* MP_CRYPTO_SCA */

static unsigned int _mldsa_sign_locked(struct _mldsa_ws *ws, const void *priv, const void *msg, unsigned int len, const uint8_t rnd[32], uint8_t *sig) {
#ifdef MP_CRYPTO_SCA
	return(_mldsa_sign_sca(ws, priv, (uint8_t *)priv, msg, len, rnd, sig));
#else
	uint8_t rho[32], K[32], tr[64], mu[64], rhopp[64];
#define s1 (ws->sign.s1)
#define s2 (ws->sign.s2)
#define t0 (ws->sign.t0)
#define s1hat (ws->sign.s1hat)
#define s2hat (ws->sign.s2hat)
#define t0hat (ws->sign.t0hat)
#define Ahat (ws->sign.Ahat)
#define y (ws->sign.y)
#define yhat (ws->sign.yhat)
#define what (ws->sign.what)
#define w (ws->sign.w)
#define w1 (ws->sign.w1)
#define z (ws->sign.z)
#define h (ws->sign.h)
#define c (ws->sign.c)
#define chat_hat (ws->sign.chat_hat)
#define tmp (ws->sign.tmp)
#define t0p_hat (ws->sign.t0p_hat)
#define s2p_hat (ws->sign.s2p_hat)
#define chat (ws->sign.chat)
#define w1b (ws->sign.w1b)
	unsigned int w1bytes = MP_CRYPTO_MLDSA_K * 32 * _bitlen(_HM - 1);
	unsigned int ret = 0;
	unsigned int k, i, n;

	_skdecode(rho, K, tr, s1, s2, t0, priv);
	for(i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			s1hat[i * MP_CRYPTO_MLDSA_N + n] = _modq_i(s1[i * MP_CRYPTO_MLDSA_N + n]);
		_ntt(&s1hat[i * MP_CRYPTO_MLDSA_N]);
	}
	for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			s2hat[i * MP_CRYPTO_MLDSA_N + n] = _modq_i(s2[i * MP_CRYPTO_MLDSA_N + n]);
		_ntt(&s2hat[i * MP_CRYPTO_MLDSA_N]);
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			t0hat[i * MP_CRYPTO_MLDSA_N + n] = _modq_i(t0[i][n]);
		_ntt(&t0hat[i * MP_CRYPTO_MLDSA_N]);
	}
	_expandA(Ahat, rho);
	_h_mu(mu, tr, msg, len);
	_h_rhopp(rhopp, K, rnd, mu);

	for(k = 0; ; k += MP_CRYPTO_MLDSA_L) {
		uint32_t zbad = 0, r0bad = 0;

		if(k > 2000)
			goto out;
		_expandmask(y, rhopp, k);
		for(i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
				yhat[i * MP_CRYPTO_MLDSA_N + n] = _modq_i(y[i * MP_CRYPTO_MLDSA_N + n]);
			_ntt(&yhat[i * MP_CRYPTO_MLDSA_N]);
		}
		_matvec_ntt(what, Ahat, yhat);
		for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
			memcpy(&w[i * MP_CRYPTO_MLDSA_N], &what[i * MP_CRYPTO_MLDSA_N], MP_CRYPTO_MLDSA_N * sizeof(uint32_t));
			_intt(&w[i * MP_CRYPTO_MLDSA_N]);
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
				w1[i][n] = (int32_t)_highbits(w[i * MP_CRYPTO_MLDSA_N + n]);
		}
		_w1encode(w1b, (const int32_t (*)[MP_CRYPTO_MLDSA_N])w1);
		_h_chat(chat, mu, w1b, w1bytes);
		_sampleinball(c, chat, MP_CRYPTO_MLDSA_CHASH);
		for(n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			chat_hat[n] = _modq_i(c[n]);
		_ntt(chat_hat);

		/* z = y + NTT^-1(c o s1); r0 = LowBits(w - NTT^-1(c o s2)) */
		for(i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
			_pmul(tmp, chat_hat, &s1hat[i * MP_CRYPTO_MLDSA_N]);
			_intt(tmp);
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
				int32_t v = _cmod((int32_t)tmp[n] + y[i * MP_CRYPTO_MLDSA_N + n]);

				z[i * MP_CRYPTO_MLDSA_N + n] = v;
				zbad |= _abs_ge(v, (uint32_t)(MP_CRYPTO_MLDSA_GAMMA1 - MP_CRYPTO_MLDSA_BETA));
			}
		}
		for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
			_pmul(tmp, chat_hat, &s2hat[i * MP_CRYPTO_MLDSA_N]);
			_intt(tmp);
			for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
				int32_t s2p = _cmod((int32_t)tmp[n]);
				uint32_t r = _submod(w[i * MP_CRYPTO_MLDSA_N + n], _modq_i(s2p));
				int32_t r0 = _lowbits(r);

				r0bad |= _abs_ge(r0, (uint32_t)(MP_CRYPTO_MLDSA_GAMMA2 - MP_CRYPTO_MLDSA_BETA));
			}
		}
		if(mp_ct_public(zbad | r0bad) == 0) {
			uint32_t t0bad = 0;
			unsigned int hw = 0;

			memset(h, 0, sizeof(h));
			for(i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
				_pmul(t0p_hat, chat_hat, &t0hat[i * MP_CRYPTO_MLDSA_N]);
				_intt(t0p_hat);
				_pmul(s2p_hat, chat_hat, &s2hat[i * MP_CRYPTO_MLDSA_N]);
				_intt(s2p_hat);
				for(n = 0; n < MP_CRYPTO_MLDSA_N; n++) {
					int32_t t0p = _cmod((int32_t)t0p_hat[n]);
					int32_t s2p = _cmod((int32_t)s2p_hat[n]);
					uint32_t r = _addmod(_submod(w[i * MP_CRYPTO_MLDSA_N + n], _modq_i(s2p)), _modq_i(t0p));

					t0bad |= _abs_ge(t0p, (uint32_t)MP_CRYPTO_MLDSA_GAMMA2);
					h[i][n] = (int32_t)_makehint(-t0p, r);
					hw += (unsigned int)h[i][n];
				}
			}
			if(mp_ct_public(t0bad | mp_ct_lt((uint32_t)MP_CRYPTO_MLDSA_OMEGA, hw)) == 0) {
				_sigencode(sig, chat, z, (const int32_t (*)[MP_CRYPTO_MLDSA_N])h);
				ret = MP_CRYPTO_MLDSA_SIG_SIZE;
				goto out;
			}
		}
	}
out:
	mp_crypto_wipe(rho, sizeof(rho));
	mp_crypto_wipe(K, sizeof(K));
	mp_crypto_wipe(tr, sizeof(tr));
	mp_crypto_wipe(mu, sizeof(mu));
	mp_crypto_wipe(rhopp, sizeof(rhopp));
	mp_crypto_wipe(s1, sizeof(s1));
	mp_crypto_wipe(s2, sizeof(s2));
	mp_crypto_wipe(t0, sizeof(t0));
	mp_crypto_wipe(s1hat, sizeof(s1hat));
	mp_crypto_wipe(s2hat, sizeof(s2hat));
	mp_crypto_wipe(t0hat, sizeof(t0hat));
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(yhat, sizeof(yhat));
	mp_crypto_wipe(what, sizeof(what));
	mp_crypto_wipe(w, sizeof(w));
	mp_crypto_wipe(w1, sizeof(w1));
	mp_crypto_wipe(z, sizeof(z));
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_wipe(c, sizeof(c));
	mp_crypto_wipe(chat_hat, sizeof(chat_hat));
	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(t0p_hat, sizeof(t0p_hat));
	mp_crypto_wipe(s2p_hat, sizeof(s2p_hat));
	mp_crypto_wipe(chat, sizeof(chat));
	mp_crypto_wipe(w1b, sizeof(w1b));
	return(ret);
#undef s1
#undef s2
#undef t0
#undef s1hat
#undef s2hat
#undef t0hat
#undef Ahat
#undef y
#undef yhat
#undef what
#undef w
#undef w1
#undef z
#undef h
#undef c
#undef chat_hat
#undef tmp
#undef t0p_hat
#undef s2p_hat
#undef chat
#undef w1b
#endif
}


/**
 * @brief Sign with an explicit nonce
 *
 * FIPS 204 Sign_internal. rnd is mixed into rho''. Thirty-two zero bytes
 * reproduce the deterministic signature.
 *
 * @param[in,out] priv Secret key, MP_CRYPTO_MLDSA_PRIV bytes. With MP_CRYPTO_SCA the refreshed shares are written in one pass when the call succeeds
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[in] rnd 32-byte nonce
 * @param[out] sig MP_CRYPTO_MLDSA_SIG_SIZE bytes
 * @return The signature size, or 0 on failure. With MP_CRYPTO_SCA, also 0
 *         when the mask entropy is missing; sig and priv are not written.
 */
unsigned int mp_crypto_mldsa_sign_rnd(const void *priv, const void *msg, unsigned int len, const uint8_t rnd[32], uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mldsa_ws *ws;
	unsigned int ret;

	key = mp_crypto_pool_take(&_mldsa_pool, &slot);
	ws = &_mldsa_ws[slot];
	ret = _mldsa_sign_locked(ws, priv, msg, len, rnd, sig);
	mp_crypto_pool_give(&_mldsa_pool, slot, key);
	return(ret);
}

/**
 * @brief Sign
 *
 * Hedged. Draws rnd with mp_crypto_rng_bytes() when the RNG module is in
 * the build and MP_CRYPTO_MLDSA_DETERMINISTIC is off, and returns 0 when
 * that draw fails. With no RNG module, or with the setting on, rnd is 0.
 *
 * @param[in,out] priv Secret key, MP_CRYPTO_MLDSA_PRIV bytes. With MP_CRYPTO_SCA the refreshed shares are written in one pass when the call succeeds
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig MP_CRYPTO_MLDSA_SIG_SIZE bytes
 * @return The signature size, or 0 on failure. With MP_CRYPTO_SCA, also 0
 *         when the mask entropy is missing; sig and priv are not written.
 */
static int _mldsa_rnd(uint8_t rnd[32]) {
#ifdef MP_CRYPTO_MLDSA_DETERMINISTIC
	memset(rnd, 0, 32);
	return(1);
#elif defined(SUPPORT_COMMON_CRYPTO_RNG)
	if(mp_crypto_rng_bytes(rnd, 32) != TRUE) {
		static mp_bool_t said;

		if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
			mp_printk("ML-DSA: the RNG refused the hedged nonce");
		}
		return(0);
	}
	return(1);
#else
	memset(rnd, 0, 32);
	return(1);
#endif
}

unsigned int mp_crypto_mldsa_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mldsa_ws *ws;
	uint8_t rnd[32];
	unsigned int ret;

	key = mp_crypto_pool_take(&_mldsa_pool, &slot);
	ws = &_mldsa_ws[slot];
	ret = 0;
	if(_mldsa_rnd(rnd))
		ret = _mldsa_sign_locked(ws, priv, msg, len, rnd, sig);
	mp_crypto_wipe(rnd, sizeof(rnd));
	mp_crypto_pool_give(&_mldsa_pool, slot, key);
	return(ret);
}

/**
 * @brief Sign into a second key buffer
 *
 * Same rnd rule as mp_crypto_mldsa_sign. priv is not written. With
 * MP_CRYPTO_SCA, priv_out receives the refreshed shares. Without it,
 * priv_out receives a copy of priv. The two buffers do not overlap.
 *
 * @param[in] priv Secret key, MP_CRYPTO_MLDSA_PRIV bytes
 * @param[out] priv_out Refreshed key, or a copy when MP_CRYPTO_SCA is off
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig MP_CRYPTO_MLDSA_SIG_SIZE bytes
 * @return The signature size, or 0 on failure. Nothing is written on failure.
 */
unsigned int mp_crypto_mldsa_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mldsa_ws *ws;
	uint8_t rnd[32];
	unsigned int ret = 0;

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	key = mp_crypto_pool_take(&_mldsa_pool, &slot);
	ws = &_mldsa_ws[slot];
	if(_mldsa_rnd(rnd)) {
#ifdef MP_CRYPTO_SCA
		ret = _mldsa_sign_sca(ws, priv, priv_out, msg, len, rnd, sig);
#else
		ret = _mldsa_sign_locked(ws, priv, msg, len, rnd, sig);
		if(ret)
			memcpy(priv_out, priv, MP_CRYPTO_MLDSA_SK_SIZE);
#endif
	}
	mp_crypto_wipe(rnd, sizeof(rnd));
	mp_crypto_pool_give(&_mldsa_pool, slot, key);
	return(ret);
}

static mp_bool_t _mldsa_verify_locked(struct _mldsa_ws *ws, const void *pub, const void *msg, unsigned int len,
		const void *sig, unsigned int siglen) {
#define t1 (ws->verify.t1)
#define chat (ws->verify.chat)
#define z (ws->verify.z)
#define h (ws->verify.h)
#define Ahat (ws->verify.Ahat)
#define c (ws->verify.c)
#define chat_hat (ws->verify.chat_hat)
#define t1d_hat (ws->verify.t1d_hat)
#define zhat (ws->verify.zhat)
#define matvec (ws->verify.matvec)
#define wphat (ws->verify.wphat)
#define wp (ws->verify.wp)
#define w1p (ws->verify.w1p)
#define w1pb (ws->verify.w1pb)
	if(siglen != MP_CRYPTO_MLDSA_SIG_SIZE)
		return NO;
	uint8_t rho[32];
	_pkdecode(rho, t1, pub);

	if(!_sigdecode(chat, z, h, sig))
		return NO;

	_expandA(Ahat, rho);

	uint8_t tr[64];
	mp_crypto_shake256(tr, 64, pub, MP_CRYPTO_MLDSA_PK_SIZE);
	uint8_t mu[64];
	_h_mu(mu, tr, msg, len);

	_sampleinball(c, chat, MP_CRYPTO_MLDSA_CHASH);
	for(unsigned int n = 0; n < MP_CRYPTO_MLDSA_N; n++) chat_hat[n] = _modq_i(c[n]);
	_ntt(chat_hat);

	/* NTT(t1 * 2^d) */
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		for(unsigned int n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			t1d_hat[i * MP_CRYPTO_MLDSA_N + n] = _modq((uint64_t)t1[i][n] << MP_CRYPTO_MLDSA_D);
		_ntt(&t1d_hat[i * MP_CRYPTO_MLDSA_N]);
	}
	/* NTT(z) */
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_L; i++) {
		for(unsigned int n = 0; n < MP_CRYPTO_MLDSA_N; n++) zhat[i * MP_CRYPTO_MLDSA_N + n] = _modq_i(z[i * MP_CRYPTO_MLDSA_N + n]);
		_ntt(&zhat[i * MP_CRYPTO_MLDSA_N]);
	}
	/* w' = NTT^-1(ScalarVectorNTT(chat_hat, t1d_hat) - MatrixVectorNTT(Ahat, zhat)) */
	_matvec_ntt(matvec, Ahat, zhat);
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		uint32_t tmp[MP_CRYPTO_MLDSA_N];
		_pmul(tmp, chat_hat, &t1d_hat[i * MP_CRYPTO_MLDSA_N]);
		for(unsigned int n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			wphat[i * MP_CRYPTO_MLDSA_N + n] = _submod(matvec[i * MP_CRYPTO_MLDSA_N + n], tmp[n]);
	}
	for(unsigned int i = 0; i < MP_CRYPTO_MLDSA_K; i++) {
		memcpy(&wp[i * MP_CRYPTO_MLDSA_N], &wphat[i * MP_CRYPTO_MLDSA_N], MP_CRYPTO_MLDSA_N * sizeof(uint32_t));
		_intt(&wp[i * MP_CRYPTO_MLDSA_N]);
		for(unsigned int n = 0; n < MP_CRYPTO_MLDSA_N; n++)
			w1p[i][n] = (int32_t)_usehint((uint32_t)h[i][n], wp[i * MP_CRYPTO_MLDSA_N + n]);
	}

	unsigned int w1bl = MP_CRYPTO_MLDSA_K * 32 * _bitlen(_HM - 1);
	_w1encode(w1pb, (const int32_t (*)[MP_CRYPTO_MLDSA_N])w1p);
	uint8_t chatp[MP_CRYPTO_MLDSA_CHASH];
	_h_chat(chatp, mu, w1pb, w1bl);

	if(_infnorm(z, MP_CRYPTO_MLDSA_L * MP_CRYPTO_MLDSA_N) >= (int32_t)(MP_CRYPTO_MLDSA_GAMMA1 - MP_CRYPTO_MLDSA_BETA))
		return NO;
	if(memcmp(chat, chatp, MP_CRYPTO_MLDSA_CHASH) != 0)
		return NO;
	return YES;
#undef t1
#undef chat
#undef z
#undef h
#undef Ahat
#undef c
#undef chat_hat
#undef t1d_hat
#undef zhat
#undef matvec
#undef wphat
#undef wp
#undef w1p
#undef w1pb
}



/* ---- ML-DSA. Verify_internal (FIPS 204 Alg 8) ------------------------- */
mp_bool_t mp_crypto_mldsa_verify(const void *pub, const void *msg, unsigned int len,
		const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mldsa_ws *ws;
	mp_bool_t ret;

	key = mp_crypto_pool_take(&_mldsa_pool, &slot);
	ws = &_mldsa_ws[slot];
	ret = _mldsa_verify_locked(ws, pub, msg, len, sig, siglen);
	mp_crypto_pool_give(&_mldsa_pool, slot, key);
	return(ret);
}

static unsigned int _mldsa_sign_fuse_locked(struct _mldsa_ws *ws, const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	static mp_bool_t said;

	(void)ws;

	if(!sig || (len && !msg))
		return(0);
#ifdef MP_ARCH_MLDSA
	unsigned int n;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_MLDSA) != YES)
		return(0);
#endif
	n = mp_arch_mldsa_sign_fuse(fuse, wrapped, wrappedlen, msg, len, sig);
	if(!n && __atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("ML-DSA: the accelerator refused the fuse");
	}
	return(n);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED) == NO) {
		mp_printk("ML-DSA: this build has no fuse");
	}
	return(0);
#endif
}



/**
 * @brief Sign with a fuse slot
 *
 * A series that declares an ML-DSA accelerator provides mp_arch_mldsa_sign_fuse().
 * wrapped is the blob that arch defines.
 *
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_MLDSA
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] msg Message
 * @param[in] len Message length
 * @param[out] sig MP_CRYPTO_MLDSA_SIG_SIZE bytes
 * @return The signature size, or 0 when this series has no such accelerator
 */
unsigned int mp_crypto_mldsa_sign_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mldsa_ws *ws;
	unsigned int ret;

	key = mp_crypto_pool_take(&_mldsa_pool, &slot);
	ws = &_mldsa_ws[slot];
	ret = _mldsa_sign_fuse_locked(ws, fuse, wrapped, wrappedlen, msg, len, sig);
	mp_crypto_pool_give(&_mldsa_pool, slot, key);
	return(ret);
}


/**@}*/

#endif /* SUPPORT_COMMON_CRYPTO_SIGN_MLDSA */
