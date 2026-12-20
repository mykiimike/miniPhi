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

#ifdef SUPPORT_COMMON_CRYPTO_KEM_MLKEM

#include <crypto/ct.h>
#ifdef SUPPORT_COMMON_CRYPTO_RNG
#include <crypto/rng.h>
#endif
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif

/**
@defgroup mpCommonMlkem ML-KEM

@ingroup mpCommon

@brief ML-KEM-512, ML-KEM-768 and ML-KEM-1024 (FIPS 203)

The parameter set is MP_CRYPTO_MLKEM_LEVEL. Encapsulation returns 0 when a
12-bit coefficient of the encapsulation key is not in 0..q-1 (FIPS 203
modulus check), and does not write the outputs. Decapsulation returns NO
when the ciphertext length is wrong or the stored H(ek) is not SHA3-256 of
the embedded encapsulation key (FIPS 203 hash check), and does not write
the shared secret. A ciphertext of the right length under a key that passes
the hash check returns YES: the shared secret, or the implicit-rejection
secret.

The secret path is written with no secret-dependent branch and no secret
table index. The Barrett product goes through mp_ct_mul, the ciphertext
compare is mp_ct_memneq, and the select is a mask from mp_ct_mask held
across mp_ct_barrier so the compiler cannot turn it back into a branch.
Secret buffers are cleared with mp_crypto_wipe. Constant time is a property
of the compiled code of each target. Sampling the public matrix from rho may
reject, and the input checks above may return early. Each slot of the
module pool has its own scratch. A caller waits when every slot is held.

With MP_CRYPTO_SCA the stored decapsulation key is s_hat share 0, the
encapsulation key, H(ek), z share 0, s_hat share 1 and z share 1. s_hat is
two arithmetic shares mod q, z two Boolean shares. Key generation absorbs
Boolean shares of d into the masked Keccak, keeps sigma as the squeezed
shares, and samples s and e with the masked PRF and CBD. The NTT runs on
each share. Those shares of s are what the key stores. t = As + e is
accumulated per share and opened into the encapsulation key. rho is public,
so it is opened before the matrix sampler, which rejects. z is split into
the key at the start. Decapsulation refreshes the shares in scratch and
copies the whole key back in one pass at the end. mp_crypto_mlkem_decaps_to
writes that pass into a second buffer so a stored key can be replaced by a
pointer swap. Linear steps run one share over the polynomial, clear the
temporaries, then the other share. Compression goes through an
arithmetic-to-Boolean conversion and a masked range test. G, the CBD sampler
and J run on the masked Keccak. The ciphertext comparison stays masked: a
Boolean mask selects K' or J(z||c), and only the shared secret is unmasked
as the caller's output. No entropy means the call fails and neither the
shared secret nor the key is written. Encapsulation does not use the
long-term secret. With MP_CRYPTO_SCA_ENCAPS it is the masked re-encryption.
mp_crypto_mlkem_encaps splits the coins into Boolean shares, so m is in the
clear at that call. mp_crypto_mlkem_encaps_rng draws share 0 from
mp_crypto_rng_bytes and share 1 from the mask generator and does not form m.
Without that path it draws m, encapsulates, and wipes m. A failed draw writes
nothing. K and the ciphertext are opened at the end. With
MP_CRYPTO_SCA_SHUFFLE the masked Compress_1, the re-encryption comparison,
CBD and the message-bit conversion each take a fresh permutation of one
polynomial. The NTT stays in order. The fuse path is the accelerator's.

@{
*/

#define _Q 3329
#define _N 256
#define _K MP_CRYPTO_MLKEM_K
#define _ETA1 MP_CRYPTO_MLKEM_ETA1
#define _ETA2 MP_CRYPTO_MLKEM_ETA2
#define _DU MP_CRYPTO_MLKEM_DU
#define _DV MP_CRYPTO_MLKEM_DV
#define _HALF (_Q / 2)
/** floor(2^32 / 3329). One correction covers every product this file builds. */
#define _BARRETT 1290167u
#define _S_BYTES (_K * MP_CRYPTO_MLKEM_POLY12)
#define _EK_OFF _S_BYTES
#define _H_OFF (_EK_OFF + MP_CRYPTO_MLKEM_PUB)
#define _Z_OFF (_H_OFF + 32)
#define _MLKEM_ENCAPS_ON MP_CRYPTO_SCA_ENCAPS
#ifdef MP_CRYPTO_SCA
#define _S1_OFF (_Z_OFF + 32)
#define _Z1_OFF (_S1_OFF + _S_BYTES)
#define _PRF_BYTES (64 * 3)
#endif

/** zeta^{BitRev7(i)} mod q. Index 0 is zeta^0 and is not read by the NTT. */
static const int16_t _zeta[128] = {
	1, 1729, 2580, 3289, 2642, 630, 1897, 848, 1062, 1919, 193, 797,
	2786, 3260, 569, 1746, 296, 2447, 1339, 1476, 3046, 56, 2240, 1333,
	1426, 2094, 535, 2882, 2393, 2879, 1974, 821, 289, 331, 3253, 1756,
	1197, 2304, 2277, 2055, 650, 1977, 2513, 632, 2865, 33, 1320, 1915,
	2319, 1435, 807, 452, 1438, 2868, 1534, 2402, 2647, 2617, 1481, 648,
	2474, 3110, 1227, 910, 17, 2761, 583, 2649, 1637, 723, 2288, 1100,
	1409, 2662, 3281, 233, 756, 2156, 3015, 3050, 1703, 1651, 2789, 1789,
	1847, 952, 1461, 2687, 939, 2308, 2437, 2388, 733, 2337, 268, 641,
	1584, 2298, 2037, 3220, 375, 2549, 2090, 1645, 1063, 319, 2773, 757,
	2099, 561, 2466, 2594, 2804, 1092, 403, 1026, 1143, 2150, 2775, 886,
	1722, 1212, 1874, 1029, 2110, 2935, 885, 2154,
};

/** zeta^{2*BitRev7(i)+1} mod q, the base-case multiplier of pair i. */
static const int16_t _gamma[128] = {
	17, 3312, 2761, 568, 583, 2746, 2649, 680, 1637, 1692, 723, 2606,
	2288, 1041, 1100, 2229, 1409, 1920, 2662, 667, 3281, 48, 233, 3096,
	756, 2573, 2156, 1173, 3015, 314, 3050, 279, 1703, 1626, 1651, 1678,
	2789, 540, 1789, 1540, 1847, 1482, 952, 2377, 1461, 1868, 2687, 642,
	939, 2390, 2308, 1021, 2437, 892, 2388, 941, 733, 2596, 2337, 992,
	268, 3061, 641, 2688, 1584, 1745, 2298, 1031, 2037, 1292, 3220, 109,
	375, 2954, 2549, 780, 2090, 1239, 1645, 1684, 1063, 2266, 319, 3010,
	2773, 556, 757, 2572, 2099, 1230, 561, 2768, 2466, 863, 2594, 735,
	2804, 525, 1092, 2237, 403, 2926, 1026, 2303, 1143, 2186, 2150, 1179,
	2775, 554, 886, 2443, 1722, 1607, 1212, 2117, 1874, 1455, 1029, 2300,
	2110, 1219, 2935, 394, 885, 2444, 2154, 1175,
};

/** Scratch of one operation. The pool has MP_CRYPTO_MLKEM_SLOTS of these. */
struct _mlkem_ws {
	int16_t a[_K][_K][_N];
	int16_t s[_K][_N];
	int16_t e[_K][_N];
	int16_t t[_K][_N];
	int16_t u[_K][_N];
	int16_t v[_N];
	int16_t tmp[_N];
	uint8_t ct2[MP_CRYPTO_MLKEM_CT];
	uint8_t jin[32 + MP_CRYPTO_MLKEM_CT];
#ifdef MP_CRYPTO_SCA
	mp_crypto_mask_rng_t rng;
	mp_crypto_mask_keccak_t kec;
	uint8_t prf0[_PRF_BYTES];
	uint8_t prf1[_PRF_BYTES];
	uint8_t m0[32];
	uint8_t m1[32];
	uint8_t g0[64];
	uint8_t g1[64];
	uint8_t kb0[32];
	uint8_t kb1[32];
	/** Refreshed key. The caller's buffer is copied here and written back once. */
	uint8_t dk2[MP_CRYPTO_MLKEM_PRIV];
	/** Share-1 inputs of one linear step, consumed only after share 0 is done. */
	int16_t hold[2][_N];
#if MP_CRYPTO_SCA_SHUFFLE
	/** Order of one polynomial. From the mask generator, not from the secret. */
	uint16_t perm[_N];
#endif
#endif
};

static struct _mlkem_ws _mlkem_ws[MP_CRYPTO_MLKEM_SLOTS];
MP_CRYPTO_POOL(_mlkem_pool, MP_CRYPTO_MLKEM_SLOTS);

/* Helpers take the caller's slot as ws. Names stay the old scratch names. */
#define _a (ws->a)
#define _s (ws->s)
#define _e (ws->e)
#define _t (ws->t)
#define _u (ws->u)
#define _v (ws->v)
#define _tmp (ws->tmp)
#define _ct2 (ws->ct2)
#define _jin (ws->jin)
#ifdef MP_CRYPTO_SCA
#define _rng (ws->rng)
#define _kec (ws->kec)
#define _prf0 (ws->prf0)
#define _prf1 (ws->prf1)
#define _m0 (ws->m0)
#define _m1 (ws->m1)
#define _g0 (ws->g0)
#define _g1 (ws->g1)
#define _kb0 (ws->kb0)
#define _kb1 (ws->kb1)
#define _dk2 (ws->dk2)
#define _hold (ws->hold)
#if MP_CRYPTO_SCA_SHUFFLE
#define _perm (ws->perm)
#endif
#endif

#ifdef MP_CRYPTO_MLKEM_TEST_HOLD
static int _mlkem_held;
static int _mlkem_held_max;
static unsigned int _mlkem_depth_max;

