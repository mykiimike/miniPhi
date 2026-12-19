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

#ifdef SUPPORT_COMMON_CRYPTO_SIGN_MAYO

#include "mayo.h"
#include <crypto/ct.h>
#include <crypto/shake.h>
#include <crypto/lock.h>
#include <string.h>
#ifdef MP_CRYPTO_SCA
#include <crypto/mask.h>
#endif
#if !defined(MP_CRYPTO_MAYO_DETERMINISTIC) && defined(SUPPORT_COMMON_CRYPTO_RNG)
#include <crypto/rng.h>
#endif

/**
@defgroup mpCommonMayo MAYO

@ingroup mpCommon

@brief Oil-and-vinegar signatures with the MAYO whipping map

Round 3 of the MAYO specification (31 August 2026). The build picks one of
MAYO_1, MAYO_2, MAYO_3 and MAYO_5. Signing hashes the message, derives a
salt from the spec's randomizer and the secret seed, and solves the whipped
linear system over GF(16). The solver is oblivious: a secret field element
is never a branch condition or a table index. With MP_CRYPTO_SCA the seed,
the oil space and the whipped maps L_i stay in two Boolean shares from
key generation through the signature. A value is opened only when the
public key or the signature carries it.

@{
*/

#define _V   MP_CRYPTO_MAYO_V
#define _M   MP_CRYPTO_MAYO_M
#define _O   MP_CRYPTO_MAYO_O
#define _K   MP_CRYPTO_MAYO_K
#define _N   MP_CRYPTO_MAYO_N
#define _KO  MP_CRYPTO_MAYO_KO
#define _VB  ((_V + 1u) / 2u)
#define _RB  ((_KO + 1u) / 2u)
#define _OB  ((_V * _O + 1u) / 2u)
#define _P1B ((_M * (_V * (_V + 1u) / 2u)) / 2u)
#define _P2B ((_M * _V * _O) / 2u)
#define _P3B ((_M * (_O * (_O + 1u) / 2u)) / 2u)
#define _LB  ((_N * _M) / 2u)
#define _SH  1
#ifdef MP_CRYPTO_SCA
#undef _SH
#define _SH 2
#endif

#if MP_CRYPTO_MAYO_KO == MP_CRYPTO_MAYO_M
#define _TRIES 8
#else
#define _TRIES 4
#endif

#if MP_CRYPTO_MAYO_SET == 1
static const uint8_t _cred[4] = { 2, 0, 4, 2 };
static const uint8_t _Z[100] = {
	10, 25, 7, 44, 40, 24, 12, 32, 5, 27,
	25, 6, 45, 50, 19, 0, 11, 14, 37, 52,
	7, 45, 51, 16, 42, 30, 53, 8, 21, 4,
	44, 50, 16, 15, 39, 26, 48, 54, 23, 34,
	40, 19, 42, 39, 22, 33, 1, 35, 41, 18,
	24, 0, 30, 26, 33, 13, 46, 17, 2, 47,
	12, 11, 53, 48, 1, 46, 36, 20, 49, 43,
	32, 14, 8, 54, 35, 17, 20, 38, 29, 9,
	5, 37, 21, 23, 41, 2, 49, 29, 3, 31,
	27, 52, 4, 34, 18, 47, 43, 9, 31, 28
};
#elif MP_CRYPTO_MAYO_SET == 2
static const uint8_t _cred[4] = { 8, 0, 2, 8 };
static const uint8_t _Z[25] = {
	11, 13, 3, 4, 6,
	13, 0, 14, 10, 2,
	3, 14, 8, 1, 5,
	4, 10, 1, 12, 9,
	6, 2, 5, 9, 7
};
#elif MP_CRYPTO_MAYO_SET == 3
static const uint8_t _cred[4] = { 8, 0, 1, 7 };
static const uint8_t _Z[121] = {
	35, 13, 39, 32, 4, 7, 40, 14, 43, 62, 64,
	13, 55, 42, 11, 63, 19, 58, 49, 36, 12, 20,
	39, 42, 6, 15, 57, 47, 16, 34, 44, 46, 50,
	32, 11, 15, 18, 5, 21, 28, 10, 51, 24, 31,
	4, 63, 57, 5, 38, 0, 56, 29, 54, 60, 23,
	7, 19, 47, 21, 0, 22, 27, 61, 3, 48, 8,
	40, 58, 16, 28, 56, 27, 37, 45, 30, 1, 17,
	14, 49, 34, 10, 29, 61, 45, 26, 52, 59, 41,
	43, 36, 44, 51, 54, 3, 30, 52, 25, 9, 2,
	62, 12, 46, 24, 60, 48, 1, 59, 9, 53, 65,
	64, 20, 50, 31, 23, 8, 17, 41, 2, 65, 33
};
#else
static const uint8_t _cred[4] = { 4, 0, 8, 1 };
static const uint8_t _Z[144] = {
	62, 30, 52, 53, 24, 0, 25, 12, 71, 20, 57, 32,
	30, 7, 37, 55, 43, 70, 31, 47, 35, 9, 69, 15,
	52, 37, 64, 26, 76, 45, 54, 10, 40, 34, 11, 19,
	53, 55, 26, 61, 16, 60, 5, 18, 42, 17, 8, 75,
	24, 43, 76, 16, 41, 27, 6, 2, 4, 51, 68, 38,
	0, 70, 45, 60, 27, 63, 22, 49, 23, 1, 21, 48,
	25, 31, 54, 5, 6, 22, 14, 29, 44, 65, 77, 72,
	12, 47, 10, 18, 2, 49, 29, 58, 67, 59, 39, 56,
	71, 35, 40, 42, 4, 23, 44, 67, 33, 73, 36, 74,
	20, 9, 34, 17, 51, 1, 65, 59, 73, 28, 46, 3,
	57, 69, 11, 8, 68, 21, 77, 39, 36, 46, 50, 13,
	32, 15, 19, 75, 38, 48, 72, 56, 74, 3, 13, 66
};
#endif

static unsigned _zij(unsigned i, unsigned j) {
	return(_Z[i * _K + j]);
}

/* ---- public AES-128 (seed expansion). The key and the block are public. ---- */

static const uint8_t _sbox[256] = {
	0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
	0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
	0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
	0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
	0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
	0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
	0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
	0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
	0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
	0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
	0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
	0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
	0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
	0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
	0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
	0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16
};