/** slot is this caller's. Its depth is not written again until give. */
static void _mlkem_hold_enter(unsigned int slot) {
	unsigned int d, dm;
	int n, m;

	d = _mlkem_pool_slots[slot].depth;
	dm = __atomic_load_n(&_mlkem_depth_max, __ATOMIC_RELAXED);
	while(d > dm && !__atomic_compare_exchange_n(&_mlkem_depth_max, &dm, d, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
	n = __atomic_add_fetch(&_mlkem_held, 1, __ATOMIC_SEQ_CST);
	m = __atomic_load_n(&_mlkem_held_max, __ATOMIC_RELAXED);
	while(n > m && !__atomic_compare_exchange_n(&_mlkem_held_max, &m, n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
		;
}

static void _mlkem_hold_leave(void) {
	__atomic_sub_fetch(&_mlkem_held, 1, __ATOMIC_SEQ_CST);
}
#else
#define _mlkem_hold_enter(slot) ((void)(slot))
#define _mlkem_hold_leave() ((void)0)
#endif

/** Quotient by q. u stays below (q - 1)^2, where one correction is enough. */
static uint32_t _divq(uint32_t u) {
	uint32_t q = (uint32_t)(mp_ct_mul(u, _BARRETT) >> 32);
	uint32_t r = u - q * (uint32_t)_Q;
	uint32_t ge = ((r - (uint32_t)_Q) >> 31) ^ 1u;

	return(q + ge);
}

/** Coefficient into [0, q). A negative input is at most one q below zero. */
static int16_t _freeze(int32_t x) {
	uint32_t neg = (uint32_t)(x >> 31);
	uint32_t u = (uint32_t)(x + (int32_t)((uint32_t)_Q & neg));
	uint32_t q = _divq(u);

	return((int16_t)(u - q * (uint32_t)_Q));
}

static int16_t _add(int16_t a, int16_t b) {
	return(_freeze((int32_t)a + b));
}

static int16_t _sub(int16_t a, int16_t b) {
	return(_freeze((int32_t)a - b));
}

static int16_t _mul(int16_t a, int16_t b) {
	return(_freeze((int32_t)a * b));
}

static void _ntt(int16_t f[_N]) {
	int len, start, j, i = 1;

	for(len = 128; len >= 2; len >>= 1) {
		for(start = 0; start < _N; start += 2 * len) {
			int16_t zeta = _zeta[i++];

			for(j = start; j < start + len; j++) {
				int16_t u = f[j];
				int16_t t = _mul(zeta, f[j + len]);

				f[j] = _add(u, t);
				f[j + len] = _sub(u, t);
			}
		}
	}
}

static void _invntt(int16_t f[_N]) {
	int len, start, j, i = 127;

	for(len = 2; len <= 128; len <<= 1) {
		for(start = 0; start < _N; start += 2 * len) {
			int16_t zeta = _zeta[i--];

			for(j = start; j < start + len; j++) {
				int16_t t = f[j];

				f[j] = _add(t, f[j + len]);
				f[j + len] = _mul(zeta, _sub(f[j + len], t));
			}
		}
	}
	for(j = 0; j < _N; j++)
		f[j] = _mul(f[j], 3303);
}

static void _basemul(int16_t r[_N], const int16_t a[_N], const int16_t b[_N]) {
	int i;

	for(i = 0; i < 128; i++) {
		int16_t a0 = a[2 * i], a1 = a[2 * i + 1];
		int16_t b0 = b[2 * i], b1 = b[2 * i + 1];
		int16_t g = _gamma[i];

		r[2 * i] = _add(_mul(a0, b0), _mul(_mul(a1, b1), g));
		r[2 * i + 1] = _add(_mul(a0, b1), _mul(a1, b0));
	}
}

static void _encode(uint8_t *out, const int16_t *a, int d, int n) {
	uint32_t acc = 0;
	int bits = 0, o = 0, i;
	int mask = (1 << d) - 1;

	for(i = 0; i < n; i++) {
		acc |= (uint32_t)(_freeze(a[i]) & mask) << bits;
		bits += d;
		while(bits >= 8) {
			out[o++] = (uint8_t)acc;
			acc >>= 8;
			bits -= 8;
		}
	}
}

static void _decode(int16_t *a, const uint8_t *in, int d, int n) {
	uint32_t acc = 0;
	int bits = 0, o = 0, i;
	int mask = (1 << d) - 1;

	for(i = 0; i < n; i++) {
		while(bits < d) {
			acc |= (uint32_t)in[o++] << bits;
			bits += 8;
		}
		a[i] = (int16_t)(acc & (uint32_t)mask);
		acc >>= d;
		bits -= d;
	}
}

/** round(2^d / q * x) mod 2^d. d is a public parameter. */
static int16_t _compress(int16_t x, int d) {
	uint32_t v = ((uint32_t)_freeze(x) << d) + (uint32_t)_HALF;

	return((int16_t)(_divq(v) & ((1u << d) - 1u)));
}

static int16_t _decompress(int16_t y, int d) {
	return((int16_t)(((uint32_t)y * (uint32_t)_Q + (1u << (d - 1))) >> d));
}

#if !defined(MP_CRYPTO_SCA) || !_MLKEM_ENCAPS_ON
static int _bit(const uint8_t *b, int i) {
	return((b[i >> 3] >> (i & 7)) & 1);
}

static void _cbd(int16_t f[_N], const uint8_t *buf, int eta) {
	int i, j;

	for(i = 0; i < _N; i++) {
		int x = 0, y = 0;

		for(j = 0; j < eta; j++) {
			x += _bit(buf, 2 * i * eta + j);
			y += _bit(buf, 2 * i * eta + eta + j);
		}
		f[i] = _freeze(x - y);
	}
}

static void _prf(uint8_t *out, unsigned outlen, const uint8_t sigma[32], uint8_t n) {
	uint8_t in[33];

	memcpy(in, sigma, 32);
	in[32] = n;
	mp_crypto_shake256(out, outlen, in, 33);
	mp_crypto_wipe(in, sizeof(in));
}
#endif

/** Public matrix entry. Rejection depends on rho, which is not a secret. */
static void _sample(int16_t f[_N], const uint8_t rho[32], uint8_t x, uint8_t y) {
	mp_crypto_shake128_t c;
	uint8_t in[34];
	uint8_t buf[168];
	unsigned off = 0, filled = 0, n = 0;

	memcpy(in, rho, 32);
	in[32] = x;
	in[33] = y;
	mp_crypto_shake128_init(&c);
	mp_crypto_shake128_absorb(&c, in, 34);
	mp_crypto_shake128_finalize(&c);
	while(n < _N) {
		uint32_t d1, d2;

		if(off + 3 > filled) {
			mp_crypto_shake128_squeeze(&c, buf, sizeof(buf));
			off = 0;
			filled = sizeof(buf);
		}
		d1 = (uint32_t)buf[off] | ((uint32_t)(buf[off + 1] & 0x0fu) << 8);
		d2 = (uint32_t)(buf[off + 1] >> 4) | ((uint32_t)buf[off + 2] << 4);
		off += 3;
		if(d1 < _Q)
			f[n++] = (int16_t)d1;
		if(n < _N && d2 < _Q)
			f[n++] = (int16_t)d2;
	}
	memset(&c, 0, sizeof(c));
	memset(buf, 0, sizeof(buf));
}

static void _gen_a(struct _mlkem_ws *ws, const uint8_t rho[32]) {
	int i, j;

	for(i = 0; i < _K; i++)
		for(j = 0; j < _K; j++)
			_sample(_a[i][j], rho, (uint8_t)j, (uint8_t)i);
}

#if !defined(MP_CRYPTO_SCA) || !_MLKEM_ENCAPS_ON
/** transpose is a public flag: 0 is A, 1 is A transposed. */
static void _matvec(struct _mlkem_ws *ws, int16_t out[][_N], const int16_t vec[][_N], int transpose) {
	int i, j, n;

	for(i = 0; i < _K; i++) {
		for(n = 0; n < _N; n++)
			out[i][n] = 0;
		for(j = 0; j < _K; j++) {
			if(transpose)
				_basemul(_tmp, _a[j][i], vec[j]);
			else
				_basemul(_tmp, _a[i][j], vec[j]);
			for(n = 0; n < _N; n++)
				out[i][n] = _add(out[i][n], _tmp[n]);
		}
	}
}

static void _from_msg(int16_t f[_N], const uint8_t m[32]) {
	int i;

	for(i = 0; i < _N; i++) {
		int bit = (m[i >> 3] >> (i & 7)) & 1;

		f[i] = _decompress((int16_t)bit, 1);
	}
}

#ifndef MP_CRYPTO_SCA
static void _to_msg(uint8_t m[32], const int16_t f[_N]) {
	int i;

	memset(m, 0, 32);
	for(i = 0; i < _N; i++) {
		int bit = _compress(f[i], 1);

		m[i >> 3] |= (uint8_t)(bit << (i & 7));
	}
}
#endif

#endif

static void _wipe(struct _mlkem_ws *ws) {
	mp_crypto_wipe(_a, sizeof(_a));
	mp_crypto_wipe(_s, sizeof(_s));
	mp_crypto_wipe(_e, sizeof(_e));
	mp_crypto_wipe(_t, sizeof(_t));
	mp_crypto_wipe(_u, sizeof(_u));
	mp_crypto_wipe(_v, sizeof(_v));
	mp_crypto_wipe(_tmp, sizeof(_tmp));
	mp_crypto_wipe(_ct2, sizeof(_ct2));
	mp_crypto_wipe(_jin, sizeof(_jin));
#ifdef MP_CRYPTO_SCA
	mp_crypto_wipe(_prf0, sizeof(_prf0));
	mp_crypto_wipe(_prf1, sizeof(_prf1));
	mp_crypto_wipe(_m0, sizeof(_m0));
	mp_crypto_wipe(_m1, sizeof(_m1));
	mp_crypto_wipe(_g0, sizeof(_g0));
	mp_crypto_wipe(_g1, sizeof(_g1));
	mp_crypto_wipe(_kb0, sizeof(_kb0));
	mp_crypto_wipe(_kb1, sizeof(_kb1));
	mp_crypto_wipe(_dk2, sizeof(_dk2));
	mp_crypto_wipe(_hold, sizeof(_hold));
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_wipe(_perm, sizeof(_perm));
#endif
	mp_crypto_wipe(&_kec, sizeof(_kec));
#endif
}

#if !defined(MP_CRYPTO_SCA) || !_MLKEM_ENCAPS_ON
static void _encrypt(struct _mlkem_ws *ws, uint8_t *ct, const void *ek_in, const void *m_in, const uint8_t r[32]) {
	const uint8_t *ek = ek_in;
	const uint8_t *m = m_in;
	uint8_t prf[192];
	uint8_t nonce = 0;
	int i, n;
	unsigned off;

	_gen_a(ws, ek + _K * MP_CRYPTO_MLKEM_POLY12);
	for(i = 0; i < _K; i++) {
		_prf(prf, 64 * _ETA1, r, nonce++);
		_cbd(_s[i], prf, _ETA1);
		_ntt(_s[i]);
	}
	for(i = 0; i < _K; i++) {
		_prf(prf, 64 * _ETA2, r, nonce++);
		_cbd(_e[i], prf, _ETA2);
	}
	_prf(prf, 64 * _ETA2, r, nonce);
	_cbd(_v, prf, _ETA2);
	_matvec(ws, _u, _s, 1);
	for(i = 0; i < _K; i++) {
		_invntt(_u[i]);
		for(n = 0; n < _N; n++)
			_u[i][n] = _add(_u[i][n], _e[i][n]);
	}
	off = 0;
	for(i = 0; i < _K; i++) {
		_decode(_t[i], ek + off, 12, _N);
		off += MP_CRYPTO_MLKEM_POLY12;
	}
	for(n = 0; n < _N; n++)
		_tmp[n] = 0;
	for(i = 0; i < _K; i++) {
		_basemul(_e[0], _t[i], _s[i]);
		for(n = 0; n < _N; n++)
			_tmp[n] = _add(_tmp[n], _e[0][n]);
	}
	_invntt(_tmp);
	_from_msg(_e[0], m);
	for(n = 0; n < _N; n++)
		_v[n] = _add(_add(_tmp[n], _v[n]), _e[0][n]);
	off = 0;
	for(i = 0; i < _K; i++) {
		for(n = 0; n < _N; n++)
			_u[i][n] = _compress(_u[i][n], _DU);
		_encode(ct + off, _u[i], _DU, _N);
		off += _DU * _N / 8;
	}
	for(n = 0; n < _N; n++)
		_v[n] = _compress(_v[n], _DV);
	_encode(ct + off, _v, _DV, _N);
	mp_crypto_wipe(prf, sizeof(prf));
}
#endif

#ifndef MP_CRYPTO_SCA
static void _decrypt(struct _mlkem_ws *ws, uint8_t m[32], const uint8_t *dk, const uint8_t *ct) {
	unsigned off = 0;
	int i, n;

	for(i = 0; i < _K; i++) {
		_decode(_u[i], ct + off, _DU, _N);
		for(n = 0; n < _N; n++)
			_u[i][n] = _decompress(_u[i][n], _DU);
		_ntt(_u[i]);
		off += _DU * _N / 8;
	}
	_decode(_v, ct + off, _DV, _N);
	for(n = 0; n < _N; n++)
		_v[n] = _decompress(_v[n], _DV);
	for(i = 0; i < _K; i++)
		_decode(_s[i], dk + i * MP_CRYPTO_MLKEM_POLY12, 12, _N);
	for(n = 0; n < _N; n++)
		_tmp[n] = 0;
	for(i = 0; i < _K; i++) {
		_basemul(_e[0], _s[i], _u[i]);
		for(n = 0; n < _N; n++)
			_tmp[n] = _add(_tmp[n], _e[0][n]);
	}
	_invntt(_tmp);
	for(n = 0; n < _N; n++)
		_v[n] = _sub(_v[n], _tmp[n]);
	_to_msg(m, _v);
}
#endif

#ifdef MP_CRYPTO_SCA

static mp_bool_t _hash_ok(const uint8_t *dk);

#if (64 * _ETA1) > _PRF_BYTES || (64 * _ETA2) > _PRF_BYTES
	#error ML-KEM masked PRF buffer is short
#endif

/** Uniform in [0, q). The rejection is on fresh mask words only. */
static uint32_t _rand_q(mp_crypto_mask_rng_t *rng) {
	uint32_t w;

	do
		w = mp_crypto_mask_word(rng) & 4095u;
	while(w >= (uint32_t)_Q);
	return(w);
}

/** 1 when every decoded coefficient is in [0, q). The scan itself does not branch on a coefficient. */
static mp_bool_t _s_in_range(struct _mlkem_ws *ws, const uint8_t *s) {
	uint32_t bad = 0;
	int i, n;

	for(i = 0; i < _K; i++) {
		_decode(_s[0], s + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, 12, _N);
		for(n = 0; n < _N; n++)
			bad |= ((uint32_t)_Q - 1u - (uint32_t)_s[0][n]) >> 31;
	}
	return(bad ? NO : YES);
}

/** Standard s_hat and z, already in dk, become two shares. ek and H(ek) stay where they are. */
static void _shares_split(struct _mlkem_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *dk) {
	int i, n;

	for(i = 0; i < _K; i++) {
		_decode(_s[0], dk + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, 12, _N);
		for(n = 0; n < _N; n++) {
			int16_t r = (int16_t)_rand_q(rng);
			int16_t c = _s[0][n];

			_s[0][n] = r;
			_e[0][n] = _sub(c, r);
		}
		_encode(dk + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, _s[0], 12, _N);
		_encode(dk + _S1_OFF + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, _e[0], 12, _N);
	}
	for(n = 0; n < 32; n++) {
		uint8_t r = (uint8_t)mp_crypto_mask_word(rng);
		uint8_t z = dk[_Z_OFF + n];

		dk[_Z_OFF + n] = r;
		dk[_Z1_OFF + n] = (uint8_t)(z ^ r);
	}
}

static void _shares_refresh(struct _mlkem_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *dk) {
	uint8_t rz[32];
	int i, n;

	for(i = 0; i < _K; i++)
		_decode(_s[i], dk + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, 12, _N);
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < _K; i++)
		_decode(_e[i], dk + _S1_OFF + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, 12, _N);
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < _K; i++) {
		for(n = 0; n < _N; n++) {
			int16_t r = (int16_t)_rand_q(rng);

			_t[i][n] = r;
			_s[i][n] = _add(_s[i][n], r);
			MP_CRYPTO_MASK_PROBE((uint32_t)(uint16_t)_s[i][n]);
		}
	}
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < _K; i++) {
		for(n = 0; n < _N; n++)
			_e[i][n] = _sub(_e[i][n], _t[i][n]);
	}
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < _K; i++)
		_encode(dk + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, _s[i], 12, _N);
	mp_crypto_mask_gap(_s, sizeof(_s));
	for(i = 0; i < _K; i++)
		_encode(dk + _S1_OFF + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, _e[i], 12, _N);
	mp_crypto_mask_gap(_e, sizeof(_e));
	mp_crypto_mask_gap(_t, sizeof(_t));
	for(n = 0; n < 32; n++)
		rz[n] = (uint8_t)mp_crypto_mask_word(rng);
	for(n = 0; n < 32; n++) {
		dk[_Z_OFF + n] = (uint8_t)mp_ct_barrier((uint32_t)dk[_Z_OFF + n] ^ rz[n]);
		MP_CRYPTO_MASK_PROBE(dk[_Z_OFF + n]);
	}
	mp_crypto_mask_gap(NULL, 0);
	for(n = 0; n < 32; n++)
		dk[_Z1_OFF + n] = (uint8_t)mp_ct_barrier((uint32_t)dk[_Z1_OFF + n] ^ rz[n]);
	mp_crypto_wipe(rz, sizeof(rz));
}