static uint8_t _xtime(uint8_t a) {
	uint8_t m = (uint8_t)(0u - (a >> 7));

	return((uint8_t)((a << 1) ^ (0x1bu & m)));
}

static void _aes128(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
	uint8_t s[16], rk[176];
	unsigned i, j, r;
	uint8_t t, u, v, w;

	mp_ct_public_mem(key, 16);
	mp_ct_public_mem(in, 16);
	memcpy(rk, key, 16);
	for(i = 4; i < 44; i++) {
		t = rk[4 * i - 4];
		u = rk[4 * i - 3];
		v = rk[4 * i - 2];
		w = rk[4 * i - 1];
		if((i & 3u) == 0u) {
			uint8_t rc = 1;
			unsigned k;

			j = u;
			u = v;
			v = w;
			w = t;
			t = j;
			t = _sbox[t];
			u = _sbox[u];
			v = _sbox[v];
			w = _sbox[w];
			for(k = 0; k < (i >> 2) - 1u; k++)
				rc = _xtime(rc);
			t ^= rc;
		}
		rk[4 * i] = (uint8_t)(rk[4 * (i - 4)] ^ t);
		rk[4 * i + 1] = (uint8_t)(rk[4 * (i - 4) + 1] ^ u);
		rk[4 * i + 2] = (uint8_t)(rk[4 * (i - 4) + 2] ^ v);
		rk[4 * i + 3] = (uint8_t)(rk[4 * (i - 4) + 3] ^ w);
	}
	for(i = 0; i < 16; i++)
		s[i] = (uint8_t)(in[i] ^ rk[i]);
	for(r = 1; r <= 10; r++) {
		uint8_t p[16];

		for(i = 0; i < 16; i++)
			p[i] = _sbox[s[i]];
		t = p[1]; p[1] = p[5]; p[5] = p[9]; p[9] = p[13]; p[13] = t;
		t = p[2]; p[2] = p[10]; p[10] = t;
		t = p[6]; p[6] = p[14]; p[14] = t;
		t = p[15]; p[15] = p[11]; p[11] = p[7]; p[7] = p[3]; p[3] = t;
		if(r < 10) {
			for(i = 0; i < 16; i += 4) {
				uint8_t a = p[i], b = p[i + 1], c = p[i + 2], d = p[i + 3];
				uint8_t a2 = _xtime(a), b2 = _xtime(b), c2 = _xtime(c), d2 = _xtime(d);

				s[i] = (uint8_t)(a2 ^ b2 ^ b ^ c ^ d);
				s[i + 1] = (uint8_t)(a ^ b2 ^ c2 ^ c ^ d);
				s[i + 2] = (uint8_t)(a ^ b ^ c2 ^ d2 ^ d);
				s[i + 3] = (uint8_t)(a2 ^ a ^ b ^ c ^ d2);
			}
		} else {
			memcpy(s, p, 16);
		}
		for(i = 0; i < 16; i++)
			s[i] ^= rk[16 * r + i];
	}
	memcpy(out, s, 16);
	mp_crypto_wipe(s, sizeof(s));
	mp_crypto_wipe(rk, sizeof(rk));
}

/* AES-128-CTR(key, iv, len): AES(key, iv XOR counter), counter big-endian from 0. */
static void _aes_ctr(const uint8_t key[16], const uint8_t iv[16], uint8_t *out, unsigned len) {
	uint8_t block[16], stream[16];
	unsigned off = 0, ctr = 0;

	while(off < len) {
		unsigned n, i, v;

		memcpy(block, iv, 16);
		v = ctr;
		i = 16;
		while(i > 0) {
			i--;
			block[i] ^= (uint8_t)v;
			v >>= 8;
		}
		_aes128(key, block, stream);
		n = len - off;
		if(n > 16)
			n = 16;
		for(i = 0; i < n; i++)
			out[off + i] = stream[i];
		off += n;
		ctr++;
	}
	mp_crypto_wipe(stream, sizeof(stream));
	mp_crypto_wipe(block, sizeof(block));
}

/* ---- GF(16). Arithmetic, no secret table. ---- */

static uint8_t _gf_mul(uint8_t a, uint8_t b) {
	uint8_t r = 0;
	unsigned i;

	a &= 15u;
	b &= 15u;
	for(i = 0; i < 4u; i++) {
		uint8_t hi;

		r ^= (uint8_t)(a & (uint8_t)mp_ct_mask(b & 1u));
		hi = (uint8_t)((a >> 3) & 1u);
		a = (uint8_t)((a << 1) & 15u);
		a ^= (uint8_t)((uint8_t)mp_ct_mask(hi) & 3u);
		b = (uint8_t)(b >> 1);
	}
	return(r);
}

static uint8_t _gf_mul_byte(uint8_t p, uint8_t t) {
	uint8_t r = 0;
	unsigned i;

	t &= 15u;
	for(i = 0; i < 4u; i++) {
		uint8_t lo, hi;

		r ^= (uint8_t)(p & (uint8_t)mp_ct_mask(t & 1u));
		lo = (uint8_t)((p >> 3) & 1u);
		hi = (uint8_t)((p >> 7) & 1u);
		p = (uint8_t)((p << 1) & 0xeeu);
		p ^= (uint8_t)((uint8_t)mp_ct_mask(lo) & 0x03u);
		p ^= (uint8_t)((uint8_t)mp_ct_mask(hi) & 0x30u);
		t = (uint8_t)(t >> 1);
	}
	return(r);
}

#ifndef MP_CRYPTO_SCA
static uint8_t _gf_inv(uint8_t a) {
	uint8_t a2, a4, a8;

	a2 = _gf_mul(a, a);
	a4 = _gf_mul(a2, a2);
	a8 = _gf_mul(a4, a4);
	return(_gf_mul(_gf_mul(a8, a4), a2));
}
#endif

#ifdef MP_CRYPTO_SCA
static void _gf_and(mp_crypto_mask_rng_t *rng, uint32_t z[2], uint32_t a0, uint32_t a1, uint32_t b0, uint32_t b1) {
	uint32_t a[2], b[2];

	a[0] = a0 & 1u;
	a[1] = a1 & 1u;
	b[0] = b0 & 1u;
	b[1] = b1 & 1u;
	mp_crypto_mask_and(rng, z, a, b);
	z[0] &= 1u;
	z[1] &= 1u;
}

/* Boolean shares of two nibbles. The product is the GF(16) ANF. */
static void _gf_mul_m(mp_crypto_mask_rng_t *rng, uint8_t z[2], uint8_t a0, uint8_t a1, uint8_t b0, uint8_t b1) {
	uint32_t bit[7][2];
	uint32_t t[2];
	unsigned i;
	uint32_t ab[4][2], bb[4][2];
	uint8_t r0, r1;

	for(i = 0; i < 4u; i++) {
		ab[i][0] = (a0 >> i) & 1u;
		ab[i][1] = (a1 >> i) & 1u;
		bb[i][0] = (b0 >> i) & 1u;
		bb[i][1] = (b1 >> i) & 1u;
	}
	/* c0..c6 in bit[0..6] */
	_gf_and(rng, bit[0], ab[0][0], ab[0][1], bb[0][0], bb[0][1]);
	_gf_and(rng, bit[1], ab[0][0], ab[0][1], bb[1][0], bb[1][1]);
	_gf_and(rng, t, ab[1][0], ab[1][1], bb[0][0], bb[0][1]);
	bit[1][0] ^= t[0];
	bit[1][1] ^= t[1];
	_gf_and(rng, bit[2], ab[0][0], ab[0][1], bb[2][0], bb[2][1]);
	_gf_and(rng, t, ab[1][0], ab[1][1], bb[1][0], bb[1][1]);
	bit[2][0] ^= t[0];
	bit[2][1] ^= t[1];
	_gf_and(rng, t, ab[2][0], ab[2][1], bb[0][0], bb[0][1]);
	bit[2][0] ^= t[0];
	bit[2][1] ^= t[1];
	_gf_and(rng, bit[3], ab[0][0], ab[0][1], bb[3][0], bb[3][1]);
	_gf_and(rng, t, ab[1][0], ab[1][1], bb[2][0], bb[2][1]);
	bit[3][0] ^= t[0];
	bit[3][1] ^= t[1];
	_gf_and(rng, t, ab[2][0], ab[2][1], bb[1][0], bb[1][1]);
	bit[3][0] ^= t[0];
	bit[3][1] ^= t[1];
	_gf_and(rng, t, ab[3][0], ab[3][1], bb[0][0], bb[0][1]);
	bit[3][0] ^= t[0];
	bit[3][1] ^= t[1];
	_gf_and(rng, bit[4], ab[1][0], ab[1][1], bb[3][0], bb[3][1]);
	_gf_and(rng, t, ab[2][0], ab[2][1], bb[2][0], bb[2][1]);
	bit[4][0] ^= t[0];
	bit[4][1] ^= t[1];
	_gf_and(rng, t, ab[3][0], ab[3][1], bb[1][0], bb[1][1]);
	bit[4][0] ^= t[0];
	bit[4][1] ^= t[1];
	_gf_and(rng, bit[5], ab[2][0], ab[2][1], bb[3][0], bb[3][1]);
	_gf_and(rng, t, ab[3][0], ab[3][1], bb[2][0], bb[2][1]);
	bit[5][0] ^= t[0];
	bit[5][1] ^= t[1];
	_gf_and(rng, bit[6], ab[3][0], ab[3][1], bb[3][0], bb[3][1]);
	r0 = (uint8_t)((bit[0][0] ^ bit[4][0]) | ((bit[1][0] ^ bit[4][0] ^ bit[5][0]) << 1) | ((bit[2][0] ^ bit[5][0] ^ bit[6][0]) << 2) | ((bit[3][0] ^ bit[6][0]) << 3));
	r1 = (uint8_t)((bit[0][1] ^ bit[4][1]) | ((bit[1][1] ^ bit[4][1] ^ bit[5][1]) << 1) | ((bit[2][1] ^ bit[5][1] ^ bit[6][1]) << 2) | ((bit[3][1] ^ bit[6][1]) << 3));
	z[0] = r0;
	z[1] = r1;
	mp_crypto_wipe(bit, sizeof(bit));
	mp_crypto_wipe(t, sizeof(t));
}
#endif

static uint8_t _nib(const uint8_t *p, unsigned i) {
	uint8_t b = p[i >> 1];

	return((i & 1u) ? (uint8_t)(b >> 4) : (uint8_t)(b & 15u));
}

static void _setnib(uint8_t *p, unsigned i, uint8_t v) {
	unsigned j = i >> 1;

	v &= 15u;
	if(i & 1u)
		p[j] = (uint8_t)((p[j] & 0x0fu) | (uint8_t)(v << 4));
	else
		p[j] = (uint8_t)((p[j] & 0xf0u) | v);
}

static void _dec_vec(uint8_t *dst, unsigned n, const uint8_t *src) {
	unsigned i;

	for(i = 0; i < n; i++)
		dst[i] = _nib(src, i);
}

static void _enc_vec(uint8_t *dst, const uint8_t *src, unsigned n) {
	unsigned i;

	memset(dst, 0, (n + 1u) / 2u);
	for(i = 0; i < n; i++)
		_setnib(dst, i, src[i]);
}

/* Upper-triangular element (i, j), j >= i, in an n-wide matrix. */
static unsigned _tri(unsigned i, unsigned j, unsigned n) {
	return(((i * ((n << 1) - i + 1u)) >> 1) + (j - i));
}

static const uint8_t *_p1at(const uint8_t *p1, unsigned a, unsigned b) {
	return(p1 + ((_tri(a, b, _V) * _M) >> 1));
}

static const uint8_t *_fullat(const uint8_t *p, unsigned row, unsigned col, unsigned cols) {
	return(p + ((((row * cols) + col) * _M) >> 1));
}

/* Multiply by z^e in GF(16)[z]/(f). e and the degree split are public. */
static void _mul_pow(uint8_t *out, const uint8_t *in, unsigned e) {
	unsigned i, j;

	memset(out, 0, _M);
	if(e == 0u) {
		memcpy(out, in, _M);
		return;
	}
	for(i = 0; i < _M; i++) {
		uint8_t c = (uint8_t)(in[i] & 15u);
		unsigned pos = i + e;

		if(pos < _M) {
			out[pos] ^= c;
		} else {
			unsigned t = pos - _M;

			for(j = 0; j < 4u; j++)
				out[t + j] ^= _gf_mul(c, _cred[j]);
		}
	}
}