/**
 * Recombine the shares into a FIPS 203 key. Adding the two s_hat shares, and xoring the two z shares, is the unmasking this export exists to perform.
 */
static void _shares_join(struct _mlkem_ws *ws, uint8_t *out, const uint8_t *dk) {
	int i, n;

	for(i = 0; i < _K; i++) {
		_decode(_s[0], dk + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, 12, _N);
		_decode(_e[0], dk + _S1_OFF + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, 12, _N);
		for(n = 0; n < _N; n++)
			_s[0][n] = _add(_s[0][n], _e[0][n]);
		_encode(out + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, _s[0], 12, _N);
	}
	memcpy(out + _EK_OFF, dk + _EK_OFF, MP_CRYPTO_MLKEM_PUB + 32);
	for(n = 0; n < 32; n++)
		out[_Z_OFF + n] = (uint8_t)(dk[_Z_OFF + n] ^ dk[_Z1_OFF + n]);
}

static mp_ret_t _import_locked(struct _mlkem_ws *ws, const void *in, void *out) {
	if(_s_in_range(ws, in) != YES) {
		_wipe(ws);
		return(FALSE);
	}
	if(mp_crypto_mask_start(&_rng) != TRUE) {
		_wipe(ws);
		return(FALSE);
	}
	memcpy(out, in, MP_CRYPTO_MLKEM_DK);
	_shares_split(ws, &_rng, out);
	mp_crypto_mask_stop(&_rng);
	_wipe(ws);
	return(TRUE);
}

static mp_ret_t _export_locked(struct _mlkem_ws *ws, const void *in, void *out) {
	if(mp_crypto_mask_start(&_rng) != TRUE)
		return(FALSE);
	_shares_join(ws, out, in);
	mp_crypto_mask_stop(&_rng);
	_wipe(ws);
	return(TRUE);
}

/**
 * @brief Standard decapsulation key to masked shares
 *
 * @param[in] in MP_CRYPTO_MLKEM_DK bytes
 * @param[in] inlen Length of in, exactly MP_CRYPTO_MLKEM_DK
 * @param[out] out Masked key
 * @param[in] outsize Bytes available at out, at least MP_CRYPTO_MLKEM_PRIV
 * @return FALSE, and out is not written, when a size is wrong, a pointer is missing, a coefficient of s_hat is not in 0..q-1, or no entropy is available
 */
mp_ret_t mp_crypto_mlkem_priv_import(const void *in, unsigned int inlen, void *out, unsigned int outsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mlkem_ws *ws;
	mp_ret_t ret;

	if(!in || !out || inlen != MP_CRYPTO_MLKEM_DK || outsize < MP_CRYPTO_MLKEM_PRIV)
		return(FALSE);
	key = mp_crypto_pool_take(&_mlkem_pool, &slot);
	ws = &_mlkem_ws[slot];
	_mlkem_hold_enter(slot);
	ret = _import_locked(ws, in, out);
	_mlkem_hold_leave();
	mp_crypto_pool_give(&_mlkem_pool, slot, key);
	return(ret);
}