static void _xor_pow(uint8_t *y, const uint8_t *u, unsigned e) {
	uint8_t tmp[_M];
	unsigned i;

	_mul_pow(tmp, u, e);
	for(i = 0; i < _M; i++)
		y[i] ^= tmp[i];
	mp_crypto_wipe(tmp, sizeof(tmp));
}

typedef struct {
	uint8_t p1[_P1B];
	uint8_t p2[_P2B];
	uint8_t L[_P2B * _SH];
	uint8_t O[_V * _O * _SH];
	uint8_t p3[_P3B];
	uint8_t vi[_K * _V * _SH];
	uint8_t vi_keep[_K * _V * _SH];
	uint8_t x[_KO * _SH];
	uint8_t x_keep[_KO * _SH];
	uint8_t r[_KO * _SH];
	uint8_t A[_M * _KO * _SH];
	uint8_t y[_M * _SH];
	uint8_t Mm[_K * _M * _O * _SH];
	uint8_t ge[_M * (_KO + 1u) * _SH];
	uint8_t hot[_KO * _M * _SH];
	uint8_t used[_M * _SH];
	uint8_t lam[_M * _N];
	uint8_t W[_V * _O * _SH];
	uint8_t acc[_M * _SH];
	uint8_t u[_M * _SH];
	uint8_t S0[16u + _OB];
	uint8_t S1[16u + _OB];
	uint8_t Vb[_K * _VB + _RB];
	uint8_t Vb1[_K * _VB + _RB];
	uint8_t hash[_M / 2u + 32u];
	uint8_t lbytes[_LB];
	uint8_t seedpk[16];
	uint8_t salt[MP_CRYPTO_MAYO_SALT];
	uint8_t digest[MP_CRYPTO_MAYO_DIGEST];
	uint8_t rnd[MP_CRYPTO_MAYO_SALT];
	uint8_t sk0[MP_CRYPTO_MAYO_SK_SIZE];
	uint8_t sk1[MP_CRYPTO_MAYO_SK_SIZE];
	uint8_t cat[MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT + MP_CRYPTO_MAYO_SK_SIZE + 1u];
	uint8_t sv[_K * _N];
	uint8_t tgt[_M];
} _mayo_work_t;

MP_CRYPTO_POOL(_mayo_pool, MP_CRYPTO_MAYO_SLOTS);
static _mayo_work_t _mayo_work[MP_CRYPTO_MAYO_SLOTS];

static int _span(const uint8_t *a, unsigned na, const uint8_t *b, unsigned nb) {
	if(!a || !b)
		return(1);
	if(a < b + nb && b < a + na)
		return(1);
	return(0);
}

#ifndef MP_CRYPTO_SCA
static uint8_t _sel8(uint8_t bit, uint8_t a, uint8_t b) {
	uint8_t m = (uint8_t)mp_ct_mask(bit);

	return((uint8_t)((a & m) | (b & (uint8_t)~m)));
}
#endif

static void _axpy(uint8_t *u, const uint8_t *p, uint8_t t) {
	unsigned i, k;

	for(i = 0, k = 0; i < (_M / 2u); i++, k += 2u) {
		uint8_t pr = _gf_mul_byte(p[i], t);

		u[k] ^= (uint8_t)(pr & 15u);
		u[k + 1u] ^= (uint8_t)(pr >> 4);
	}
}

static void _put_poly(uint8_t *buf, unsigned elem, unsigned poly, uint8_t val) {
	_setnib(buf, elem * _M + poly, val);
}

#ifndef MP_CRYPTO_SCA
/* Secret seed -> O, P1, P2 and the whipped maps L. P3 is filled when want_p3. */
static void _expand(_mayo_work_t *w, const uint8_t *seed, int want_p3) {
	uint8_t zero[16];
	unsigned r, c, t, poly, i, j;

	memset(zero, 0, sizeof(zero));
	mp_crypto_shake256(w->S0, 16u + _OB, seed, MP_CRYPTO_MAYO_SK_SIZE);
	memcpy(w->seedpk, w->S0, 16);
	mp_ct_public_mem(w->seedpk, 16);
	_dec_vec(w->O, _V * _O, w->S0 + 16);
	/* P1 and P2 are adjacent, one AES-128-CTR stream with a zero IV. */
	_aes_ctr(w->seedpk, zero, w->p1, _P1B + _P2B);

	/* L = (P1 + P1^T) O + P2, packed like P2. Two polynomials per byte. */
	memset(w->L, 0, _P2B);
	for(poly = 0; poly < _M; poly += 2u) {
		for(r = 0; r < _V; r++) {
			for(c = 0; c < _O; c++) {
				const uint8_t *pb = _fullat(w->p2, r, c, _O);
				uint8_t acc0 = (uint8_t)(pb[poly >> 1] & 15u);
				uint8_t acc1 = (uint8_t)(pb[poly >> 1] >> 4);

				for(t = 0; t < _V; t++) {
					const uint8_t *p1b;
					uint8_t byte, oil;

					if(t == r)
						continue;
					p1b = _p1at(w->p1, r < t ? r : t, r < t ? t : r);
					byte = p1b[poly >> 1];
					oil = w->O[t * _O + c];
					acc0 ^= _gf_mul((uint8_t)(byte & 15u), oil);
					acc1 ^= _gf_mul((uint8_t)(byte >> 4), oil);
				}
				_put_poly(w->L, r * _O + c, poly, acc0);
				_put_poly(w->L, r * _O + c, poly + 1u, acc1);
			}
		}
	}

	if(!want_p3) {
		mp_crypto_wipe(zero, sizeof(zero));
		return;
	}
	memset(w->p3, 0, _P3B);
	for(poly = 0; poly < _M; poly++) {
		uint8_t Q[_O * _O];

		for(r = 0; r < _V; r++) {
			for(c = 0; c < _O; c++) {
				uint8_t acc = 0;

				for(t = r; t < _V; t++) {
					uint8_t p = _nib(_p1at(w->p1, r, t), poly);

					acc ^= _gf_mul(p, w->O[t * _O + c]);
				}
				w->W[r * _O + c] = acc;
			}
		}
		for(i = 0; i < _O; i++) {
			for(j = 0; j < _O; j++) {
				uint8_t acc = 0;

				for(t = 0; t < _V; t++) {
					uint8_t p2 = _nib(_fullat(w->p2, t, j, _O), poly);

					acc ^= _gf_mul(w->O[t * _O + i], w->W[t * _O + j]);
					acc ^= _gf_mul(w->O[t * _O + i], p2);
				}
				Q[i * _O + j] = acc;
			}
		}
		for(i = 0; i < _O; i++) {
			_put_poly(w->p3, _tri(i, i, _O), poly, Q[i * _O + i]);
			for(j = i + 1u; j < _O; j++)
				_put_poly(w->p3, _tri(i, j, _O), poly, (uint8_t)(Q[i * _O + j] ^ Q[j * _O + i]));
		}
	}
	mp_ct_public_mem(w->p3, _P3B);
	mp_crypto_wipe(zero, sizeof(zero));
}

static void _quad(uint8_t *u, const uint8_t *P1, const uint8_t *a, const uint8_t *b, int same) {
	unsigned i, j;

	memset(u, 0, _M);
	for(i = 0; i < _V; i++) {
		for(j = i; j < _V; j++) {
			uint8_t t = _gf_mul(a[i], b[j]);

			if(!same)
				t ^= _gf_mul(b[i], a[j]);
			_axpy(u, _p1at(P1, i, j), t);
		}
	}
}
#endif

static void _eval_pub(uint8_t *u, const _mayo_work_t *w, const uint8_t *s) {
	unsigned i, j;
	const uint8_t *vv = s;
	const uint8_t *xx = s + _V;

	memset(u, 0, _M);
	for(i = 0; i < _V; i++) {
		for(j = i; j < _V; j++)
			_axpy(u, _p1at(w->p1, i, j), _gf_mul(vv[i], vv[j]));
	}
	for(i = 0; i < _V; i++) {
		for(j = 0; j < _O; j++)
			_axpy(u, _fullat(w->p2, i, j, _O), _gf_mul(vv[i], xx[j]));
	}
	for(i = 0; i < _O; i++) {
		for(j = i; j < _O; j++)
			_axpy(u, w->p3 + ((_tri(i, j, _O) * _M) >> 1), _gf_mul(xx[i], xx[j]));
	}
}

static void _bilinear(uint8_t *u, _mayo_work_t *w, const uint8_t *s, const uint8_t *t) {
	uint8_t st[_N];
	uint8_t es[_M], et[_M], est[_M];
	unsigned i;

	for(i = 0; i < _N; i++)
		st[i] = (uint8_t)(s[i] ^ t[i]);
	_eval_pub(es, w, s);
	_eval_pub(et, w, t);
	_eval_pub(est, w, st);
	for(i = 0; i < _M; i++)
		u[i] = (uint8_t)(es[i] ^ et[i] ^ est[i]);
	mp_crypto_wipe(st, sizeof(st));
	mp_crypto_wipe(es, sizeof(es));
	mp_crypto_wipe(et, sizeof(et));
	mp_crypto_wipe(est, sizeof(est));
}

#ifndef MP_CRYPTO_SCA
/* Oblivious EF. Pivot columns follow the spec's downward search, but the
 * selected row is a one-hot mask, never an index. */