/**
 * @brief Masked decapsulation key to the FIPS 203 layout
 *
 * @param[in] in MP_CRYPTO_MLKEM_PRIV bytes
 * @param[in] inlen Length of in, exactly MP_CRYPTO_MLKEM_PRIV
 * @param[out] out Standard key
 * @param[in] outsize Bytes available at out, at least MP_CRYPTO_MLKEM_DK
 * @return FALSE, and out is not written, when a size is wrong, a pointer is missing, or no entropy is available
 */
mp_ret_t mp_crypto_mlkem_priv_export(const void *in, unsigned int inlen, void *out, unsigned int outsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mlkem_ws *ws;
	mp_ret_t ret;

	if(!in || !out || inlen != MP_CRYPTO_MLKEM_PRIV || outsize < MP_CRYPTO_MLKEM_DK)
		return(FALSE);
	key = mp_crypto_pool_take(&_mlkem_pool, &slot);
	ws = &_mlkem_ws[slot];
	_mlkem_hold_enter(slot);
	ret = _export_locked(ws, in, out);
	_mlkem_hold_leave();
	mp_crypto_pool_give(&_mlkem_pool, slot, key);
	return(ret);
}

static void _bit_at(uint32_t bit[2], const uint8_t *b0, const uint8_t *b1, unsigned int idx) {
	unsigned int sh = idx & 7u;

	bit[0] = mp_ct_barrier((b0[idx >> 3] >> sh) & 1u);
	mp_crypto_mask_gap(NULL, 0);
	bit[1] = mp_ct_barrier((b1[idx >> 3] >> sh) & 1u);
}

/** First interval of coefficients whose Compress_d equals y. y is a public ciphertext coefficient. */
static void _bin(unsigned int d, unsigned int y, uint32_t *lo, uint32_t *hi) {
	uint32_t two = 1u << d;

	if(y == 0u) {
		*lo = 0;
		*hi = (uint32_t)_HALF >> d;
		return;
	}
	*lo = (y * (uint32_t)_Q - (uint32_t)_HALF + two - 1u) >> d;
	*hi = ((y + 1u) * (uint32_t)_Q - (uint32_t)_HALF - 1u) >> d;
}

/** Coefficients whose quotient wraps to 2^d, which Compress_d maps back to 0. */
static void _bin_wrap(unsigned int d, uint32_t *lo, uint32_t *hi) {
	uint32_t two = 1u << d;

	*lo = (two * (uint32_t)_Q - (uint32_t)_HALF + two - 1u) >> d;
	*hi = (uint32_t)_Q - 1u;
}

static void _bit31(uint32_t bit[2], const uint32_t d[2]) {
	bit[0] = mp_ct_barrier((d[0] >> 31) & 1u);
	mp_crypto_mask_gap(NULL, 0);
	bit[1] = mp_ct_barrier((d[1] >> 31) & 1u);
}

/** Boolean bit, 1 when the Boolean-shared x is in [lo, hi]. lo and hi are public. */
static void _in_range(mp_crypto_mask_rng_t *rng, uint32_t out[2], const uint32_t x[2], uint32_t lo, uint32_t hi) {
	uint32_t pub[2], d[2], ge[2], le[2];

	pub[0] = lo;
	pub[1] = 0;
	mp_crypto_mask_sub(rng, d, x, pub);
	_bit31(ge, d);
	ge[0] ^= 1u;
	pub[0] = hi + 1u;
	pub[1] = 0;
	mp_crypto_mask_sub(rng, d, x, pub);
	_bit31(le, d);
	mp_crypto_mask_and(rng, out, ge, le);
	out[0] &= 1u;
	out[1] &= 1u;
	mp_crypto_wipe(pub, sizeof(pub));
	mp_crypto_wipe(d, sizeof(d));
	mp_crypto_wipe(ge, sizeof(ge));
	mp_crypto_wipe(le, sizeof(le));
}

static void _and_pub(mp_crypto_mask_rng_t *rng, uint32_t z[2], const uint32_t x[2], uint32_t bit) {
	uint32_t p[2];

	p[0] = bit & 1u;
	p[1] = 0;
	mp_crypto_mask_and(rng, z, x, p);
	z[0] &= 1u;
	z[1] &= 1u;
	mp_crypto_wipe(p, sizeof(p));
}

static void _or_bit(mp_crypto_mask_rng_t *rng, uint32_t acc[2], const uint32_t bit[2]) {
	uint32_t na[2], nb[2], z[2];

	na[0] = acc[0] ^ 1u;
	na[1] = acc[1];
	nb[0] = bit[0] ^ 1u;
	nb[1] = bit[1];
	mp_crypto_mask_and(rng, z, na, nb);
	acc[0] = (z[0] ^ 1u) & 1u;
	acc[1] = z[1] & 1u;
	mp_crypto_wipe(na, sizeof(na));
	mp_crypto_wipe(nb, sizeof(nb));
	mp_crypto_wipe(z, sizeof(z));
}

/** 1 when Compress_d of the Boolean-shared coefficient equals the public value y. */
static void _compress_eq(mp_crypto_mask_rng_t *rng, uint32_t eq[2], const uint32_t x[2], unsigned int d, unsigned int y) {
	uint32_t lo, hi, a[2], b[2];

	_bin(d, y, &lo, &hi);
	_in_range(rng, a, x, lo, hi);
	_bin_wrap(d, &lo, &hi);
	_in_range(rng, b, x, lo, hi);
	_and_pub(rng, b, b, y == 0u ? 1u : 0u);
	_or_bit(rng, a, b);
	eq[0] = a[0];
	eq[1] = a[1];
	mp_crypto_wipe(a, sizeof(a));
	mp_crypto_wipe(b, sizeof(b));
}

static void _perm_new(struct _mlkem_ws *ws, mp_crypto_mask_rng_t *rng) {
	(void)ws;
#if MP_CRYPTO_SCA_SHUFFLE
	mp_crypto_mask_shuffle(rng, _perm, (unsigned int)_N);
#else
	(void)rng;
#endif
}

static unsigned int _perm_at(struct _mlkem_ws *ws, unsigned int i) {
	(void)ws;
#if MP_CRYPTO_SCA_SHUFFLE
	return(_perm[i]);
#else
	return(i);
#endif
}

static void _prf_m(struct _mlkem_ws *ws, mp_crypto_mask_rng_t *rng, uint8_t *o0, uint8_t *o1, unsigned int len, const uint8_t *r0, const uint8_t *r1, uint8_t nonce) {
	uint8_t nb = nonce;

	mp_crypto_mask_keccak_init(&_kec, 136, 0x1F);
	mp_crypto_mask_keccak_absorb(&_kec, rng, r0, r1, 32);
	mp_crypto_mask_keccak_absorb(&_kec, rng, &nb, NULL, 1);
	mp_crypto_mask_keccak_squeeze(&_kec, rng, o0, o1, len);
	mp_crypto_mask_keccak_wipe(&_kec);
	nb = 0;
}

static void _cbd_m(struct _mlkem_ws *ws, mp_crypto_mask_rng_t *rng, int16_t *f0, int16_t *f1, const uint8_t *b0, const uint8_t *b1, int eta) {
	unsigned int step;
	int i, j;

	_perm_new(ws, rng);
	for(step = 0; step < (unsigned int)_N; step++) {
		uint32_t x[2], y[2], bit[2];

		i = (int)_perm_at(ws, step);
		x[0] = 0;
		x[1] = 0;
		y[0] = 0;
		y[1] = 0;
		for(j = 0; j < eta; j++) {
			unsigned int ix = (unsigned int)(2 * i * eta + j);

			_bit_at(bit, b0, b1, ix);
			mp_crypto_mask_add(rng, x, x, bit);
			_bit_at(bit, b0, b1, ix + (unsigned int)eta);
			mp_crypto_mask_add(rng, y, y, bit);
		}
		mp_crypto_mask_b2a_q(rng, x, (uint32_t)_Q);
		mp_crypto_mask_b2a_q(rng, y, (uint32_t)_Q);
		f0[i] = _sub((int16_t)x[0], (int16_t)y[0]);
		MP_CRYPTO_MASK_PROBE((uint32_t)(uint16_t)f0[i]);
		mp_crypto_mask_gap(NULL, 0);
		_hold[0][i] = (int16_t)mp_ct_barrier(x[1]);
		_hold[1][i] = (int16_t)mp_ct_barrier(y[1]);
		mp_crypto_wipe(x, sizeof(x));
		mp_crypto_wipe(y, sizeof(y));
		mp_crypto_wipe(bit, sizeof(bit));
	}
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < _N; i++)
		f1[i] = _sub(_hold[0][i], _hold[1][i]);
	mp_crypto_mask_gap(_hold, sizeof(_hold));
}