static uint32_t _solve(_mayo_work_t *w) {
	uint8_t *A = w->A;
	uint8_t *y = w->y;
	uint8_t *x = w->x;
	uint8_t *r = w->r;
	uint8_t *ge = w->ge;
	uint8_t *hot = w->hot;
	uint8_t rowhot[_M], colhot[_KO + 1u], sel[_M];
	uint8_t tail[_KO + 1u], below[_M], geprow[_M];
	uint8_t prow[_KO + 1u];
	unsigned row, c, i, step;
	unsigned stride = _KO + 1u;
	uint32_t ok;

	for(row = 0; row < _M; row++) {
		uint8_t acc = y[row];
		uint8_t *gr = ge + row * stride;

		for(c = 0; c < _KO; c++) {
			acc ^= _gf_mul(A[row * _KO + c], r[c]);
			gr[c] = A[row * _KO + c];
		}
		gr[_KO] = acc;
	}
	for(c = 0; c < _KO; c++)
		x[c] = r[c];
	memset(hot, 0, _M * _KO);
	memset(rowhot, 0, sizeof(rowhot));
	memset(colhot, 0, sizeof(colhot));
	rowhot[0] = 1;
	colhot[0] = 1;

	for(step = 0; step < _KO + 1u; step++) {
		uint32_t active = 0, rows = 0, cols = 0, found = 0, seen;
		uint8_t piv = 0;

		for(i = 0; i < _M; i++)
			rows |= rowhot[i];
		for(c = 0; c < _KO + 1u; c++)
			cols |= colhot[c];
		active = mp_ct_neq(rows, 0) & mp_ct_neq(cols, 0);
		seen = 0;
		for(c = 0; c < _KO + 1u; c++) {
			seen |= colhot[c];
			tail[c] = (uint8_t)seen;
		}
		seen = 0;
		for(i = 0; i < _M; i++) {
			seen |= rowhot[i];
			geprow[i] = (uint8_t)seen;
		}
		memset(sel, 0, sizeof(sel));
		found = 0;
		for(i = 0; i < _M; i++) {
			uint8_t ent = 0;
			uint32_t nz, take;
			uint8_t *gr = ge + i * stride;

			for(c = 0; c < _KO + 1u; c++)
				ent ^= (uint8_t)(gr[c] & (uint8_t)mp_ct_mask(colhot[c]));
			nz = mp_ct_neq(ent, 0);
			take = (uint32_t)geprow[i] & nz & mp_ct_is_zero(found) & active;
			sel[i] = (uint8_t)take;
			found |= take;
		}
		for(c = 0; c < _KO + 1u; c++) {
			uint8_t vp = 0, vs = 0;

			for(i = 0; i < _M; i++) {
				uint8_t m = ge[i * stride + c];

				vp ^= (uint8_t)(m & (uint8_t)mp_ct_mask(rowhot[i]));
				vs ^= (uint8_t)(m & (uint8_t)mp_ct_mask(sel[i]));
			}
			for(i = 0; i < _M; i++) {
				uint8_t m = ge[i * stride + c];
				uint8_t blended = _sel8(rowhot[i], vs, m);

				blended = _sel8(sel[i], vp, blended);
				ge[i * stride + c] = _sel8((uint8_t)found, blended, m);
			}
		}
		for(c = 0; c < _KO + 1u; c++) {
			prow[c] = 0;
			for(i = 0; i < _M; i++)
				prow[c] ^= (uint8_t)(ge[i * stride + c] & (uint8_t)mp_ct_mask(rowhot[i]));
			piv ^= (uint8_t)(prow[c] & (uint8_t)mp_ct_mask(colhot[c]));
		}
		{
			uint8_t inv = _gf_inv(piv);

			for(c = 0; c < _KO + 1u; c++) {
				uint8_t scaled = _gf_mul(prow[c], inv);
				uint8_t use = (uint8_t)((uint8_t)found & tail[c]);

				prow[c] = _sel8(use, scaled, prow[c]);
				for(i = 0; i < _M; i++) {
					uint8_t apply = (uint8_t)(rowhot[i] & use);

					ge[i * stride + c] = _sel8(apply, scaled, ge[i * stride + c]);
				}
			}
		}
		seen = 0;
		for(i = 0; i < _M; i++) {
			below[i] = (uint8_t)seen;
			seen |= rowhot[i];
		}
		for(i = 0; i < _M; i++) {
			uint8_t f = 0;

			for(c = 0; c < _KO + 1u; c++)
				f ^= (uint8_t)(ge[i * stride + c] & (uint8_t)mp_ct_mask(colhot[c]));
			f = (uint8_t)(f & (uint8_t)mp_ct_mask((uint32_t)below[i] & found));
			for(c = 0; c < _KO + 1u; c++) {
				uint8_t add = _gf_mul(f, prow[c]);

				add = (uint8_t)(add & (uint8_t)mp_ct_mask(tail[c]));
				ge[i * stride + c] ^= add;
			}
		}
		for(i = 0; i < _M; i++) {
			for(c = 0; c < _KO; c++) {
				uint8_t bit = (uint8_t)(rowhot[i] & colhot[c] & (uint8_t)found);

				hot[i * _KO + c] |= bit;
			}
		}
		{
			uint8_t nrow[_M], ncol[_KO + 1u];
			uint8_t stay = (uint8_t)mp_ct_is_zero(found);

			nrow[0] = (uint8_t)(rowhot[0] & stay);
			for(i = 1; i < _M; i++)
				nrow[i] = (uint8_t)((rowhot[i] & stay) | (rowhot[i - 1u] & (uint8_t)found));
			memcpy(rowhot, nrow, _M);
			ncol[0] = 0;
			for(c = 1; c < _KO + 1u; c++)
				ncol[c] = colhot[c - 1u];
			memcpy(colhot, ncol, _KO + 1u);
			mp_crypto_wipe(nrow, sizeof(nrow));
			mp_crypto_wipe(ncol, sizeof(ncol));
		}
	}

	for(row = _M; row-- > 0; ) {
		uint8_t yr = ge[row * stride + _KO];

		for(c = 0; c < _KO; c++)
			x[c] ^= (uint8_t)(yr & (uint8_t)mp_ct_mask(hot[row * _KO + c]));
		for(i = 0; i < _M; i++) {
			uint8_t acc = 0;

			for(c = 0; c < _KO; c++) {
				uint8_t prod = _gf_mul(yr, ge[i * stride + c]);

				acc ^= (uint8_t)(prod & (uint8_t)mp_ct_mask(hot[row * _KO + c]));
			}
			ge[i * stride + _KO] ^= acc;
		}
	}
	ok = 1;
	for(i = 0; i < _M; i++) {
		uint32_t has = 0;

		for(c = 0; c < _KO; c++)
			has |= hot[i * _KO + c];
		ok &= has;
	}
	return(ok);
}

static void _mat_vec(uint8_t *Mi, const uint8_t *L, const uint8_t *vi) {
	unsigned poly, c, r;

	for(poly = 0; poly < _M; poly++) {
		for(c = 0; c < _O; c++) {
			uint8_t acc = 0;

			for(r = 0; r < _V; r++)
				acc ^= _gf_mul(_nib(_fullat(L, r, c, _O), poly), vi[r]);
			Mi[poly * _O + c] = acc;
		}
	}
}

static void _add_lambda_O(_mayo_work_t *w) {
	unsigned r, c, t;

	for(r = 0; r < _M; r++) {
		for(c = 0; c < _O; c++) {
			uint8_t acc = w->lam[r * _N + _V + c];

			for(t = 0; t < _V; t++)
				acc ^= _gf_mul(w->lam[r * _N + t], w->O[t * _O + c]);
			w->Mm[r * _O + c] ^= acc;
		}
	}
}

static void _attempt(_mayo_work_t *w, const uint8_t *seed, uint8_t ctr) {
	unsigned i, j, c, rr, t;
	unsigned need = _K * _VB + _RB;

	memcpy(w->cat, w->digest, MP_CRYPTO_MAYO_DIGEST);
	memcpy(w->cat + MP_CRYPTO_MAYO_DIGEST, w->salt, MP_CRYPTO_MAYO_SALT);
	memcpy(w->cat + MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT, seed, MP_CRYPTO_MAYO_SK_SIZE);
	w->cat[MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT + MP_CRYPTO_MAYO_SK_SIZE] = ctr;
	mp_crypto_shake256(w->Vb, need, w->cat, MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT + MP_CRYPTO_MAYO_SK_SIZE + 1u);
	for(i = 0; i < _K; i++)
		_dec_vec(w->vi + i * _V, _V, w->Vb + i * _VB);
	_dec_vec(w->r, _KO, w->Vb + _K * _VB);
	for(i = 0; i < _K; i++)
		_mat_vec(w->Mm + i * _M * _O, w->L, w->vi + i * _V);
	_add_lambda_O(w);
	memcpy(w->y, w->tgt, _M);
	memset(w->A, 0, _M * _KO);
	for(i = 0; i < _K; i++) {
		for(rr = 0; rr < _M; rr++) {
			uint8_t acc = 0;

			for(t = 0; t < _V; t++)
				acc ^= _gf_mul(w->lam[rr * _N + t], w->vi[i * _V + t]);
			w->u[rr] = acc;
		}
		_xor_pow(w->y, w->u, _zij(i, 0));
		for(j = i; j < _K; j++) {
			unsigned e = _zij(i, j);

			if(i == j)
				_quad(w->u, w->p1, w->vi + i * _V, w->vi + i * _V, 1);
			else
				_quad(w->u, w->p1, w->vi + i * _V, w->vi + j * _V, 0);
			_xor_pow(w->y, w->u, e);
			for(c = 0; c < _O; c++) {
				for(rr = 0; rr < _M; rr++)
					w->acc[rr] = w->Mm[(j * _M + rr) * _O + c];
				_mul_pow(w->u, w->acc, e);
				for(rr = 0; rr < _M; rr++)
					w->A[rr * _KO + i * _O + c] ^= w->u[rr];
			}
			if(i != j) {
				for(c = 0; c < _O; c++) {
					for(rr = 0; rr < _M; rr++)
						w->acc[rr] = w->Mm[(i * _M + rr) * _O + c];
					_mul_pow(w->u, w->acc, e);
					for(rr = 0; rr < _M; rr++)
						w->A[rr * _KO + j * _O + c] ^= w->u[rr];
				}
			}
		}
	}
}
#endif