/** w = v - INTT(s^T NTT(u)) on arithmetic shares, then Compress_1 into Boolean message shares. */
static void _open_m(struct _mlkem_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *dk, const uint8_t *ct) {
	unsigned int off = 0;
	uint32_t lo, hi;
	int i, n, pass;

	for(i = 0; i < _K; i++) {
		_decode(_u[i], ct + off, _DU, _N);
		for(n = 0; n < _N; n++)
			_u[i][n] = _decompress(_u[i][n], _DU);
		_ntt(_u[i]);
		off += _DU * _N / 8;
	}
	_decode(_v, ct + off, _DV, _N);
	for(n = 0; n < _N; n++)
		_v[n] = _decompress(_v[n], _DV);
	for(pass = 0; pass < 2; pass++) {
		const uint8_t *sp = dk + (pass ? _S1_OFF : 0);
		int16_t *w = pass ? _t[1] : _t[0];

		if(pass) {
			mp_crypto_mask_gap(_tmp, sizeof(_tmp));
			mp_crypto_mask_gap(_e[0], sizeof(_e[0]));
			mp_crypto_mask_gap(_s, sizeof(_s));
		}
		for(i = 0; i < _K; i++)
			_decode(_s[i], sp + (unsigned)i * MP_CRYPTO_MLKEM_POLY12, 12, _N);
		for(n = 0; n < _N; n++)
			_tmp[n] = 0;
		for(i = 0; i < _K; i++) {
			_basemul(_e[0], _s[i], _u[i]);
			for(n = 0; n < _N; n++)
				_tmp[n] = _add(_tmp[n], _e[0][n]);
		}
		_invntt(_tmp);
		for(n = 0; n < _N; n++) {
			/* v is public and sits on share 0 only, so the shares add up to v - t. */
			int16_t pub = pass ? (int16_t)0 : _v[n];

			w[n] = _sub(pub, _tmp[n]);
			MP_CRYPTO_MASK_PROBE((uint32_t)(uint16_t)w[n]);
		}
	}
	_bin(1, 1, &lo, &hi);
	memset(_m0, 0, sizeof(_m0));
	memset(_m1, 0, sizeof(_m1));
	_perm_new(ws, rng);
	for(n = 0; n < _N; n++) {
		uint32_t x[2], bit[2];
		unsigned int c = _perm_at(ws, (unsigned int)n);

		x[0] = mp_ct_barrier((uint32_t)(uint16_t)_t[0][c]);
		mp_crypto_mask_gap(NULL, 0);
		x[1] = mp_ct_barrier((uint32_t)(uint16_t)_t[1][c]);
		mp_crypto_mask_a2b_q(rng, x, (uint32_t)_Q);
		MP_CRYPTO_MASK_PROBE(x[0]);
		_in_range(rng, bit, x, lo, hi);
		_m0[c >> 3] |= (uint8_t)(bit[0] << (c & 7));
		mp_crypto_mask_gap(NULL, 0);
		_m1[c >> 3] |= (uint8_t)(bit[1] << (c & 7));
		mp_crypto_wipe(x, sizeof(x));
		mp_crypto_wipe(bit, sizeof(bit));
	}
	for(n = 0; n < 32; n++)
		MP_CRYPTO_MASK_PROBE(_m0[n]);
}

static void _reenc(struct _mlkem_ws *ws, mp_crypto_mask_rng_t *rng, const uint8_t *ek, const uint8_t *r0, const uint8_t *r1) {
	uint8_t nonce = 0;
	int16_t lift = _decompress(1, 1);
	int i, j, n;

	_gen_a(ws, ek + _K * MP_CRYPTO_MLKEM_POLY12);
	for(i = 0; i < _K; i++) {
		memset(_u[i], 0, sizeof(_u[i]));
		memset(_s[i], 0, sizeof(_s[i]));
	}
	memset(_e[0], 0, sizeof(_e[0]));
	memset(_e[1], 0, sizeof(_e[1]));
	for(j = 0; j < _K; j++) {
		_prf_m(ws, rng, _prf0, _prf1, (unsigned)(64 * _ETA1), r0, r1, nonce++);
		_cbd_m(ws, rng, _t[0], _t[1], _prf0, _prf1, _ETA1);
		_ntt(_t[0]);
		mp_crypto_mask_gap(NULL, 0);
		_ntt(_t[1]);
		for(i = 0; i < _K; i++) {
			_basemul(_tmp, _a[j][i], _t[0]);
			for(n = 0; n < _N; n++)
				_u[i][n] = _add(_u[i][n], _tmp[n]);
		}
		_decode(_v, ek + (unsigned)j * MP_CRYPTO_MLKEM_POLY12, 12, _N);
		_basemul(_tmp, _v, _t[0]);
		for(n = 0; n < _N; n++)
			_e[0][n] = _add(_e[0][n], _tmp[n]);
		mp_crypto_mask_gap(_tmp, sizeof(_tmp));
		for(i = 0; i < _K; i++) {
			_basemul(_tmp, _a[j][i], _t[1]);
			for(n = 0; n < _N; n++)
				_s[i][n] = _add(_s[i][n], _tmp[n]);
		}
		_basemul(_tmp, _v, _t[1]);
		for(n = 0; n < _N; n++)
			_e[1][n] = _add(_e[1][n], _tmp[n]);
		mp_crypto_mask_gap(_tmp, sizeof(_tmp));
	}
	for(i = 0; i < _K; i++) {
		_prf_m(ws, rng, _prf0, _prf1, (unsigned)(64 * _ETA2), r0, r1, nonce++);
		_cbd_m(ws, rng, _t[0], _t[1], _prf0, _prf1, _ETA2);
		_invntt(_u[i]);
		for(n = 0; n < _N; n++)
			_u[i][n] = _add(_u[i][n], _t[0][n]);
		mp_crypto_mask_gap(NULL, 0);
		_invntt(_s[i]);
		for(n = 0; n < _N; n++)
			_s[i][n] = _add(_s[i][n], _t[1][n]);
	}
	_prf_m(ws, rng, _prf0, _prf1, (unsigned)(64 * _ETA2), r0, r1, nonce);
	_cbd_m(ws, rng, _t[0], _t[1], _prf0, _prf1, _ETA2);
	_invntt(_e[0]);
	for(n = 0; n < _N; n++)
		_e[0][n] = _add(_e[0][n], _t[0][n]);
	mp_crypto_mask_gap(NULL, 0);
	_invntt(_e[1]);
	for(n = 0; n < _N; n++)
		_e[1][n] = _add(_e[1][n], _t[1][n]);
	_perm_new(ws, rng);
	for(n = 0; n < _N; n++) {
		uint32_t bit[2];
		unsigned int c = _perm_at(ws, (unsigned int)n);

		_bit_at(bit, _m0, _m1, c);
		mp_crypto_mask_b2a_q(rng, bit, (uint32_t)_Q);
		_e[0][c] = _add(_e[0][c], _mul((int16_t)mp_ct_barrier(bit[0]), lift));
		mp_crypto_mask_gap(NULL, 0);
		_v[c] = (int16_t)mp_ct_barrier(bit[1]);
		mp_crypto_wipe(bit, sizeof(bit));
	}
	mp_crypto_mask_gap(NULL, 0);
	for(n = 0; n < _N; n++)
		_e[1][n] = _add(_e[1][n], _mul(_v[n], lift));
	nonce = 0;
}

/** OR of per-coefficient compression mismatches. A zero word means the ciphertext matches. */
static void _ct_eq(struct _mlkem_ws *ws, mp_crypto_mask_rng_t *rng, uint32_t mis[2], const int16_t *a0, const int16_t *a1, const uint8_t *bytes, int d) {
	int n;

	_decode(_v, bytes, d, _N);
	_perm_new(ws, rng);
	for(n = 0; n < _N; n++) {
		uint32_t x[2], eq[2];
		unsigned int c = _perm_at(ws, (unsigned int)n);

		x[0] = mp_ct_barrier((uint32_t)(uint16_t)a0[c]);
		mp_crypto_mask_gap(NULL, 0);
		x[1] = mp_ct_barrier((uint32_t)(uint16_t)a1[c]);
		mp_crypto_mask_a2b_q(rng, x, (uint32_t)_Q);
		MP_CRYPTO_MASK_PROBE(x[0]);
		_compress_eq(rng, eq, x, (unsigned int)d, (unsigned int)_v[c]);
		eq[0] ^= 1u;
		_or_bit(rng, mis, eq);
		mp_crypto_wipe(x, sizeof(x));
		mp_crypto_wipe(eq, sizeof(eq));
	}
}

/** All-ones when the Boolean word is not 0. Same reduction as mp_crypto_mask_is_zero, stopped before the shares are xored. */
static void _nz_mask(mp_crypto_mask_rng_t *rng, uint32_t m[2], const uint32_t x[2]) {
	uint32_t y[2], t[2], b[2], z[2];
	unsigned int sh;

	y[0] = ~x[0];
	mp_crypto_mask_gap(NULL, 0);
	y[1] = x[1];
	for(sh = 16; sh; sh >>= 1) {
		t[0] = y[0] >> sh;
		mp_crypto_mask_gap(NULL, 0);
		t[1] = y[1] >> sh;
		mp_crypto_mask_and(rng, y, y, t);
	}
	b[0] = (y[0] & 1u) ^ 1u;
	mp_crypto_mask_gap(NULL, 0);
	b[1] = y[1] & 1u;
	mp_crypto_mask_refresh(rng, b);
	z[0] = 0;
	z[1] = 0;
	mp_crypto_mask_sub(rng, m, z, b);
	mp_crypto_wipe(y, sizeof(y));
	mp_crypto_wipe(t, sizeof(t));
	mp_crypto_wipe(b, sizeof(b));
	mp_crypto_wipe(z, sizeof(z));
}

/** k = k' ^ (m & (k' ^ z)). m is a Boolean mask, all ones or all zeros. */
static void _fo_select(struct _mlkem_ws *ws, mp_crypto_mask_rng_t *rng, const uint32_t m[2]) {
	uint8_t d0[32], d1[32];
	int i;

	for(i = 0; i < 32; i++)
		d0[i] = (uint8_t)mp_ct_barrier((uint32_t)_g0[i] ^ _kb0[i]);
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < 32; i++)
		d1[i] = (uint8_t)mp_ct_barrier((uint32_t)_g1[i] ^ _kb1[i]);
	mp_crypto_mask_gap(NULL, 0);
	for(i = 0; i < 32; i++) {
		uint32_t d[2], a[2];

		d[0] = d0[i];
		mp_crypto_mask_gap(NULL, 0);
		d[1] = d1[i];
		mp_crypto_mask_and(rng, a, d, m);
		_g0[i] = (uint8_t)mp_ct_barrier((uint32_t)_g0[i] ^ a[0]);
		mp_crypto_mask_gap(NULL, 0);
		_g1[i] = (uint8_t)mp_ct_barrier((uint32_t)_g1[i] ^ a[1]);
		MP_CRYPTO_MASK_PROBE(_g0[i]);
		mp_crypto_wipe(d, sizeof(d));
		mp_crypto_wipe(a, sizeof(a));
	}
	mp_crypto_wipe(d0, sizeof(d0));
	mp_crypto_wipe(d1, sizeof(d1));
}