static int _randomizer(uint8_t *R) {
#if defined(MP_CRYPTO_MAYO_DETERMINISTIC) || !defined(SUPPORT_COMMON_CRYPTO_RNG)
	memset(R, 0, MP_CRYPTO_MAYO_SALT);
	return(1);
#else
	if(mp_crypto_rng_bytes(R, MP_CRYPTO_MAYO_SALT) != TRUE) {
		mp_crypto_wipe(R, MP_CRYPTO_MAYO_SALT);
		return(0);
	}
	return(1);
#endif
}

#ifndef MP_CRYPTO_SCA
static unsigned int _sign_core(_mayo_work_t *w, const uint8_t *seed, const void *msg, unsigned int len, uint8_t *sig) {
	uint8_t zero[16];
	unsigned try, i, r, c;
	uint32_t have = 0;

	if(!_randomizer(w->rnd))
		return(0);
	mp_crypto_shake256(w->digest, MP_CRYPTO_MAYO_DIGEST, msg, len);
	memcpy(w->cat, w->digest, MP_CRYPTO_MAYO_DIGEST);
	memcpy(w->cat + MP_CRYPTO_MAYO_DIGEST, w->rnd, MP_CRYPTO_MAYO_SALT);
	memcpy(w->cat + MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT, seed, MP_CRYPTO_MAYO_SK_SIZE);
	mp_crypto_shake256(w->salt, MP_CRYPTO_MAYO_SALT, w->cat, MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT + MP_CRYPTO_MAYO_SK_SIZE);
	mp_ct_public_mem(w->salt, MP_CRYPTO_MAYO_SALT);
	memcpy(w->cat, w->digest, MP_CRYPTO_MAYO_DIGEST);
	memcpy(w->cat + MP_CRYPTO_MAYO_DIGEST, w->salt, MP_CRYPTO_MAYO_SALT);
	mp_crypto_shake256(w->hash, (_M / 2u) + 32u, w->cat, MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT);
	_dec_vec(w->tgt, _M, w->hash);
	mp_ct_public_mem(w->hash + (_M / 2u), 32);
	memset(zero, 0, sizeof(zero));
	_aes_ctr(w->hash + (_M / 2u), w->hash + (_M / 2u) + 16u, w->lbytes, _LB);
	for(c = 0; c < _N; c++) {
		for(r = 0; r < _M; r++)
			w->lam[r * _N + c] = _nib(w->lbytes, c * _M + r);
	}
	_expand(w, seed, 0);
	memset(w->vi_keep, 0, sizeof(w->vi_keep));
	memset(w->x_keep, 0, sizeof(w->x_keep));
	for(try = 0; try < _TRIES; try++) {
		uint32_t ok, take;

		_attempt(w, seed, (uint8_t)try);
		ok = _solve(w);
		take = ok & (have ^ 1u);
		mp_ct_cmov(w->vi_keep, w->vi, _K * _V, take);
		mp_ct_cmov(w->x_keep, w->x, _KO, take);
		have |= ok;
	}
	if(!mp_ct_public(have)) {
		mp_crypto_wipe(zero, sizeof(zero));
		return(0);
	}
	for(i = 0; i < _K; i++) {
		uint8_t *xi = w->x_keep + i * _O;
		uint8_t *vv = w->vi_keep + i * _V;
		uint8_t *dst = w->sv + i * _N;

		for(r = 0; r < _V; r++) {
			uint8_t acc = vv[r];

			for(c = 0; c < _O; c++)
				acc ^= _gf_mul(w->O[r * _O + c], xi[c]);
			dst[r] = acc;
		}
		memcpy(dst + _V, xi, _O);
	}
	_enc_vec(sig, w->sv, _K * _N);
	memcpy(sig + ((_K * _N + 1u) / 2u), w->salt, MP_CRYPTO_MAYO_SALT);
	mp_ct_public_mem(sig, MP_CRYPTO_MAYO_SIG_SIZE);
	mp_crypto_wipe(zero, sizeof(zero));
	return(MP_CRYPTO_MAYO_SIG_SIZE);
}

static mp_ret_t _keypair_core(_mayo_work_t *w, const uint8_t *seed, void *priv, void *pub) {
	uint8_t *pk = pub;

	_expand(w, seed, 1);
	memcpy(pk, w->seedpk, 16);
	memcpy(pk + 16, w->p3, _P3B);
	memcpy(priv, seed, MP_CRYPTO_MAYO_SK_SIZE);
	mp_ct_public_mem(pk, MP_CRYPTO_MAYO_PK_SIZE);
	return(TRUE);
}
#endif

static mp_bool_t _verify_core(_mayo_work_t *w, const uint8_t *pk, const void *msg, unsigned int len, const uint8_t *sig) {
	uint8_t zero[16];
	unsigned i, j, r, c;
	uint8_t *ss;

	memcpy(w->seedpk, pk, 16);
	mp_ct_public_mem(w->seedpk, 16);
	memcpy(w->p3, pk + 16, _P3B);
	memset(zero, 0, 16);
	_aes_ctr(w->seedpk, zero, w->p1, _P1B + _P2B);
	mp_crypto_shake256(w->digest, MP_CRYPTO_MAYO_DIGEST, msg, len);
	memcpy(w->salt, sig + MP_CRYPTO_MAYO_SIG_SIZE - MP_CRYPTO_MAYO_SALT, MP_CRYPTO_MAYO_SALT);
	_dec_vec(w->sv, _K * _N, sig);
	memcpy(w->cat, w->digest, MP_CRYPTO_MAYO_DIGEST);
	memcpy(w->cat + MP_CRYPTO_MAYO_DIGEST, w->salt, MP_CRYPTO_MAYO_SALT);
	mp_crypto_shake256(w->hash, (_M / 2u) + 32u, w->cat, MP_CRYPTO_MAYO_DIGEST + MP_CRYPTO_MAYO_SALT);
	_dec_vec(w->tgt, _M, w->hash);
	mp_ct_public_mem(w->hash + (_M / 2u), 32);
	_aes_ctr(w->hash + (_M / 2u), w->hash + (_M / 2u) + 16u, w->lbytes, _LB);
	for(c = 0; c < _N; c++) {
		for(r = 0; r < _M; r++)
			w->lam[r * _N + c] = _nib(w->lbytes, c * _M + r);
	}
	memset(w->y, 0, _M);
	ss = w->sv;
	for(i = 0; i < _K; i++) {
		for(r = 0; r < _M; r++) {
			uint8_t acc = 0;

			for(c = 0; c < _N; c++)
				acc ^= _gf_mul(w->lam[r * _N + c], ss[i * _N + c]);
			w->u[r] = acc;
		}
		_xor_pow(w->y, w->u, _zij(i, 0));
		for(j = i; j < _K; j++) {
			if(i == j)
				_eval_pub(w->u, w, ss + i * _N);
			else
				_bilinear(w->u, w, ss + i * _N, ss + j * _N);
			_xor_pow(w->y, w->u, _zij(i, j));
		}
	}
	{
		uint32_t diff = 0;

		for(r = 0; r < _M; r++)
			diff |= (uint32_t)(w->y[r] ^ w->tgt[r]);
		mp_crypto_wipe(zero, sizeof(zero));
		return(diff == 0u ? YES : NO);
	}
}

#ifdef MP_CRYPTO_SCA
#include "mayo_sca.inc"
#endif

mp_ret_t mp_crypto_mayo_keypair(const void *seed, unsigned int seedlen, void *priv, void *pub) {
	mp_crypto_lock_t key;
	unsigned int slot;
	_mayo_work_t *w;
	mp_ret_t ret = FALSE;

	if(!seed || !priv || !pub || seedlen != MP_CRYPTO_MAYO_SK_SIZE)
		return(FALSE);
	if(_span(priv, MP_CRYPTO_MAYO_PRIV, pub, MP_CRYPTO_MAYO_PK_SIZE))
		return(FALSE);
	key = mp_crypto_pool_take(&_mayo_pool, &slot);
	w = &_mayo_work[slot];
#ifdef MP_CRYPTO_SCA
	ret = _keypair_m(w, seed, priv, pub);
#else
	ret = _keypair_core(w, seed, priv, pub);
#endif
	mp_crypto_wipe(w, sizeof(*w));
	mp_crypto_pool_give(&_mayo_pool, slot, key);
	return(ret);
}

#ifndef MP_CRYPTO_SCA
static unsigned int _sign_locked(_mayo_work_t *w, const uint8_t *priv, const void *msg, unsigned int len, uint8_t *sig) {
	return(_sign_core(w, priv, msg, len, sig));
}
#endif

unsigned int mp_crypto_mayo_sign(const void *priv, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int slot, n;
	_mayo_work_t *w;

	if(!priv || !sig || (len && !msg))
		return(0);
	if(_span(priv, MP_CRYPTO_MAYO_PRIV, sig, MP_CRYPTO_MAYO_SIG_SIZE))
		return(0);
	key = mp_crypto_pool_take(&_mayo_pool, &slot);
	w = &_mayo_work[slot];
#ifdef MP_CRYPTO_SCA
	n = _sign_m(w, priv, (uint8_t *)priv, msg, len, sig);
#else
	n = _sign_locked(w, priv, msg, len, sig);
#endif
	mp_crypto_wipe(w, sizeof(*w));
	mp_crypto_pool_give(&_mayo_pool, slot, key);
	return(n);
}

unsigned int mp_crypto_mayo_sign_to(const void *priv, void *priv_out, const void *msg, unsigned int len, uint8_t *sig) {
	mp_crypto_lock_t key;
	unsigned int slot, n;
	_mayo_work_t *w;
	uint8_t tmp[MP_CRYPTO_MAYO_SIG_SIZE];

	if(!priv || !priv_out || !sig || (len && !msg))
		return(0);
	if(_span(priv, MP_CRYPTO_MAYO_PRIV, priv_out, MP_CRYPTO_MAYO_PRIV))
		return(0);
	if(_span(priv_out, MP_CRYPTO_MAYO_PRIV, sig, MP_CRYPTO_MAYO_SIG_SIZE))
		return(0);
	if(_span(priv, MP_CRYPTO_MAYO_PRIV, sig, MP_CRYPTO_MAYO_SIG_SIZE))
		return(0);
	key = mp_crypto_pool_take(&_mayo_pool, &slot);
	w = &_mayo_work[slot];
#ifdef MP_CRYPTO_SCA
	n = _sign_m(w, priv, priv_out, msg, len, tmp);
	if(n)
		memcpy(sig, tmp, n);
#else
	n = _sign_locked(w, priv, msg, len, tmp);
	if(n) {
		memcpy(sig, tmp, n);
		memcpy(priv_out, priv, MP_CRYPTO_MAYO_PRIV);
	}
#endif
	mp_crypto_wipe(tmp, sizeof(tmp));
	mp_crypto_wipe(w, sizeof(*w));
	mp_crypto_pool_give(&_mayo_pool, slot, key);
	return(n);
}

mp_bool_t mp_crypto_mayo_verify(const void *pub, const void *msg, unsigned int len, const void *sig, unsigned int siglen) {
	mp_crypto_lock_t key;
	unsigned int slot;
	_mayo_work_t *w;
	mp_bool_t ok = NO;

	if(!pub || !sig || siglen != MP_CRYPTO_MAYO_SIG_SIZE || (len && !msg))
		return(NO);
	key = mp_crypto_pool_take(&_mayo_pool, &slot);
	w = &_mayo_work[slot];
	ok = _verify_core(w, pub, msg, len, sig);
	mp_crypto_wipe(w, sizeof(*w));
	mp_crypto_pool_give(&_mayo_pool, slot, key);
	return(ok);
}

/** @} */
#endif