static mp_bool_t _decaps_sca(struct _mlkem_ws *ws, const void *in, void *out, const void *ct, unsigned int ctlen, uint8_t *ss) {
	const uint8_t *dk = in;
	const uint8_t *c = ct;
	const uint8_t *ek;
	uint32_t mis[2];
	unsigned int off;
	int i;

	if(!in || !out || !ct || !ss || ctlen != MP_CRYPTO_MLKEM_CT)
		return(NO);
	if(_hash_ok(dk) != YES)
		return(NO);
	if(mp_crypto_mask_start(&_rng) != TRUE)
		return(NO);
	memcpy(_dk2, dk, sizeof(_dk2));
	_shares_refresh(ws, &_rng, _dk2);
	ek = _dk2 + _EK_OFF;
	/* J uses z and does not depend on the message, so it runs before the re-encryption. */
	mp_crypto_mask_keccak_init(&_kec, 136, 0x1F);
	mp_crypto_mask_keccak_absorb(&_kec, &_rng, _dk2 + _Z_OFF, _dk2 + _Z1_OFF, 32);
	mp_crypto_mask_keccak_absorb(&_kec, &_rng, c, NULL, MP_CRYPTO_MLKEM_CT);
	mp_crypto_mask_keccak_squeeze(&_kec, &_rng, _kb0, _kb1, 32);
	mp_crypto_mask_keccak_wipe(&_kec);
	MP_CRYPTO_MASK_PROBE(_kb0[0]);
	_open_m(ws, &_rng, _dk2, c);
	mp_crypto_mask_keccak_init(&_kec, 72, 0x06);
	mp_crypto_mask_keccak_absorb(&_kec, &_rng, _m0, _m1, 32);
	mp_crypto_mask_keccak_absorb(&_kec, &_rng, _dk2 + _H_OFF, NULL, 32);
	mp_crypto_mask_keccak_squeeze(&_kec, &_rng, _g0, _g1, 64);
	mp_crypto_mask_keccak_wipe(&_kec);
	MP_CRYPTO_MASK_PROBE(_g0[0]);
	_reenc(ws, &_rng, ek, _g0 + 32, _g1 + 32);
	mis[0] = 0;
	mis[1] = 0;
	off = 0;
	for(i = 0; i < _K; i++) {
		_ct_eq(ws, &_rng, mis, _u[i], _s[i], c + off, _DU);
		off += _DU * _N / 8;
	}
	_ct_eq(ws, &_rng, mis, _e[0], _e[1], c + off, _DV);
	/* The equality bit stays shared. Only the bytes handed back are opened. */
	{
		uint32_t sel[2];

		_nz_mask(&_rng, sel, mis);
		_fo_select(ws, &_rng, sel);
		mp_crypto_wipe(sel, sizeof(sel));
		for(i = 0; i < 32; i++)
			ss[i] = (uint8_t)(mp_ct_barrier(_g0[i]) ^ mp_ct_barrier(_g1[i]));
	}
	memcpy(out, _dk2, sizeof(_dk2));
	mp_crypto_wipe(mis, sizeof(mis));
	mp_crypto_mask_stop(&_rng);
	_wipe(ws);
	return(YES);
}

/** Boolean split. b[i] = in[i] ^ a[i], a[i] fresh. in may not alias a or b. */
static void _bool_split(mp_crypto_mask_rng_t *rng, uint8_t *a, uint8_t *b, const uint8_t *in, unsigned int n) {
	unsigned int i;

	for(i = 0; i < n; i++) {
		uint8_t r = (uint8_t)mp_crypto_mask_word(rng);

		a[i] = r;
		b[i] = (uint8_t)(in[i] ^ r);
	}
}

/**
 * Masked key generation. s is encoded from each share after its NTT and is
 * not added back together. rho is public, so the rejection sampler may branch
 * once the shares have been opened.
 */
static mp_ret_t _keypair_sca(struct _mlkem_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
	const uint8_t *d = seed;
	uint8_t *ek = pub;
	uint8_t *dk = priv;
	uint8_t rho[32];
	uint8_t kb;
	uint8_t nonce = 0;
	unsigned int off;
	int i, j, n;

	if(!seed || !priv || !pub || seedlen != MP_CRYPTO_MLKEM_SEED)
		return(FALSE);
	if(mp_crypto_mask_start(&_rng) != TRUE)
		return(FALSE);
	_bool_split(&_rng, dk + _Z_OFF, dk + _Z1_OFF, d + 32, 32);
	_bool_split(&_rng, _m0, _m1, d, 32);
	kb = (uint8_t)_K;
	mp_crypto_mask_keccak_init(&_kec, 72, 0x06);
	mp_crypto_mask_keccak_absorb(&_kec, &_rng, _m0, _m1, 32);
	mp_crypto_mask_keccak_absorb(&_kec, &_rng, &kb, NULL, 1);
	mp_crypto_mask_keccak_squeeze(&_kec, &_rng, _g0, _g1, 64);
	mp_crypto_mask_keccak_wipe(&_kec);
	for(n = 0; n < 32; n++)
		rho[n] = (uint8_t)(mp_ct_barrier(_g0[n]) ^ mp_ct_barrier(_g1[n]));
	mp_ct_public_mem(rho, sizeof(rho));
	_gen_a(ws, rho);
	for(i = 0; i < _K; i++) {
		memset(_u[i], 0, sizeof(_u[i]));
		memset(_e[i], 0, sizeof(_e[i]));
	}
	for(j = 0; j < _K; j++) {
		_prf_m(ws, &_rng, _prf0, _prf1, (unsigned)(64 * _ETA1), _g0 + 32, _g1 + 32, nonce++);
		_cbd_m(ws, &_rng, _t[0], _t[1], _prf0, _prf1, _ETA1);
		_ntt(_t[0]);
		mp_crypto_mask_gap(NULL, 0);
		_ntt(_t[1]);
		_encode(dk + (unsigned)j * MP_CRYPTO_MLKEM_POLY12, _t[0], 12, _N);
		_encode(dk + _S1_OFF + (unsigned)j * MP_CRYPTO_MLKEM_POLY12, _t[1], 12, _N);
		for(i = 0; i < _K; i++) {
			_basemul(_tmp, _a[i][j], _t[0]);
			for(n = 0; n < _N; n++)
				_u[i][n] = _add(_u[i][n], _tmp[n]);
		}
		mp_crypto_mask_gap(_tmp, sizeof(_tmp));
		for(i = 0; i < _K; i++) {
			_basemul(_tmp, _a[i][j], _t[1]);
			for(n = 0; n < _N; n++)
				_e[i][n] = _add(_e[i][n], _tmp[n]);
		}
		mp_crypto_mask_gap(_tmp, sizeof(_tmp));
	}
	for(i = 0; i < _K; i++) {
		_prf_m(ws, &_rng, _prf0, _prf1, (unsigned)(64 * _ETA1), _g0 + 32, _g1 + 32, nonce++);
		_cbd_m(ws, &_rng, _t[0], _t[1], _prf0, _prf1, _ETA1);
		_ntt(_t[0]);
		mp_crypto_mask_gap(NULL, 0);
		_ntt(_t[1]);
		for(n = 0; n < _N; n++)
			_u[i][n] = _add(_u[i][n], _t[0][n]);
		mp_crypto_mask_gap(NULL, 0);
		for(n = 0; n < _N; n++)
			_e[i][n] = _add(_e[i][n], _t[1][n]);
	}
	off = 0;
	for(i = 0; i < _K; i++) {
		for(n = 0; n < _N; n++)
			_t[0][n] = _add(_u[i][n], _e[i][n]);
		mp_ct_public_mem(_t[0], sizeof(_t[0]));
		_encode(ek + off, _t[0], 12, _N);
		off += MP_CRYPTO_MLKEM_POLY12;
	}
	memcpy(ek + off, rho, 32);
	mp_ct_public_mem(ek, MP_CRYPTO_MLKEM_PUB);
	memcpy(dk + _EK_OFF, ek, MP_CRYPTO_MLKEM_PUB);
	mp_crypto_sha3_256(ek, MP_CRYPTO_MLKEM_PUB, dk + _H_OFF);
	mp_ct_public_mem(dk + _H_OFF, 32);
	mp_crypto_wipe(rho, sizeof(rho));
	mp_crypto_mask_stop(&_rng);
	_wipe(ws);
	return(TRUE);
}

#if _MLKEM_ENCAPS_ON

static mp_bool_t _ek_ok(const uint8_t *ek);

/** Open the re-encryption shares into a ciphertext. The sum is public. */
static void _open_ct(struct _mlkem_ws *ws, uint8_t *ct) {
	unsigned int off = 0;
	int i, n;

	for(i = 0; i < _K; i++) {
		for(n = 0; n < _N; n++)
			_t[0][n] = _add(_u[i][n], _s[i][n]);
		mp_ct_public_mem(_t[0], sizeof(_t[0]));
		for(n = 0; n < _N; n++)
			_t[0][n] = _compress(_t[0][n], _DU);
		_encode(ct + off, _t[0], _DU, _N);
		off += _DU * _N / 8;
	}
	for(n = 0; n < _N; n++)
		_t[0][n] = _add(_e[0][n], _e[1][n]);
	mp_ct_public_mem(_t[0], sizeof(_t[0]));
	for(n = 0; n < _N; n++)
		_t[0][n] = _compress(_t[0][n], _DV);
	_encode(ct + off, _t[0], _DV, _N);
}

/** _m0 and _m1 already hold the Boolean shares of m. The generator is running. */
static unsigned int _encaps_from_shares(struct _mlkem_ws *ws, const void *pub, uint8_t *ss, uint8_t *ct) {
	uint8_t h[32];
	int i;

	mp_crypto_sha3_256(pub, MP_CRYPTO_MLKEM_PUB, h);
	mp_crypto_mask_keccak_init(&_kec, 72, 0x06);
	mp_crypto_mask_keccak_absorb(&_kec, &_rng, _m0, _m1, 32);
	mp_crypto_mask_keccak_absorb(&_kec, &_rng, h, NULL, 32);
	mp_crypto_mask_keccak_squeeze(&_kec, &_rng, _g0, _g1, 64);
	mp_crypto_mask_keccak_wipe(&_kec);
	_reenc(ws, &_rng, pub, _g0 + 32, _g1 + 32);
	_open_ct(ws, ct);
	mp_ct_public_mem(ct, MP_CRYPTO_MLKEM_CT);
	for(i = 0; i < 32; i++)
		ss[i] = (uint8_t)(mp_ct_barrier(_g0[i]) ^ mp_ct_barrier(_g1[i]));
	mp_crypto_wipe(h, sizeof(h));
	mp_crypto_mask_stop(&_rng);
	_wipe(ws);
	return(MP_CRYPTO_MLKEM_CT);
}

static unsigned int _encaps_sca(struct _mlkem_ws *ws, const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
	if(!pub || !coins || !ss || !ct || coinslen != MP_CRYPTO_MLKEM_COINS)
		return(0);
	if(_ek_ok(pub) != YES)
		return(0);
	if(mp_crypto_mask_start(&_rng) != TRUE)
		return(0);
	_bool_split(&_rng, _m0, _m1, coins, 32);
	return(_encaps_from_shares(ws, pub, ss, ct));
}

static unsigned int _encaps_rng_sca(struct _mlkem_ws *ws, const void *pub, uint8_t *ss, uint8_t *ct) {
	if(!pub || !ss || !ct)
		return(0);
	if(_ek_ok(pub) != YES)
		return(0);
	if(mp_crypto_mask_start(&_rng) != TRUE)
		return(0);
#ifndef SUPPORT_COMMON_CRYPTO_RNG
	mp_crypto_mask_stop(&_rng);
	_wipe(ws);
	return(0);
#else
	if(mp_crypto_rng_bytes(_m0, MP_CRYPTO_MLKEM_COINS) != TRUE) {
		mp_crypto_mask_stop(&_rng);
		_wipe(ws);
		return(0);
	}
	mp_crypto_mask_fill(&_rng, _m1, MP_CRYPTO_MLKEM_COINS);
	return(_encaps_from_shares(ws, pub, ss, ct));
#endif
}

#endif

#endif

static mp_ret_t _mlkem_keypair_locked(struct _mlkem_ws *ws, const void *seed, unsigned int seedlen, void *priv, void *pub) {
#ifdef MP_CRYPTO_SCA
	return(_keypair_sca(ws, seed, seedlen, priv, pub));
#else
	const uint8_t *d;
	uint8_t gin[33], gout[64], prf[192];
	uint8_t *ek = pub;
	uint8_t *dk = priv;
	uint8_t nonce = 0;
	unsigned off;
	int i;

	if(!seed || !priv || !pub || seedlen != MP_CRYPTO_MLKEM_SEED)
		return(FALSE);
	d = seed;
	memcpy(gin, d, 32);
	gin[32] = (uint8_t)_K;
	mp_crypto_sha3_512(gin, 33, gout);
	_gen_a(ws, gout);
	for(i = 0; i < _K; i++) {
		_prf(prf, 64 * _ETA1, gout + 32, nonce++);
		_cbd(_s[i], prf, _ETA1);
		_ntt(_s[i]);
	}
	for(i = 0; i < _K; i++) {
		_prf(prf, 64 * _ETA1, gout + 32, nonce++);
		_cbd(_e[i], prf, _ETA1);
		_ntt(_e[i]);
	}
	_matvec(ws, _t, _s, 0);
	for(i = 0; i < _K; i++) {
		int n;

		for(n = 0; n < _N; n++)
			_t[i][n] = _add(_t[i][n], _e[i][n]);
	}
	off = 0;
	for(i = 0; i < _K; i++) {
		_encode(ek + off, _t[i], 12, _N);
		off += MP_CRYPTO_MLKEM_POLY12;
	}
	memcpy(ek + off, gout, 32);
	off = 0;
	for(i = 0; i < _K; i++) {
		_encode(dk + off, _s[i], 12, _N);
		off += MP_CRYPTO_MLKEM_POLY12;
	}
	memcpy(dk + off, ek, MP_CRYPTO_MLKEM_PUB);
	mp_crypto_sha3_256(ek, MP_CRYPTO_MLKEM_PUB, dk + off + MP_CRYPTO_MLKEM_PUB);
	memcpy(dk + _Z_OFF, d + 32, 32);
	mp_crypto_wipe(gin, sizeof(gin));
	mp_crypto_wipe(gout, sizeof(gout));
	mp_crypto_wipe(prf, sizeof(prf));
	_wipe(ws);
	return(TRUE);
#endif
}


/**
 * @brief Build an ML-KEM key pair
 *
 * seed is 64 fresh secret random bytes, d then z. This function does not draw them.
 *
 * @param[in] seed 64 bytes, d then z
 * @param[in] seedlen Length of seed
 * @param[out] priv MP_CRYPTO_MLKEM_PRIV bytes
 * @param[in] privsize Bytes available at priv, at least MP_CRYPTO_MLKEM_PRIV
 * @param[out] pub MP_CRYPTO_MLKEM_PUB bytes
 * @param[in] pubsize Bytes available at pub, at least MP_CRYPTO_MLKEM_PUB
 * @return FALSE when seedlen is not 64 bytes, a pointer is missing, or, with MP_CRYPTO_SCA, no entropy is available. On FALSE, priv and pub are not written.
 */
mp_ret_t mp_crypto_mlkem_keypair(const void *seed, unsigned int seedlen, void *priv, unsigned int privsize, void *pub, unsigned int pubsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mlkem_ws *ws;
	mp_ret_t ret;

	if(privsize < MP_CRYPTO_MLKEM_PRIV || pubsize < MP_CRYPTO_MLKEM_PUB)
		return(FALSE);
	key = mp_crypto_pool_take(&_mlkem_pool, &slot);
	ws = &_mlkem_ws[slot];
	_mlkem_hold_enter(slot);
	ret = _mlkem_keypair_locked(ws, seed, seedlen, priv, pub);
	_mlkem_hold_leave();
	mp_crypto_pool_give(&_mlkem_pool, slot, key);
	return(ret);
}

/** FIPS 203 modulus check. ek is public, so a coefficient that is not in 0..q-1 may return early. */
static mp_bool_t _ek_ok(const uint8_t *ek) {
	unsigned i, n, c0, c1;

	n = (unsigned)_K * MP_CRYPTO_MLKEM_POLY12;
	for(i = 0; i < n; i += 3) {
		c0 = (unsigned)ek[i] | ((unsigned)(ek[i + 1] & 0x0fu) << 8);
		c1 = (unsigned)(ek[i + 1] >> 4) | ((unsigned)ek[i + 2] << 4);
		if(c0 >= _Q || c1 >= _Q)
			return(NO);
	}
	return(YES);
}

static unsigned int _mlkem_encaps_locked(struct _mlkem_ws *ws, const void *pub, const void *coins, unsigned int coinslen, uint8_t *ss, uint8_t *ct) {
#if defined(MP_CRYPTO_SCA) && _MLKEM_ENCAPS_ON
	return(_encaps_sca(ws, pub, coins, coinslen, ss, ct));
#else
	uint8_t gin[64], gout[64];

	if(!pub || !coins || !ss || !ct || coinslen != MP_CRYPTO_MLKEM_COINS)
		return(0);
	if(_ek_ok(pub) != YES)
		return(0);
	mp_crypto_sha3_256(pub, MP_CRYPTO_MLKEM_PUB, gin + 32);
	memcpy(gin, coins, 32);
	mp_crypto_sha3_512(gin, 64, gout);
	_encrypt(ws, ct, pub, coins, gout + 32);
	memcpy(ss, gout, 32);
	mp_crypto_wipe(gin, sizeof(gin));
	mp_crypto_wipe(gout, sizeof(gout));
	_wipe(ws);
	return(MP_CRYPTO_MLKEM_CT);
#endif
}



/**
 * @brief Encapsulate under an ML-KEM public key
 *
 * coins is 32 fresh secret random bytes, the message m. This function does not draw them.
 *
 * @param[in] pub MP_CRYPTO_MLKEM_PUB bytes
 * @param[in] publen Length of pub, exactly MP_CRYPTO_MLKEM_PUB
 * @param[in] coins The 32-byte message m
 * @param[in] coinslen Length of coins
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_MLKEM_SS
 * @param[out] ct Ciphertext
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_MLKEM_CT
 * @return The ciphertext length, or 0 when coinslen is not 32, a pointer is missing, a decoded coefficient of pub is not in 0..q-1, or MP_CRYPTO_SCA_ENCAPS has no entropy. On 0, ss and ct are not written.
 */
unsigned int mp_crypto_mlkem_encaps(const void *pub, unsigned int publen, const void *coins, unsigned int coinslen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mlkem_ws *ws;
	unsigned int ret;

	if(publen != MP_CRYPTO_MLKEM_PUB || sssize < MP_CRYPTO_MLKEM_SS || ctsize < MP_CRYPTO_MLKEM_CT)
		return(0);
	key = mp_crypto_pool_take(&_mlkem_pool, &slot);
	ws = &_mlkem_ws[slot];
	_mlkem_hold_enter(slot);
	ret = _mlkem_encaps_locked(ws, pub, coins, coinslen, ss, ct);
	_mlkem_hold_leave();
	mp_crypto_pool_give(&_mlkem_pool, slot, key);
	return(ret);
}

static unsigned int _mlkem_encaps_rng_locked(struct _mlkem_ws *ws, const void *pub, uint8_t *ss, uint8_t *ct) {
#if defined(MP_CRYPTO_SCA) && _MLKEM_ENCAPS_ON
	return(_encaps_rng_sca(ws, pub, ss, ct));
#else
	if(!pub || !ss || !ct)
		return(0);
	if(_ek_ok(pub) != YES)
		return(0);
#ifndef SUPPORT_COMMON_CRYPTO_RNG
	(void)ws;
	return(0);
#else
	{
		uint8_t m[MP_CRYPTO_MLKEM_COINS];
		unsigned int n;

		if(mp_crypto_rng_bytes(m, sizeof(m)) != TRUE) {
			mp_crypto_wipe(m, sizeof(m));
			return(0);
		}
		n = _mlkem_encaps_locked(ws, pub, m, MP_CRYPTO_MLKEM_COINS, ss, ct);
		mp_crypto_wipe(m, sizeof(m));
		return(n);
	}
#endif
#endif
}

/**
 * @brief Encapsulate under an ML-KEM public key, drawing m
 *
 * With MP_CRYPTO_SCA and MP_CRYPTO_SCA_ENCAPS, share 0 comes from
 * mp_crypto_rng_bytes and share 1 from the mask generator. m is not formed.
 * Otherwise m is drawn with mp_crypto_rng_bytes, passed to the ordinary
 * encapsulation, and wiped.
 *
 * @param[in] pub MP_CRYPTO_MLKEM_PUB bytes
 * @param[in] publen Length of pub, exactly MP_CRYPTO_MLKEM_PUB
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_MLKEM_SS
 * @param[out] ct Ciphertext
 * @param[in] ctsize Bytes available at ct, at least MP_CRYPTO_MLKEM_CT
 * @return The ciphertext length, or 0 when a pointer is missing, a size is wrong, a decoded coefficient of pub is not in 0..q-1, the draw fails, the RNG module is absent, or the masked path has no entropy. On 0, ss and ct are not written.
 */
unsigned int mp_crypto_mlkem_encaps_rng(const void *pub, unsigned int publen, uint8_t *ss, unsigned int sssize, uint8_t *ct, unsigned int ctsize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mlkem_ws *ws;
	unsigned int ret;

	if(publen != MP_CRYPTO_MLKEM_PUB || sssize < MP_CRYPTO_MLKEM_SS || ctsize < MP_CRYPTO_MLKEM_CT)
		return(0);
	key = mp_crypto_pool_take(&_mlkem_pool, &slot);
	ws = &_mlkem_ws[slot];
	_mlkem_hold_enter(slot);
	ret = _mlkem_encaps_rng_locked(ws, pub, ss, ct);
	_mlkem_hold_leave();
	mp_crypto_pool_give(&_mlkem_pool, slot, key);
	return(ret);
}

/** FIPS 203 hash check. ek and the stored hash are public, so a mismatch may return early. */
static mp_bool_t _hash_ok(const uint8_t *dk) {
	const uint8_t *ek = dk + _K * MP_CRYPTO_MLKEM_POLY12;
	const uint8_t *h = dk + _H_OFF;
	uint8_t dig[32];
	mp_bool_t ok;

	mp_crypto_sha3_256(ek, MP_CRYPTO_MLKEM_PUB, dig);
	ok = YES;
	if(mp_ct_memneq(dig, h, 32))
		ok = NO;
	mp_crypto_wipe(dig, sizeof(dig));
	return(ok);
}

static mp_bool_t _mlkem_decaps_locked(struct _mlkem_ws *ws, const void *in, void *out, const void *ct, unsigned int ctlen, uint8_t *ss) {
#ifdef MP_CRYPTO_SCA
	return(_decaps_sca(ws, in, out, ct, ctlen, ss));
#else
	const uint8_t *dk = in;
	const uint8_t *ek;
	const uint8_t *h;
	const uint8_t *z;
	uint8_t m[32], gin[64], gout[64], reject[32];
	uint32_t bad;

	if(!in || !out || !ct || !ss || ctlen != MP_CRYPTO_MLKEM_CT)
		return(NO);
	if(_hash_ok(dk) != YES)
		return(NO);
	ek = dk + _K * MP_CRYPTO_MLKEM_POLY12;
	h = dk + _H_OFF;
	z = dk + _Z_OFF;
	_decrypt(ws, m, dk, ct);
	memcpy(gin, m, 32);
	memcpy(gin + 32, h, 32);
	mp_crypto_sha3_512(gin, 64, gout);
	_encrypt(ws, _ct2, ek, m, gout + 32);
	bad = mp_ct_memneq(ct, _ct2, MP_CRYPTO_MLKEM_CT);
	memcpy(_jin, z, 32);
	memcpy(_jin + 32, ct, MP_CRYPTO_MLKEM_CT);
	mp_crypto_shake256(reject, 32, _jin, 32 + MP_CRYPTO_MLKEM_CT);
	/* The barrier is on the mask. GCC turns a 0 or ~0 it can still see into a branch. */
	{
		uint32_t m = mp_ct_barrier(mp_ct_mask(bad));
		unsigned i;

		for(i = 0; i < 32; i++)
			gout[i] ^= (uint8_t)(m & (gout[i] ^ reject[i]));
	}
	memcpy(ss, gout, 32);
	if(out != in)
		memcpy(out, in, MP_CRYPTO_MLKEM_PRIV);
	mp_crypto_wipe(m, sizeof(m));
	mp_crypto_wipe(gin, sizeof(gin));
	mp_crypto_wipe(gout, sizeof(gout));
	mp_crypto_wipe(reject, sizeof(reject));
	_wipe(ws);
	return(YES);
#endif
}



/**
 * @brief Decapsulate an ML-KEM ciphertext
 *
 * A ciphertext of the right length under a key that passes the hash check always
 * takes the same path. ss is then the shared secret, or the implicit-rejection
 * secret when re-encryption does not reproduce ct.
 *
 * @param[in,out] priv MP_CRYPTO_MLKEM_PRIV bytes. With MP_CRYPTO_SCA the refreshed shares are committed in one pass at the end. A caller persisting the key must persist a copy, not this live buffer, if it needs power-loss safety.
 * @param[in] privlen Length of priv, exactly MP_CRYPTO_MLKEM_PRIV
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_MLKEM_SS
 * @return YES when ctlen is the ciphertext length and the stored H(ek) equals SHA3-256 of the embedded encapsulation key. NO otherwise, and ss is not written. With MP_CRYPTO_SCA, also NO, and the key is left untouched, when no entropy is available.
 */
mp_bool_t mp_crypto_mlkem_decaps(void *priv, unsigned int privlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mlkem_ws *ws;
	mp_bool_t ret;

	if(privlen != MP_CRYPTO_MLKEM_PRIV || sssize < MP_CRYPTO_MLKEM_SS)
		return(NO);
	key = mp_crypto_pool_take(&_mlkem_pool, &slot);
	ws = &_mlkem_ws[slot];
	_mlkem_hold_enter(slot);
	ret = _mlkem_decaps_locked(ws, priv, priv, ct, ctlen, ss);
	_mlkem_hold_leave();
	mp_crypto_pool_give(&_mlkem_pool, slot, key);
	return(ret);
}

/**
 * @brief Decapsulate into a second key buffer
 *
 * priv_out and priv_in are one buffer, or two that do not overlap. One buffer
 * is mp_crypto_mlkem_decaps. Two buffers keep the stored key in priv_in and
 * the refreshed shares in priv_out, so a caller can swap which one it keeps
 * across power loss. Without MP_CRYPTO_SCA, priv_out receives a copy.
 *
 * @param[in] priv_in MP_CRYPTO_MLKEM_PRIV bytes
 * @param[in] privlen Length of priv_in, exactly MP_CRYPTO_MLKEM_PRIV
 * @param[out] priv_out Refreshed key. Not written when the call returns NO
 * @param[in] privoutsize Bytes available at priv_out, at least MP_CRYPTO_MLKEM_PRIV
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_MLKEM_SS
 * @return YES on the same conditions as mp_crypto_mlkem_decaps
 */
mp_bool_t mp_crypto_mlkem_decaps_to(const void *priv_in, unsigned int privlen, void *priv_out, unsigned int privoutsize, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	mp_crypto_lock_t key;
	unsigned int slot;
	struct _mlkem_ws *ws;
	mp_bool_t ret;

	if(privlen != MP_CRYPTO_MLKEM_PRIV || privoutsize < MP_CRYPTO_MLKEM_PRIV || sssize < MP_CRYPTO_MLKEM_SS)
		return(NO);
	key = mp_crypto_pool_take(&_mlkem_pool, &slot);
	ws = &_mlkem_ws[slot];
	_mlkem_hold_enter(slot);
	ret = _mlkem_decaps_locked(ws, priv_in, priv_out, ct, ctlen, ss);
	_mlkem_hold_leave();
	mp_crypto_pool_give(&_mlkem_pool, slot, key);
	return(ret);
}

static mp_bool_t _mlkem_decaps_fuse_locked(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss) {
	static mp_bool_t said;

	if(!ss || (ctlen && !ct))
		return(NO);
#ifdef MP_ARCH_MLKEM
	mp_bool_t ok;

#ifdef SUPPORT_COMMON_CRYPTO_FUSE
	if(mp_crypto_fuse_check(fuse, MP_CRYPTO_FUSE_MLKEM) != YES)
		return(NO);
#endif
	ok = mp_arch_mlkem_decaps_fuse(fuse, wrapped, wrappedlen, ct, ctlen, ss);
	if(ok != YES && !__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED))
		mp_printk("ML-KEM: the accelerator refused the fuse");
	return(ok);
#else
	(void)fuse;
	(void)wrapped;
	(void)wrappedlen;
	if(!__atomic_exchange_n(&said, YES, __ATOMIC_RELAXED))
		mp_printk("ML-KEM: this build has no fuse");
	return(NO);
#endif
}



/**
 * @brief Decapsulate with a fuse slot
 *
 * A series that declares an ML-KEM accelerator provides mp_arch_mlkem_decaps_fuse().
 * wrapped is the blob that arch defines. This function does not burn a fuse.
 *
 * @param[in] fuse Slot of role MP_CRYPTO_FUSE_MLKEM
 * @param[in] wrapped Blob the arch defines
 * @param[in] wrappedlen Byte length of wrapped
 * @param[in] ct Ciphertext
 * @param[in] ctlen Length of ct
 * @param[out] ss 32-byte shared secret
 * @param[in] sssize Bytes available at ss, at least MP_CRYPTO_MLKEM_SS
 * @return YES when the accelerator wrote ss, NO when this series has none
 */
mp_bool_t mp_crypto_mlkem_decaps_fuse(const mp_crypto_fuse_t *fuse, const void *wrapped, unsigned int wrappedlen, const void *ct, unsigned int ctlen, uint8_t *ss, unsigned int sssize) {
	if(sssize < MP_CRYPTO_MLKEM_SS)
		return(NO);
	return(_mlkem_decaps_fuse_locked(fuse, wrapped, wrappedlen, ct, ctlen, ss));
}



#undef _a
#undef _s
#undef _e
#undef _t
#undef _u
#undef _v
#undef _tmp
#undef _ct2
#undef _jin
#undef _rng
#undef _kec
#undef _prf0
#undef _prf1
#undef _m0
#undef _m1
#undef _g0
#undef _g1
#undef _kb0
#undef _kb1
#undef _dk2
#undef _hold
#undef _perm

/**@}*/

#endif
